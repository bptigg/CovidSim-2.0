#include "harness.h"

#include "Editor.h"
#include "EditorCommands.h"
#include "Governance.h"
#include "Government.h"
#include "Scenario.h"
#include "Simulation.h"

#include <algorithm>
#include <sstream>

// What a government can do about an epidemic: the levels it declares, what each closes or asks of people, and whether
// the disease takes any notice.

using harness::Results;
using harness::run_program;
using harness::temp_file;

namespace
{
	std::string contents_of(const std::string& path)
	{
		std::ifstream in(path, std::ios::binary);
		return { std::istreambuf_iterator<char>(in), {} };
	}
}

TEST("governance: a town has no government unless it is given one")
{
	scenario town;
	CHECK(town.government.model == government_model::NONE);
	CHECK(describe_scenario(town).find("government = none\n") != std::string::npos);
}

TEST("governance: every setting survives being saved and opened")
{
	scenario town;
	const std::vector<std::pair<std::string, std::string>> changes = {
		{ "government", "rules" },
		{ "government.cases_for_level", "0.002,0.004,0.02" },
		{ "government.beds_for_level", "0.2,0.3,0.4" },
		{ "government.fewest_cases", "10" },
		{ "government.eases_after", "9" },
		{ "government.masks_at", "2" },
		{ "government.ppe_at", "3" },
		{ "government.shut_hospitality_at", "1" },
		{ "government.no_mixing_at", "0" },
		{ "government.shut_shops_at", "2" },
		{ "government.shut_schools_at", "1" },
		{ "government.work_from_home_at", "2" },
		{ "government.stay_at_home_at", "0" },
		{ "government.compliance", "0.71" },
		{ "government.testing_finds", "0.72" },
		{ "government.reports_take", "8" },
		{ "government.key_workers", "0.73" },
		{ "government.mask_protects_others", "0.74" },
		{ "government.mask_protects_wearer", "0.75" },
		{ "government.ppe_protects", "0.76" },
		{ "government.ppe_stock", "11.5" },
		{ "government.ppe_a_day", "1.25" },
		{ "government.ppe_arrives_after", "12" },
		{ "government.vaccine_ready", "13" },
		{ "government.vaccine_a_day", "0.077" },
		{ "government.vaccine_uptake", "0.78" },
		{ "government.vaccine_against_catching", "0.79" },
		{ "government.vaccine_against_illness", "0.81" },
		{ "government.vaccine_takes", "14" },
	};
	for (auto& [name, value] : changes) CHECK_EQUAL(change_scenario(town, name, value), "");

	std::string path = temp_file("covidsim_government.cvsn");
	CHECK_EQUAL(save_scenario(town, path), "");
	scenario loaded;
	CHECK_EQUAL(load_scenario(loaded, path), "");
	CHECK(loaded == town);
	//by name as well, so that no two settings share a place
	for (auto& [name, value] : changes)
	{
		if (describe_scenario(loaded).find(name + " = " + value + "\n") == std::string::npos) CHECK_EQUAL(name, value);
	}
	std::filesystem::remove(path);
}

TEST("governance: the government's part of a file does not change by accident")
{
	// Settings may be added at the end of the section, as long as files without them still load. Nothing already
	// there may move without a higher format version.
	std::string path = temp_file("covidsim_government_layout.cvsn");
	scenario town;
	save_scenario(town, path);
	std::string without = contents_of(path);
	CHECK(without.find("GOVT") == std::string::npos); // a town with nothing to say about it says nothing, as before

	town.government.model = government_model::RULES;
	save_scenario(town, path);
	std::string with = contents_of(path);
	CHECK(with.find("GOVT") != std::string::npos);
	unsigned int hash = 2166136261u;
	for (size_t i = with.find("GOVT"); i < with.size(); i++) hash = (hash ^ (unsigned char)with[i]) * 16777619u;
	CHECK_EQUAL(with.size() - without.size(), 187u);
	CHECK_EQUAL(hash, 3440770273u);
	std::filesystem::remove(path);
}

TEST("governance: the editor sets it, undoes it and writes it into a script")
{
	scenario_editor editor;
	editor.start(scenario());
	std::ostringstream out;
	CHECK_EQUAL(run_command(editor, "set government rules", out), "");
	CHECK_EQUAL(run_command(editor, "set government.shut_schools_at 1", out), "");
	CHECK_EQUAL(run_command(editor, "set government.cases_for_level 0.01,0.02,0.03", out), "");
	CHECK(editor.town().government.model == government_model::RULES);
	CHECK_EQUAL(editor.town().government.measure_at[(size_t)measure::SHUT_SCHOOLS], 1u);

	scenario_editor copy;
	copy.start(scenario());
	std::istringstream script(write_script(editor.town()));
	for (std::string line; std::getline(script, line);) CHECK_EQUAL(run_command(copy, line, out), "");
	CHECK(copy.town() == editor.town());

	CHECK_EQUAL(run_command(editor, "undo", out), "");
	CHECK_EQUAL(run_command(editor, "undo", out), "");
	CHECK_EQUAL(run_command(editor, "undo", out), "");
	CHECK(editor.town().government == government_settings());
}

TEST("governance: settings that make no sense are refused")
{
	scenario_editor editor;
	editor.start(scenario());
	std::ostringstream out;
	for (const char* nonsense : {
		"set government anarchy",
		"set government.shut_schools_at 4",               // there are only three levels
		"set government.cases_for_level 0.1,0.05,0.2",    // a stricter level cannot need fewer cases
		"set government.cases_for_level 0.1,0.2",         // and every level needs its figure
		"set government.beds_for_level -1,0.2,0.3",
		"set government.compliance 1.5",
		"set government.testing_finds -0.1",
		"set government.ppe_protects 2",
		"set government.ppe_stock -5",
		"set government.vaccine_a_day nan",
		"set government.vaccine_uptake 7" })
	{
		if (run_command(editor, nonsense, out).empty()) CHECK_EQUAL(nonsense, "refused");
	}
	CHECK(editor.town().government == government_settings());
}

namespace
{
	// A thousand people and a hundred beds, so that the figures are easy to follow.
	situation quiet_town()
	{
		situation today;
		today.people = 1000;
		today.hospital_beds = 100;
		return today;
	}

	government_settings plain_rules()
	{
		government_settings settings;
		settings.model = government_model::RULES;
		settings.cases_for_level[0] = 0.01; // ten cases a week, then twenty, then forty
		settings.cases_for_level[1] = 0.02;
		settings.cases_for_level[2] = 0.04;
		settings.eases_after = 5;
		return settings;
	}
}

