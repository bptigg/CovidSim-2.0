// Sets governments side by side: the same town, the same seeds and the same first cases under each, and what came of it.
//
// Three kinds stand against one another: no government at all; the one the scenario describes; and a stubborn one for
// each measure, which orders that one thing from the first day to the last whatever happens, so that what each is
// worth can be read on its own. A trained government belongs in the same list, as one more line in contenders().
//
// Runs on one seed are the same epidemic only until a government first changes what somebody does. After that they drift
// apart as any two runs would, and an epidemic of a few hundred people varies a great deal by luck. So each line gives
// how far its average is from that of no government, and the standard error of that difference: less than about two of
// those is no evidence that the measure did anything, and measures that close to one another are not in any order.

#include <algorithm>
#include <cmath>
#include <functional>
#include <iomanip>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include "Governance.h"
#include "Simulation.h"

namespace
{
	class Stubborn : public Government
	{
		orders m_always;
	public:
		explicit Stubborn(const std::vector<measure>& measures, bool vaccinate)
		{
			for (measure each : measures) m_always.in_force[(size_t)each] = true;
			m_always.vaccinate = vaccinate;
		}
		orders decide(const situation&) override { return m_always; }
	};

	struct contender
	{
		std::string name;
		std::function<std::unique_ptr<Government>(const government_settings&)> government;
		std::function<void(government_settings&)> settings = [](government_settings&) {};
	};

	std::function<std::unique_ptr<Government>(const government_settings&)> always(std::vector<measure> measures, bool vaccinate = false)
	{
		return [=](const government_settings&) { return std::make_unique<Stubborn>(measures, vaccinate); };
	}