TEST("governance: the rules raise the level as soon as the cases or the hospitals call for it")
{
	for (auto [cases, patients, expected] : { std::tuple{ 0u, 0u, 0u }, { 9u, 9u, 0u }, { 10u, 0u, 1u }, { 20u, 0u, 2u },
		{ 400u, 0u, 3u }, { 0u, 10u, 1u }, { 0u, 25u, 2u }, { 0u, 50u, 3u }, { 10u, 50u, 3u } })
	{
		RuleGovernment government(plain_rules());
		situation today = quiet_town();
		today.cases_this_week = cases;
		today.in_hospital = patients;
		CHECK_EQUAL(government.decide(today).level, expected);
	}
}

TEST("governance: a handful of cases in a small town is not an epidemic")
{
	government_settings settings = plain_rules();
	settings.fewest_cases = 3;
	auto level = [](const government_settings& settings, uint32_t cases)
	{
		RuleGovernment government(settings);
		situation village = quiet_town();
		village.people = 100; // where the shares alone would ask for one, two and four cases a week
		village.cases_this_week = cases;
		return government.decide(village).level;
	};
	for (auto [cases, expected] : { std::pair{ 1u, 0u }, { 2u, 0u }, { 3u, 1u }, { 6u, 2u }, { 9u, 3u } }) CHECK_EQUAL(level(settings, cases), expected);

	// Asking for none at all is how a scenario says that a level is always in force.
	settings.cases_for_level[0] = 0;
	CHECK_EQUAL(level(settings, 0), 1u);
}

TEST("governance: the rules ease a level at a time, and only after the figures have stayed down")
{
	RuleGovernment government(plain_rules());
	situation today = quiet_town();
	today.cases_this_week = 40;
	CHECK_EQUAL(government.decide(today).level, 3u);

	today.cases_this_week = 5;
	for (int day = 0; day < 4; day++) CHECK_EQUAL(government.decide(today).level, 3u);
	today.cases_this_week = 40; // back up for one day, so the wait begins again
	CHECK_EQUAL(government.decide(today).level, 3u);
	today.cases_this_week = 5;
	for (int day = 0; day < 4; day++) CHECK_EQUAL(government.decide(today).level, 3u);
	CHECK_EQUAL(government.decide(today).level, 2u);
	for (int day = 0; day < 4; day++) CHECK_EQUAL(government.decide(today).level, 2u);
	CHECK_EQUAL(government.decide(today).level, 1u);
	for (int day = 0; day < 4; day++) CHECK_EQUAL(government.decide(today).level, 1u);
	CHECK_EQUAL(government.decide(today).level, 0u);
	for (int day = 0; day < 9; day++) CHECK_EQUAL(government.decide(today).level, 0u);
}

TEST("governance: each measure comes in at its level and stays for every stricter one")
{
	government_settings settings = plain_rules();
	settings.measure_at[(size_t)measure::SHUT_SCHOOLS] = 2;
	settings.measure_at[(size_t)measure::MASKS] = 1;
	settings.measure_at[(size_t)measure::STAY_AT_HOME] = 0; // never
	for (auto [cases, masks, schools] : { std::tuple{ 0u, false, false }, { 10u, true, false }, { 20u, true, true }, { 40u, true, true } })
	{
		RuleGovernment government(settings);
		situation today = quiet_town();
		today.cases_this_week = cases;
		orders now = government.decide(today);
		CHECK_EQUAL(now.has(measure::MASKS), masks);
		CHECK_EQUAL(now.has(measure::SHUT_SCHOOLS), schools);
		CHECK_EQUAL(now.has(measure::STAY_AT_HOME), false);
	}
}

TEST("governance: the rules vaccinate whatever the level, once there is a vaccine")
{
	RuleGovernment government(plain_rules());
	situation today = quiet_town();
	CHECK(!government.decide(today).vaccinate);
	today.vaccine_ready = true;
	CHECK(government.decide(today).vaccinate);
}

TEST("governance: the settings say which government a town gets")
{
	government_settings settings;
	CHECK(make_government(settings) == nullptr);
	settings.model = government_model::RULES;
	CHECK(dynamic_cast<RuleGovernment*>(make_government(settings).get()) != nullptr);
}

namespace
{
	using B = building_type;

	scenario town_from(const std::vector<std::string>& commands, uint32_t people)
	{
		scenario_editor editor;
		editor.start(scenario());
		std::ostringstream out;
		for (auto& command : commands)
		{
			std::string problem = run_command(editor, command, out);
			if (!problem.empty()) std::cout << "    the test's own town is wrong: " << command << ": " << problem << "\n";
		}
		scenario town = editor.town();
		town.people = people;
		return town;
	}

	// Somewhere of most kinds, with people enough to use them.
	scenario busy_place(uint32_t people = 500)
	{
		scenario town = town_from({ "fill house 0 0 14 9", "place pub 20 5 capacity=60 staff=9", "place cafe 21 9 capacity=60 staff=9",
			"place restaurant 20 12 capacity=60 staff=9", "place supermarket 18 3 capacity=200 staff=12", "place shop 18 8 staff=6",
			"place primary-school 17 14 hours=09:00-15:00", "place secondary-school 5 15 hours=09:00-15:00",
			"place work 25 5 staff=50 capacity=50", "place work 26 5 staff=50 capacity=50", "place place-of-worship 12 14 capacity=100 staff=3",
			"place park 8 13", "place hospital 30 10 staff=20 capacity=100" }, people);
		town.disease.infection_chance = 0; // these are about where people go, so nobody needs to be ill
		return town;
	}

	// A government that says the same thing every day, and remembers what it was told.
	class SetOrders : public Government
	{
		orders m_what;
		std::vector<situation>* m_told;
	public:
		SetOrders(orders what, std::vector<situation>* told) : m_what(what), m_told(told) {}
		orders decide(const situation& today) override
		{
			if (m_told != nullptr) m_told->push_back(today);
			return m_what;
		}
	};

	simulation_options under(const scenario& town, const std::vector<measure>& measures, unsigned int seed, std::vector<situation>* told = nullptr,
		bool vaccinate = false)
	{
		orders what;
		for (measure each : measures) what.in_force[(size_t)each] = true;
		what.vaccinate = vaccinate;
		simulation_options options;
		options.seed = seed;
		options.town = town;
		options.government = [what, told](const government_settings&) { return std::make_unique<SetOrders>(what, told); };
		return options;
	}

	size_t find_place(const Simulation& simulation, B type)
	{
		for (size_t i = 0; i < simulation.places.count(); i++)
		{
			const Places::building& place = simulation.places.at(i);
			if (!place.station && !place.vehicle && place.type == type) return i;
		}
		std::cout << "    the test's own town has no " << type_name(type) << "\n";
		return 0;
	}

	bool is_a(const Places::building& place, B type) { return !place.station && !place.vehicle && place.type == type; }

	// Everything about everyone, to tell whether two runs are the same run.
	unsigned int fingerprint(const Simulation& simulation)
	{
		unsigned int hash = 2166136261u;
		for (auto& agent : simulation.agents)
		{
			auto [x, y] = agent->get_location();
			for (unsigned int part : { x, y, (unsigned int)agent->get_inside(), (unsigned int)agent->get_infection_state() })
			{
				hash = (hash ^ part) * 16777619u;
			}
		}
		return hash;
	}
}

TEST("governance: with no government, nothing about a run depends on what one would have done")
{
	scenario usual = busy_place(200);
	usual.disease = disease_profile();
	scenario unused = usual;
	unused.government.compliance = 0.1;
	unused.government.key_workers = 0.9;
	unused.government.testing_finds = 1;
	unused.government.ppe_stock = 100;
	unused.government.vaccine_ready = 0;
	for (double& cases : unused.government.cases_for_level) cases = 0;
	scenario governed = unused;
	governed.government.model = government_model::RULES;

	auto run = [](const scenario& town)
	{
		simulation_options options;
		options.seed = 81;
		options.town = town;
		Simulation simulation(options);
		CHECK_EQUAL(simulation.governance != nullptr, town.government.model != government_model::NONE);
		std::vector<unsigned int> history;
		for (int minute = 0; minute < 2 * 1440; minute++)
		{
			simulation.step();
			history.push_back(fingerprint(simulation));
		}
		return history;
	};
	std::vector<unsigned int> without = run(usual);
	CHECK(run(unused) == without);   // draw for draw the same run
	CHECK(!(run(governed) == without)); // and the comparison would have noticed if it were not
}

TEST("governance: a government that orders nothing changes nothing, draw for draw")
{
	// What it draws for itself, who has to go in and whose case is found, must not disturb anyone else's luck, or two
	// governments set side by side on one seed would be watching two different epidemics.
	scenario town = busy_place(200);
	town.disease = disease_profile();
	auto run = [](const simulation_options& options)
	{
		Simulation simulation(options);
		std::vector<unsigned int> history;
		for (int minute = 0; minute < 4 * 1440; minute++)
		{
			if (minute == 0) simulation.infection->start_them_off({ simulation.agents.begin(), simulation.agents.begin() + 40 });
			simulation.step();
			history.push_back(fingerprint(simulation));
		}
		return history;
	};
	simulation_options nobody;
	nobody.seed = 811;
	nobody.town = town;
	std::vector<situation> told;
	std::vector<unsigned int> without = run(nobody);
	CHECK(run(under(town, {}, 811, &told)) == without);
	CHECK(told.back().cases_this_week > 0); // it did look for cases, and so did draw
	CHECK(!(run(under(town, { measure::STAY_AT_HOME }, 811)) == without));
}

TEST("governance: whoever governs is asked once a day, and told what a government would know")
{
	std::vector<situation> told;
	simulation_options options = under(busy_place(), { measure::MASKS }, 82, &told);
	Simulation simulation(options);
	for (int minute = 0; minute < 3 * 1440; minute++) simulation.step();
	CHECK_EQUAL(told.size(), 3u);
	for (size_t day = 0; day < told.size(); day++)
	{
		CHECK_EQUAL(told[day].day, (int)day);
		CHECK_EQUAL(told[day].people, 500u);
		CHECK_EQUAL(told[day].hospital_beds, 100u);
		CHECK_EQUAL(told[day].deaths, 0u);
	}
	CHECK(simulation.governance->in_force().has(measure::MASKS));
	CHECK(!simulation.governance->in_force().has(measure::SHUT_SCHOOLS));
}

TEST("governance: it hears of only some of the cases, and only after a while")
{
	auto told_of = [](double finds)
	{
		std::vector<situation> told;
		scenario town = busy_place(400);
		town.government.testing_finds = finds;
		town.government.reports_take = 2;
		Simulation simulation(under(town, {}, 83, &told));
		simulation.infection->start_them_off(simulation.agents); // everyone, all at once
		for (int minute = 0; minute < 10 * 1440; minute++) simulation.step();
		CHECK_EQUAL(told.size(), 10u);
		told.resize(10);
		return told;
	};
	std::vector<situation> all = told_of(1), some = told_of(0.4);
	CHECK_EQUAL(all[0].cases_this_week, 0u);
	CHECK_EQUAL(all[1].cases_this_week, 0u);
	CHECK_EQUAL(all[2].cases_this_week, 400u);
	CHECK_EQUAL(all[8].cases_this_week, 400u); // counted once each, however long they are ill
	CHECK_EQUAL(all[9].cases_this_week, 0u);
	CHECK_EQUAL(all[9].cases_last_week, 400u);
	std::cout << "    testing that finds two in five heard of " << some[2].cases_this_week << " of 400\n";
	CHECK(some[2].cases_this_week > 100 && some[2].cases_this_week < 220);
}

TEST("governance: what is shut has nobody in it and nobody waiting at the door")
{
	const std::vector<B> hospitality = { B::PUB, B::CAFE, B::RESTAURANT }, schools = { B::PRIMARY_SCHOOL, B::SECONDARY_SCHOOL },
		shops = { B::SHOP, B::PLACE_OF_WORSHIP };
	auto minutes_at = [](const std::vector<measure>& measures, const std::vector<B>& types)
	{
		Simulation simulation(under(busy_place(), measures, 84));
		std::pair<size_t, size_t> spent = { 0, 0 }; // inside, and standing still on the same square outside
		for (int minute = 0; minute < 2 * 1440; minute++)
		{
			std::vector<std::pair<unsigned int, unsigned int>> before;
			for (auto& agent : simulation.agents) before.push_back(agent->get_location());
			simulation.step();
			if (minute < 60) continue; // time for anyone out at midnight to get home
			for (size_t i = 0; i < simulation.places.count(); i++)
			{
				const Places::building& place = simulation.places.at(i);
				if (std::none_of(types.begin(), types.end(), [&](B type) { return is_a(place, type); })) continue;
				spent.first += place.inside.size();
				for (size_t who = 0; who < simulation.agents.size(); who++)
				{
					spent.second += simulation.agents[who]->get_inside() == NOWHERE && before[who] == simulation.agents[who]->get_location()
						&& before[who] == std::pair<unsigned int, unsigned int>(place.x, place.y);
				}
			}
		}
		return spent;
	};
	for (auto& [what, types] : { std::pair{ measure::SHUT_HOSPITALITY, hospitality }, { measure::SHUT_SCHOOLS, schools }, { measure::SHUT_SHOPS, shops } })
	{
		auto open = minutes_at({}, types), shut = minutes_at({ what }, types);
		std::cout << "    " << type_name(types[0]) << " and the like: " << open.first << " person-minutes when open, " << shut.first << " when shut\n";
		CHECK(open.first > 1000);
		CHECK_EQUAL(shut.first, 0u);
		CHECK_EQUAL(shut.second, 0u); // not turned away to stand in the street
	}
}