	std::vector<contender> contenders()
	{
		return {
			{ "none", [](const government_settings&) { return nullptr; } },
			{ "the rules", [](const government_settings& settings) { return std::make_unique<RuleGovernment>(settings); } },
			{ "masks", always({ measure::MASKS }) },
			{ "hospital equipment", always({ measure::HOSPITAL_PPE }) },
			{ "  if it never ran out", always({ measure::HOSPITAL_PPE }), [](government_settings& town) { town.ppe_stock = 100'000; } },
			{ "hospitality shut", always({ measure::SHUT_HOSPITALITY }) },
			{ "no mixing", always({ measure::NO_MIXING }) },
			{ "shops shut", always({ measure::SHUT_SHOPS }) },
			{ "schools shut", always({ measure::SHUT_SCHOOLS }) },
			{ "work from home", always({ measure::WORK_FROM_HOME }) },
			{ "stay at home", always({ measure::STAY_AT_HOME }) },
			{ "all of these", always({ measure::MASKS, measure::HOSPITAL_PPE, measure::SHUT_HOSPITALITY, measure::NO_MIXING,
				measure::SHUT_SHOPS, measure::SHUT_SCHOOLS, measure::WORK_FROM_HOME, measure::STAY_AT_HOME }) },
			{ "vaccine from day 0", always({}, true), [](government_settings& town) { town.vaccine_ready = 0; } },
			{ "vaccine beforehand", always({}, true), [](government_settings& town) { town.vaccine_ready = 0; town.vaccine_a_day = 1; town.vaccine_takes = 0; } },
		};
	}

	enum setting_kind { HOMES, SCHOOLS, WORK, HOSPITALS, VENUES, TRANSPORT, OUTDOORS, KINDS };
	const char* const KIND_NAMES[KINDS] = { "home", "school", "work", "hosp", "venue", "trans", "out" };

	setting_kind kind_of(const Places& places, int inside)
	{
		if (inside == NOWHERE) return OUTDOORS;
		const Places::building& place = places.at((size_t)inside);
		if (place.station || place.vehicle) return TRANSPORT;
		if (open_to_the_sky(place.type)) return OUTDOORS;
		if (place.type == building_type::HOUSE) return HOMES;
		if (place.type == building_type::HOSPITAL) return HOSPITALS;
		if (place.type == building_type::GENERIC_WORK) return WORK;
		return shut_by(place.type) == measure::SHUT_SCHOOLS ? SCHOOLS : VENUES;
	}

	struct outcome
	{
		double ever_ill = 0, infections = 0, most_ill = 0, most_in_hospital = 0, died = 0, days_restricted = 0, days_locked_down = 0;
		double caught[KINDS] = {};
	};

	outcome run(scenario town, const contender& who, unsigned int seed, uint32_t first_cases)
	{
		who.settings(town.government);
		town.government.model = government_model::NONE; // the contender decides, whatever the scenario says
		simulation_options options;
		options.seed = seed;
		options.town = town;
		options.government = who.government;
		Simulation simulation(options);

		std::vector<std::shared_ptr<Agent>> first;
		size_t apart = std::max<size_t>(1, simulation.agents.size() / first_cases);
		for (size_t i = 0; i < simulation.agents.size() && first.size() < first_cases; i += apart) first.push_back(simulation.agents[i]);
		simulation.infection->start_them_off(first);

		outcome result;
		std::vector<bool> latent(simulation.agents.size(), false), ever(simulation.agents.size(), false);
		for (auto& agent : first) ever[agent->number()] = true;
		for (uint32_t minute = 0; minute < town.days * 1440; minute++)
		{
			simulation.step();
			for (size_t i = 0; i < simulation.agents.size(); i++)
			{
				bool now = simulation.agents[i]->get_infection_state() == Agent::infection_state::LATENT;
				if (now && !latent[i])
				{
					result.infections++;
					result.caught[kind_of(simulation.places, simulation.agents[i]->get_inside())]++;
					ever[i] = true;
				}
				latent[i] = now;
			}
			result.most_ill = std::max(result.most_ill, (double)simulation.infection->num_infected());
			result.most_in_hospital = std::max(result.most_in_hospital, (double)simulation.infection->num_in_hospital());
			if (minute % 1440 == 0 && simulation.governance != nullptr)
			{
				result.days_restricted += simulation.governance->in_force().level > 0;
				result.days_locked_down += simulation.governance->in_force().level == government_settings::LEVELS;
			}
		}
		result.ever_ill = (double)std::count(ever.begin(), ever.end(), true);
		result.died = simulation.infection->num_dead();
		return result;
	}
}

int main(int argc, char** argv)
{
	if (argc < 2)
	{
		std::cout << "Usage: governments town.cvsn [runs of each] [days] [first cases] [only those whose name contains this, beside none]\n";
		return 1;
	}
	scenario town;
	std::string problem = load_scenario(town, argv[1]);
	if (!problem.empty()) { std::cout << problem << "\n"; return 1; }
	int runs = argc > 2 ? std::stoi(argv[2]) : 3;
	if (argc > 3) town.days = (uint32_t)std::stoul(argv[3]);
	uint32_t first_cases = argc > 4 ? std::max(1u, (uint32_t)std::stoul(argv[4])) : 10;
	std::string only = argc > 5 ? argv[5] : "";

	std::cout << town.name << ": " << town.people << " people, " << town.days << " days, " << first_cases << " first cases, the average of "
		<< runs << " runs\n\n" << std::left << std::setw(24) << "government" << std::right << std::setw(9) << "ever ill" << std::setw(9) << "change" << std::setw(7) << "+/-"
		<< std::setw(9) << "at once" << std::setw(9) << "in beds" << std::setw(7) << "died" << std::setw(9) << "days on" << std::setw(8) << "level 3" << " |";
	for (const char* kind : KIND_NAMES) std::cout << std::setw(7) << kind;
	std::cout << "\n" << std::fixed << std::setprecision(1);

	std::vector<double> ungoverned; // how many were ever ill in each run with no government
	for (const contender& who : contenders())
	{
		bool nobody = ungoverned.empty();
		if (!nobody && who.name.find(only) == std::string::npos) continue;
		outcome total;
		double change = 0, squares = 0;
		for (int i = 0; i < runs; i++)
		{
			outcome one = run(town, who, 1000 + (unsigned int)i, first_cases);
			if (nobody) ungoverned.push_back(one.ever_ill);
			double saved = one.ever_ill - ungoverned[(size_t)i];
			change += saved / runs;
			squares += saved * saved / runs;
			for (auto part : { &outcome::ever_ill, &outcome::infections, &outcome::most_ill, &outcome::most_in_hospital, &outcome::died,
				&outcome::days_restricted, &outcome::days_locked_down }) total.*part += one.*part / runs;
			for (size_t kind = 0; kind < KINDS; kind++) total.caught[kind] += one.caught[kind] / runs;
		}
		double standard_error = runs < 2 ? 0 : std::sqrt(std::max(0.0, squares - change * change) / (runs - 1));
		std::cout << std::left << std::setw(24) << who.name << std::right << std::setw(9) << total.ever_ill << std::setw(9) << change << std::setw(7) << standard_error
			<< std::setw(9) << total.most_ill << std::setw(9) << total.most_in_hospital << std::setw(7) << total.died
			<< std::setw(9) << total.days_restricted << std::setw(8) << total.days_locked_down << " |";
		for (double caught : total.caught) std::cout << std::setw(7) << caught;
		std::cout << std::endl;
	}
	std::cout << "\nChange is from no government, give or take its standard error; under two of those is no more than luck might do.\n"
		<< "The columns after the line say how many caught it in each kind of place. People can catch it more than once.\n";
	return 0;
}