TEST("governance: whoever is inside when a place is shut goes home")
{
	struct FromTheSecondDay : Government
	{
		orders decide(const situation& today) override
		{
			orders what;
			what.in_force[(size_t)measure::SHUT_HOSPITALITY] = today.day > 0;
			return what;
		}
	};
	simulation_options options;
	options.seed = 841;
	options.town = busy_place(); // where the pub never closes of its own accord
	options.government = [](const government_settings&) { return std::make_unique<FromTheSecondDay>(); };
	Simulation simulation(options);
	size_t pub = find_place(simulation, B::PUB);
	for (int minute = 0; minute < 1440; minute++) simulation.step();
	size_t there_at_midnight = simulation.places.at(pub).inside.size();
	for (int minute = 0; minute < 5; minute++) simulation.step();
	CHECK(there_at_midnight > 0);
	CHECK_EQUAL(simulation.places.at(pub).inside.size(), 0u);
}

TEST("governance: people whose work or school is shut stay at home")
{
	scenario town = busy_place();
	town.government.compliance = 1;
	Simulation simulation(under(town, { measure::SHUT_SCHOOLS, measure::SHUT_HOSPITALITY, measure::STAY_AT_HOME }, 85));
	for (int minute = 0; minute < 11 * 60; minute++) simulation.step(); // eleven on a Monday morning
	size_t pupils = 0, at_home = 0;
	for (size_t i = 0; i < simulation.agents.size(); i++)
	{
		const person_plan& plan = simulation.population.people[i];
		if (plan.daily_place == NOWHERE || plan.house == NOWHERE) continue;
		B type = simulation.places.at((size_t)plan.daily_place).type;
		if (type != B::PRIMARY_SCHOOL && type != B::SECONDARY_SCHOOL) continue;
		pupils++;
		at_home += simulation.agents[i]->get_inside() == (int)simulation.population.houses[(size_t)plan.house];
	}
	std::cout << "    " << at_home << " of " << pupils << " pupils and teachers were at home\n";
	CHECK(pupils > 30);
	CHECK(at_home * 10 > pupils * 7);
}

TEST("governance: only key workers go in when offices are told to work from home")
{
	auto in_the_office = [](double key_workers)
	{
		scenario town = busy_place();
		town.government.key_workers = key_workers;
		Simulation simulation(under(town, { measure::WORK_FROM_HOME }, 86));
		for (int minute = 0; minute < 11 * 60; minute++) simulation.step();
		size_t there = 0;
		for (size_t i = 0; i < simulation.places.count(); i++)
		{
			if (is_a(simulation.places.at(i), B::GENERIC_WORK)) there += simulation.places.at(i).inside.size();
		}
		return there;
	};
	size_t nobody = in_the_office(0), some = in_the_office(0.3), everybody = in_the_office(1);
	std::cout << "    " << everybody << " at work as usual, " << some << " when only key workers go in\n";
	CHECK_EQUAL(nobody, 0u);
	CHECK(everybody > 60);
	CHECK(some > 0 && some * 2 < everybody);
}

TEST("governance: nothing shuts the hospital, the supermarket or the park")
{
	Simulation simulation(under(busy_place(), { measure::MASKS, measure::HOSPITAL_PPE, measure::SHUT_HOSPITALITY, measure::NO_MIXING,
		measure::SHUT_SHOPS, measure::SHUT_SCHOOLS, measure::WORK_FROM_HOME, measure::STAY_AT_HOME }, 87));
	size_t shoppers = 0;
	for (int minute = 0; minute < 14 * 60; minute++)
	{
		simulation.step();
		shoppers += simulation.places.at(find_place(simulation, B::SUPERMARKET)).inside.size()
			- simulation.places.at(find_place(simulation, B::SUPERMARKET)).staff_inside;
	}
	for (B type : { B::HOSPITAL, B::SUPERMARKET, B::PARK, B::HOUSE })
	{
		CHECK(simulation.places.serving(find_place(simulation, type), 14 * 60, simulation.day()));
	}
	CHECK(shoppers > 0);
	CHECK(!simulation.places.serving(find_place(simulation, B::PUB), 14 * 60, simulation.day()));
}

TEST("governance: a ban on mixing keeps households apart, for those who keep to it")
{
	auto minutes_in_company = [](const std::vector<measure>& measures, double compliance)
	{
		scenario town = busy_place();
		town.government.compliance = compliance;
		Simulation simulation(under(town, measures, 88));
		std::pair<size_t, size_t> spent = { 0, 0 }; // in someone else's house, and at a club
		for (int minute = 0; minute < 7 * 1440; minute++)
		{
			int now = simulation.minute_of_day();
			int today = 1 << (int)simulation.day();
			simulation.step();
			for (size_t i = 0; i < simulation.agents.size() && minute % 10 == 0; i++)
			{
				int inside = simulation.agents[i]->get_inside(), house = simulation.population.people[i].house;
				if (inside == NOWHERE || house == NOWHERE || !is_a(simulation.places.at((size_t)inside), B::HOUSE)) continue;
				spent.first += inside != (int)simulation.population.houses[(size_t)house];
			}
			for (const Behaviour::meeting& club : simulation.behaviour.meetings())
			{
				if (!club.regular || !(club.on_days & today) || now < club.starts || now >= club.starts + club.lasts) continue;
				for (uint32_t member : club.who) spent.second += simulation.agents[member]->get_inside() == club.where;
			}
		}
		return spent;
	};
	auto usual = minutes_in_company({}, 1), banned = minutes_in_company({ measure::NO_MIXING }, 1), ignored = minutes_in_company({ measure::NO_MIXING }, 0);
	std::cout << "    visits: " << usual.first << " usually, " << banned.first << " when banned, " << ignored.first << " when banned and ignored\n"
		<< "    clubs: " << usual.second << " usually, " << banned.second << " when banned\n";
	CHECK(usual.first > 100);
	CHECK_EQUAL(banned.first, 0u);
	CHECK(ignored.first > 100);
	CHECK(usual.second > 200);
	CHECK(banned.second * 3 < usual.second); // some still happen to be in the same park
}

TEST("governance: people who keep to a ban on mixing do not have others in either")
{
	// One in two does as they are told. A visit takes two, so nobody calls on a household whose only friend of theirs
	// is keeping to it, whatever they think of the ban themselves.
	scenario town = busy_place();
	town.government.compliance = 0.5;
	Simulation simulation(under(town, { measure::NO_MIXING }, 881));
	size_t visits = 0, unwelcome = 0;
	for (int minute = 0; minute < 7 * 1440; minute++)
	{
		simulation.step();
		for (size_t i = 0; i < simulation.agents.size() && minute % 10 == 0; i++)
		{
			int inside = simulation.agents[i]->get_inside(), house = simulation.population.people[i].house;
			if (inside == NOWHERE || house == NOWHERE || !is_a(simulation.places.at((size_t)inside), B::HOUSE)
				|| inside == (int)simulation.population.houses[(size_t)house]) continue;
			visits++;
			bool anyone_would = false;
			for (size_t other = 0; other < simulation.agents.size(); other++)
			{
				int their_house = simulation.population.people[other].house;
				if (their_house != NOWHERE && inside == (int)simulation.population.houses[(size_t)their_house]) anyone_would |= simulation.behaviour.may_meet(other);
			}
			unwelcome += !anyone_would || !simulation.behaviour.may_meet(i);
		}
	}
	std::cout << "    " << visits << " visits seen, " << unwelcome << " of them where nobody would have them\n";
	CHECK(visits > 20);
	CHECK_EQUAL(unwelcome, 0u);
}

TEST("governance: told to stay at home, people go out for food and air and nothing else")
{
	auto visitors = [](const std::vector<measure>& measures, B type)
	{
		scenario town = busy_place();
		town.government.compliance = 1;
		Simulation simulation(under(town, measures, 89));
		size_t minutes = 0;
		for (int minute = 0; minute < 3 * 1440; minute++)
		{
			simulation.step();
			const Places::building& place = simulation.places.at(find_place(simulation, type));
			minutes += place.inside.size() - place.staff_inside;
		}
		return minutes;
	};
	CHECK(visitors({}, B::CAFE) > 100);
	CHECK_EQUAL(visitors({ measure::STAY_AT_HOME }, B::CAFE), 0u); // though it is still open
	CHECK(visitors({ measure::STAY_AT_HOME }, B::SUPERMARKET) > 100);
	CHECK(visitors({ measure::STAY_AT_HOME }, B::PARK) > 0);
}

TEST("governance: told to stay at home, people go out once a day at most")
{
	auto most_trips_in_a_day = [](const std::vector<measure>& measures)
	{
		scenario town = busy_place();
		town.government.compliance = 1;
		Simulation simulation(under(town, measures, 90));
		size_t most = 0;
		for (int day = 0; day < 2; day++)
		{
			std::vector<size_t> trips(simulation.agents.size(), 0);
			std::vector<bool> was_at_home(simulation.agents.size(), false);
			for (int minute = 0; minute < 1440; minute++)
			{
				simulation.step();
				for (size_t i = 0; i < simulation.agents.size(); i++)
				{
					const person_plan& plan = simulation.population.people[i];
					if (plan.house == NOWHERE || plan.daily_place != NOWHERE) continue; // going to work is another matter
					bool at_home = simulation.agents[i]->get_inside() == (int)simulation.population.houses[(size_t)plan.house];
					trips[i] += was_at_home[i] && !at_home;
					was_at_home[i] = at_home;
				}
			}
			most = std::max(most, *std::max_element(trips.begin(), trips.end()));
		}
		return most;
	};
	CHECK(most_trips_in_a_day({}) > 2);
	CHECK_EQUAL(most_trips_in_a_day({ measure::STAY_AT_HOME }), 1u);
}

namespace
{
	// Puts everyone in one place, as visitors, and leaves them there for a minute under these orders.
	void gather(Simulation& simulation, size_t where)
	{
		for (auto& agent : simulation.agents)
		{
			simulation.places.leave(*agent);
			simulation.places.enter(where, *agent, false);
		}
	}

	size_t wearing_something(const Simulation& simulation)
	{
		size_t covered = 0;
		for (auto& agent : simulation.agents) covered += agent->lets_in() < 1 && agent->lets_out() < 1;
		return covered;
	}
}

TEST("governance: masks are worn in the shop and on the bus, by those who comply, and not at home or over dinner")
{
	scenario town = town_from({ "fill house 0 0 9 9 large", "place supermarket 20 5 capacity=300 staff=0", "place restaurant 21 5 capacity=300 staff=0",
		"place work 22 5 capacity=300 staff=0", "place primary-school 23 5 capacity=300 staff=0", "station 24 5 bus", "station 24 20 bus",
		"line A bus", "stop A 24 5", "stop A 24 20" }, 200);
	change_scenario(town, "ages", "0,0,100,0,0");
	town.government.compliance = 0.8;
	town.government.mask_protects_others = 0.5;
	town.government.mask_protects_wearer = 0.25;

	auto covered_in = [&town](const std::vector<measure>& measures, auto where)
	{
		Simulation simulation(under(town, measures, 91));
		gather(simulation, where(simulation));
		simulation.governance->pass_a_minute(0, simulation.places, simulation.agents);
		for (auto& agent : simulation.agents)
		{
			if (agent->lets_in() == 1) continue;
			CHECK_EQUAL(agent->lets_in(), 0.75);
			CHECK_EQUAL(agent->lets_out(), 0.5);
			CHECK(simulation.governance->complies(agent->number()));
		}
		//everyone there who does as they are told, and nobody else
		size_t should_be = 0;
		for (Agent* agent : simulation.places.at(where(simulation)).inside) should_be += simulation.governance->complies(agent->number());
		size_t covered = wearing_something(simulation);
		CHECK(covered == 0 || covered == should_be);
		return covered;
	};
	auto type = [](B which) { return [which](const Simulation& simulation) { return find_place(simulation, which); }; };
	auto bus = [](const Simulation& simulation) { return simulation.transport.vehicles()[0]; };
	CHECK_EQUAL(covered_in({ measure::MASKS }, type(B::SUPERMARKET)), 160u); // eight in ten of two hundred
	CHECK_EQUAL(covered_in({}, type(B::SUPERMARKET)), 0u);
	CHECK(covered_in({ measure::MASKS }, bus) > 50); // of the hundred it holds
	CHECK_EQUAL(covered_in({ measure::MASKS }, type(B::RESTAURANT)), 0u);
	CHECK_EQUAL(covered_in({ measure::MASKS }, type(B::GENERIC_WORK)), 0u);
	CHECK_EQUAL(covered_in({ measure::MASKS }, type(B::PRIMARY_SCHOOL)), 0u);
	CHECK_EQUAL(covered_in({ measure::MASKS }, type(B::HOUSE)), 0u);
}

TEST("governance: masks come off again when the order is lifted or people leave")
{
	scenario town = town_from({ "fill house 0 0 9 9 large", "place supermarket 20 5 capacity=300 staff=0" }, 100);
	change_scenario(town, "ages", "0,0,100,0,0");
	town.government.compliance = 1;
	simulation_options options;
	options.seed = 92;
	options.town = town;
	struct ForADay : Government
	{
		orders decide(const situation& today) override
		{
			orders what;
			what.in_force[(size_t)measure::MASKS] = today.day == 0;
			return what;
		}
	};
	options.government = [](const government_settings&) { return std::make_unique<ForADay>(); };
	Simulation simulation(options);
	gather(simulation, find_place(simulation, B::SUPERMARKET));
	simulation.governance->pass_a_minute(0, simulation.places, simulation.agents);
	CHECK_EQUAL(wearing_something(simulation), 100u);
	for (size_t i = 0; i < 50; i++) simulation.places.leave(*simulation.agents[i]);
	simulation.governance->pass_a_minute(1, simulation.places, simulation.agents);
	CHECK_EQUAL(wearing_something(simulation), 50u);
	simulation.governance->pass_a_minute(1440, simulation.places, simulation.agents);
	CHECK_EQUAL(wearing_something(simulation), 0u);
}

TEST("governance: at every minute everyone is wearing what they should be where they are")
{
	// Only those who go in or out of somewhere are looked at each minute, so this looks at everyone. The orders come in
	// on the second day and are lifted on the fourth.
	class ForAWhile : public Government
	{
	public:
		orders decide(const situation& today) override
		{
			orders now;
			now.in_force[(size_t)measure::MASKS] = now.in_force[(size_t)measure::HOSPITAL_PPE] = today.day == 1 || today.day == 2;
			now.vaccinate = today.day == 2;
			return now;
		}
	};
	scenario_editor editor;
	editor.start(busy_place(300));
	std::ostringstream out_of_it;
	for (std::string command : { "station 16 12 bus", "station 28 7 bus", "line Loop bus", "stop Loop 16 12", "stop Loop 28 7" })
	{
		CHECK_EQUAL(run_command(editor, command, out_of_it), "");
	}
	scenario town = editor.town();
	town.government.ppe_stock = 1000;
	town.government.vaccine_ready = 0;
	town.government.vaccine_takes = 0;
	town.government.vaccine_a_day = 0.3;
	simulation_options options = under(town, {}, 931);
	options.government = [](const government_settings&) { return std::make_unique<ForAWhile>(); };
	Simulation simulation(options);
	auto same = [](double one, double other) { return std::abs(one - other) < 1e-6; };
	size_t wrong = 0, masked = 0, equipped = 0, vaccinated = 0;
	for (int minute = 0; minute < 4 * 1440; minute++)
	{
		simulation.step();
		bool ordered = minute / 1440 == 1 || minute / 1440 == 2;
		for (size_t i = 0; i < simulation.agents.size(); i++)
		{
			const Agent& agent = *simulation.agents[i];
			double out = 1, in = 1;
			if (ordered && agent.get_inside() != NOWHERE)
			{
				const Places::building& place = simulation.places.at((size_t)agent.get_inside());
				if (place.type == B::HOSPITAL && agent.working_here())
				{
					out = in = 1 - town.government.ppe_protects;
					equipped++;
				}
				else if (masks_worn_in(place) && simulation.governance->complies(i) && simulation.population.people[i].age >= 11 && !agent.in_hospital())
				{
					out = 1 - town.government.mask_protects_others;
					in = 1 - town.government.mask_protects_wearer;
					masked++;
				}
			}
			if (simulation.governance->vaccinated(i))
			{
				in *= 1 - town.government.vaccine_against_catching;
				vaccinated++;
			}
			wrong += !same(agent.lets_out(), out) || !same(agent.lets_in(), in);
		}
	}
	CHECK_EQUAL(wrong, 0u);
	CHECK(masked > 0);
	CHECK(equipped > 0);
	CHECK(vaccinated > 0);
}

TEST("governance: masks cut what a crowded shop passes round")
{
	auto caught = [](const std::vector<measure>& measures, unsigned int seed)
	{
		scenario town = town_from({ "fill house 0 0 9 9 large", "place supermarket 20 5 capacity=400 staff=0" }, 400);
		change_scenario(town, "ages", "0,0,100,0,0");
		town.disease.infection_chance = 0.002;
		Simulation simulation(under(town, measures, seed));
		gather(simulation, find_place(simulation, B::SUPERMARKET));
		simulation.infection->start_them_off({ simulation.agents.begin(), simulation.agents.begin() + 100 });
		for (uint32_t minute = 0; minute < 120; minute++)
		{
			simulation.governance->pass_a_minute(minute, simulation.places, simulation.agents);
			simulation.infection->run_infection(Infection::infection_type::INDOORS);
		}
		return simulation.infection->num_latent();
	};
	unsigned int bare = 0, masked = 0;
	for (unsigned int seed = 930; seed < 936; seed++) // enough goes at it that luck does not decide
	{
		bare += caught({}, seed);
		masked += caught({ measure::MASKS }, seed);
	}
	std::cout << "    two hours among a hundred infectious: " << bare << " of 1800 caught it, " << masked << " with masks\n";
	CHECK(bare > 400);
	CHECK(masked * 4 < bare * 3);
}

namespace
{
	// A town with a hospital and twenty of its staff on the ward.
	struct ward
	{
		Simulation simulation;
		size_t hospital;
		std::vector<Agent*> on_shift;

		ward(const scenario& town, const std::vector<measure>& measures, unsigned int seed) : simulation(under(town, measures, seed))
		{
			hospital = find_place(simulation, B::HOSPITAL);
			for (size_t i = 0; i < simulation.agents.size() && on_shift.size() < 20; i++)
			{
				if (simulation.population.people[i].staff && simulation.population.people[i].daily_place == (int)hospital) on_shift.push_back(simulation.agents[i].get());
			}
			come_in();
		}
		void come_in() { for (Agent* nurse : on_shift) simulation.places.enter(hospital, *nurse, true); }
		void go_home() { for (Agent* nurse : on_shift) simulation.places.leave(*nurse); }
		void minute(uint32_t count) { simulation.governance->pass_a_minute(count, simulation.places, simulation.agents); }
		size_t protected_staff() const
		{
			size_t covered = 0;
			for (Agent* nurse : on_shift) covered += nurse->lets_in() < 0.5 && nurse->lets_out() < 0.5;
			return covered;
		}
	};

	scenario hospital_town()
	{
		scenario town = town_from({ "fill house 0 0 9 9 large", "place hospital 20 5 capacity=300 staff=40" }, 200);
		change_scenario(town, "ages", "0,0,100,0,0");
		town.government.ppe_protects = 0.8;
		town.government.ppe_a_day = 0;
		return town;
	}
}

TEST("governance: hospital equipment does nothing until the government declares it")
{
	scenario town = hospital_town();
	ward undeclared(town, { measure::MASKS, measure::NO_MIXING }, 94); // everything short of it
	undeclared.minute(0);
	CHECK_EQUAL(undeclared.on_shift.size(), 20u);
	CHECK_EQUAL(undeclared.protected_staff(), 0u);
	CHECK_EQUAL(undeclared.simulation.governance->ppe_in_store(), 200.0); // five for each of the forty, still in their boxes

	ward declared(town, { measure::HOSPITAL_PPE }, 94);
	Agent& patient = **std::find_if(declared.simulation.agents.begin(), declared.simulation.agents.end(),
		[&](auto& agent) { return std::find(declared.on_shift.begin(), declared.on_shift.end(), agent.get()) == declared.on_shift.end(); });
	declared.simulation.places.enter(declared.hospital, patient, false);
	declared.minute(0);
	CHECK_EQUAL(declared.protected_staff(), 20u);
	CHECK_EQUAL(patient.lets_in(), 1.0); // for the staff, not the patients
	CHECK_EQUAL(declared.simulation.governance->ppe_in_store(), 180.0);
}

TEST("governance: a set of equipment lasts a shift, and when there are none left people go without")
{
	scenario town = hospital_town();
	town.government.ppe_stock = 0.75; // thirty sets between forty staff
	ward staff(town, { measure::HOSPITAL_PPE }, 95);
	for (uint32_t minute = 0; minute < 8 * 60; minute++) staff.minute(minute);
	CHECK_EQUAL(staff.protected_staff(), 20u);
	CHECK_EQUAL(staff.simulation.governance->ppe_in_store(), 10.0); // one each, however long the shift

	staff.go_home();
	staff.minute(8 * 60);
	CHECK_EQUAL(staff.protected_staff(), 0u); // it is not worn home
	staff.come_in();
	staff.minute(8 * 60 + 1);
	CHECK_EQUAL(staff.protected_staff(), 10u); // a fresh set each, as far as they go
	CHECK_EQUAL(staff.simulation.governance->ppe_in_store(), 0.0);
}

TEST("governance: more equipment comes some days after it is first asked for, and keeps coming")
{
	scenario town = hospital_town();
	town.government.ppe_stock = 0;
	town.government.ppe_a_day = 0.25; // ten sets a day
	town.government.ppe_arrives_after = 2;
	ward staff(town, { measure::HOSPITAL_PPE }, 96);
	for (auto [day, covered] : { std::pair{ 0u, 0u }, { 1u, 0u }, { 2u, 10u }, { 3u, 20u } })
	{
		staff.minute(day * 1440);
		CHECK_EQUAL(staff.protected_staff(), covered);
	}
	ward unasked(town, {}, 96);
	for (uint32_t day = 0; day < 4; day++) unasked.minute(day * 1440);
	CHECK_EQUAL(unasked.simulation.governance->ppe_in_store(), 0.0);
}

TEST("governance: a nurse taken badly ill on shift becomes a patient, and goes back to work when they are over it")
{
	scenario town = hospital_town();
	town.disease.hospital_chance.chance[2] = 1;
	town.disease.death_chance.chance[2] = 0;
	town.disease.infection_chance = 0;
	town.disease.infectious_mean = 4 * 1440;
	town.disease.infectious_sd = 0;
	Simulation simulation(under(town, { measure::HOSPITAL_PPE }, 951));
	size_t hospital = find_place(simulation, B::HOSPITAL);
	auto on_shift = [&](const std::shared_ptr<Agent>& agent) { return agent->get_inside() == (int)hospital && agent->working_here(); };
	std::shared_ptr<Agent> nurse;
	for (int minute = 0; minute < 2 * 1440 && nurse == nullptr; minute++)
	{
		simulation.step();
		auto found = std::find_if(simulation.agents.begin(), simulation.agents.end(), on_shift);
		if (found != simulation.agents.end()) nurse = *found;
	}
	CHECK(nurse != nullptr);
	if (nurse == nullptr) return;

	simulation.infection->start_them_off({ nurse });
	nurse->set_ready_for_care(true); // already bad, in the middle of a shift
	simulation.step();
	CHECK(nurse->in_hospital());
	CHECK(!nurse->working_here());
	CHECK_EQUAL(nurse->lets_in(), 1.0); // their equipment is for those looking after them
	bool worked_while_ill = false, left_the_ward = false;
	int back_at_work = -1;
	for (int minute = 0; minute < 14 * 1440 && back_at_work < 0; minute++)
	{
		simulation.step();
		bool ill = nurse->get_infection_state() == Agent::infection_state::INFECTED;
		worked_while_ill |= ill && nurse->working_here();
		left_the_ward |= ill && !nurse->in_hospital();
		if (!ill && nurse->get_inside() == (int)hospital)
		{
			CHECK(!(nurse->in_hospital() && simulation.behaviour.working_now(nurse->number(), (int)hospital, simulation.minute_of_day(), simulation.day())));
			if (nurse->working_here()) back_at_work = minute;
		}
	}
	CHECK(!worked_while_ill);
	CHECK(!left_the_ward);
	CHECK(back_at_work > 0);
}

TEST("governance: equipment spares the hospital's staff")
{
	auto staff_who_caught_it = [](const std::vector<measure>& measures, unsigned int seed)
	{
		scenario town = hospital_town();
		town.disease.infection_chance = 0.0015;
		ward staff(town, measures, seed);
		std::vector<std::shared_ptr<Agent>> patients;
		for (auto& agent : staff.simulation.agents)
		{
			if (patients.size() >= 30 || agent->get_inside() == (int)staff.hospital) continue;
			staff.simulation.places.enter(staff.hospital, *agent, false);
			patients.push_back(agent);
		}
		staff.simulation.infection->start_them_off(patients);
		for (uint32_t minute = 0; minute < 180; minute++)
		{
			staff.minute(minute);
			staff.simulation.infection->run_infection(Infection::infection_type::INDOORS);
		}
		return staff.simulation.infection->num_latent();
	};
	unsigned int without = 0, with = 0;
	for (unsigned int seed = 970; seed < 990; seed++)
	{
		without += staff_who_caught_it({}, seed);
		with += staff_who_caught_it({ measure::HOSPITAL_PPE }, seed);
	}
	std::cout << "    " << without << " of 400 staff caught it without equipment, " << with << " with it\n";
	CHECK(without > 80);
	CHECK(with * 2 < without);
}

TEST("governance: vaccine goes to hospital staff and then the oldest first, as fast as there are doses")
{
	scenario town = town_from({ "fill house 0 0 14 9", "place hospital 20 5 capacity=300 staff=20" }, 400);
	town.government.vaccine_a_day = 0.05; // twenty a day
	town.government.vaccine_uptake = 1;
	town.government.vaccine_ready = 2;
	Simulation simulation(under(town, {}, 98, nullptr, true));
	Governance& governance = *simulation.governance;
	auto had_it = [&](auto counts)
	{
		size_t total = 0;
		for (size_t i = 0; i < simulation.agents.size(); i++) total += governance.vaccinated(i) && counts(simulation.population.people[i]);
		return total;
	};
	auto everyone = [](const person_plan&) { return true; };
	auto on_the_wards = [](const person_plan& person) { return person.staff; };

	for (uint32_t day = 0; day < 2; day++) governance.pass_a_minute(day * 1440, simulation.places, simulation.agents);
	CHECK_EQUAL(had_it(everyone), 0u); // it does not exist yet
	governance.pass_a_minute(2 * 1440, simulation.places, simulation.agents);
	CHECK_EQUAL(had_it(everyone), 20u);
	CHECK_EQUAL(had_it(on_the_wards), 20u);
	for (uint32_t day = 3; day < 6; day++) governance.pass_a_minute(day * 1440, simulation.places, simulation.agents);
	CHECK_EQUAL(had_it(everyone), 80u);
	uint32_t youngest_vaccinated = 200, oldest_waiting = 0;
	for (size_t i = 0; i < simulation.agents.size(); i++)
	{
		const person_plan& person = simulation.population.people[i];
		if (person.staff) continue;
		if (governance.vaccinated(i)) youngest_vaccinated = std::min(youngest_vaccinated, person.age);
		else oldest_waiting = std::max(oldest_waiting, person.age);
	}
	CHECK(youngest_vaccinated >= oldest_waiting);

	for (uint32_t day = 6; day < 40; day++) governance.pass_a_minute(day * 1440, simulation.places, simulation.agents);
	CHECK_EQUAL(had_it([](const person_plan& person) { return person.age < 12; }), 0u);
	CHECK_EQUAL(had_it([](const person_plan& person) { return person.age >= 12; }), had_it(everyone));
	CHECK(had_it(everyone) > 300);
	governance.pass_a_minute(40 * 1440, simulation.places, simulation.agents);
	CHECK_EQUAL(governance.what_it_knows().vaccinated, (double)had_it(everyone) / 400);
}

TEST("governance: a vaccine takes a while to work, and then keeps people from catching it or being badly ill")
{
	scenario town = town_from({ "fill house 0 0 14 9 large", "place supermarket 20 5 capacity=600 staff=0" }, 500);
	change_scenario(town, "ages", "0,0,100,0,0");
	change_scenario(town, "disease.hospital_chance", "1,1,1,1,1");
	town.government.vaccine_a_day = 1;
	town.government.vaccine_uptake = 1;
	town.government.vaccine_ready = 0;
	town.government.vaccine_takes = 10;
	town.government.vaccine_against_catching = 0.6;
	town.government.vaccine_against_illness = 0.8;
	Simulation simulation(under(town, {}, 99, nullptr, true));
	Agent& somebody = *simulation.agents[7];
	double before = somebody.takes_in();
	for (uint32_t day = 0; day < 10; day++) simulation.governance->pass_a_minute(day * 1440, simulation.places, simulation.agents);
	CHECK(simulation.governance->vaccinated(7));
	CHECK_EQUAL(somebody.takes_in(), before);
	for (uint32_t day = 10; day < 14; day++) simulation.governance->pass_a_minute(day * 1440, simulation.places, simulation.agents);
	CHECK(std::abs(somebody.takes_in() - 0.4 * before) < 1e-6); // once, not again every day

	simulation.infection->start_them_off(simulation.agents); // those who catch it all the same
	size_t need_a_bed = 0;
	for (auto& agent : simulation.agents) need_a_bed += agent->needs_care();
	std::cout << "    " << need_a_bed << " of 500 vaccinated needed a bed, where all would have\n";
	CHECK(need_a_bed > 50 && need_a_bed < 160); // a fifth
}

TEST("governance: the rules, left to themselves, hold back an outbreak")
{
	auto run = [](government_model model)
	{
		scenario town = busy_place(300);
		town.disease = disease_profile();
		town.government.model = model;
		simulation_options options;
		options.seed = 100;
		options.town = town;
		Simulation simulation(options);
		std::vector<std::shared_ptr<Agent>> first;
		for (size_t i = 0; i < simulation.agents.size(); i += 15) first.push_back(simulation.agents[i]);
		simulation.infection->start_them_off(first);
		uint32_t strictest = 0;
		for (int minute = 0; minute < 21 * 1440; minute++)
		{
			simulation.step();
			if (simulation.governance != nullptr) strictest = std::max(strictest, simulation.governance->in_force().level);
		}
		return std::pair{ 300 - simulation.infection->num_sucept(), strictest };
	};
	auto [ungoverned, none] = run(government_model::NONE);
	auto [governed, strictest] = run(government_model::RULES);
	std::cout << "    " << ungoverned << " of 300 caught it in three weeks with no government, " << governed << " with one, which reached level " << strictest << "\n";
	CHECK_EQUAL(none, 0u);
	CHECK(strictest > 0);
	CHECK(governed * 4 < ungoverned * 3);
}

TEST("governance: a run writes down what the government did, if there was one")
{
	std::string path = temp_file("covidsim_governed.cvsn");
	scenario town = busy_place(200);
	CHECK_EQUAL(save_scenario(town, path), "");
	Results without = run_program("ungoverned", "--seed 1 --scenario \"" + path + "\" --days 1");
	CHECK_EQUAL(without.count("level"), 0u);

	change_scenario(town, "government", "rules");
	change_scenario(town, "government.beds_for_level", "0,0,2"); // level 2 from the start
	change_scenario(town, "government.vaccine_ready", "1");
	change_scenario(town, "government.vaccine_a_day", "0.05");
	CHECK_EQUAL(save_scenario(town, path), "");
	Results with = run_program("governed", "--seed 1 --scenario \"" + path + "\" --days 2");
	for (const char* name : { "level", "equipment", "vaccinated" }) CHECK_EQUAL(with[name].size(), 2u * 1440u);
	if (with["level"].size() == 2 * 1440 && with["vaccinated"].size() == 2 * 1440 && with["equipment"].size() == 2 * 1440)
	{
		CHECK_EQUAL(with["level"].front(), 2);
		CHECK_EQUAL(with["vaccinated"][1439], 0);
		CHECK_EQUAL(with["vaccinated"][1440], 10); // one in twenty of two hundred
		CHECK(with["equipment"].back() < with["equipment"].front());
	}
	std::filesystem::remove(path);
}
