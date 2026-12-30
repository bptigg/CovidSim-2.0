#include <iostream>
#include <sstream>
#include <algorithm>
#include <string>

#include "Log.h"
#include "Output.h"
#include "Roads.h"
#include "Simulation.h"

#ifdef _WIN32
#include <Windows.h>
#endif

const char* const USAGE = "Usage: CovidSim [--scenario file.cvsn] [--seed number] [--days number] [--people number]";

//Returns what is wrong with the options, or an empty string.
std::string read_options(int argc, char* argv[], simulation_options& options)
{
	std::string scenario_file;
	bool people_given = false;
	bool days_given = false;
	unsigned int days = 0;

	for (int i = 1; i < argc; i += 2)
	{
		std::string name = argv[i];
		if (i + 1 == argc) { return USAGE; }
		if (name == "--scenario")
		{
			scenario_file = argv[i + 1];
			continue;
		}

		std::istringstream value(argv[i + 1]);
		unsigned int number = 0;
		if ((value >> number).fail() || value.peek() != std::istringstream::traits_type::eof() || argv[i + 1][0] == '-') { return USAGE; }

		if (name == "--seed") { options.seed = number; }
		else if (name == "--days") { days = number; days_given = true; }
		else if (name == "--people")
		{
			options.town.people = number;
			options.town.grid_size = town_size(number);
			people_given = true;
		}
		else { return USAGE; }
	}

	if (scenario_file.empty() == false)
	{
		if (people_given) { return "The number of people is part of the scenario, so --people cannot be used with --scenario."; }
		std::string problem = load_scenario(options.town, scenario_file);
		if (problem.empty() == false) { return problem; }
	}
	if (days_given) { options.town.days = days; }
	return check_scenario(options.town);
}

bool escape_pressed()
{
#ifdef _WIN32
	return (GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0;
#else
	return false;
#endif
}

int main(int argc, char* argv[])
{
	simulation_options options;
	std::string problem = read_options(argc, argv, options);
	if (problem.empty() == false)
	{
		std::cerr << problem << std::endl;
		return 1;
	}
	std::cout << options.town.name << ": " << options.town.people << " people, " << options.town.days << " days, " << options.town.disease.name << std::endl;
	std::cout << "Seed: " << options.seed << std::endl;

	for (const std::string& problem : cut_off_places(options.town, 10)) std::cout << problem << " They cross open ground instead." << std::endl;

	for (const scenario_building& building : options.town.buildings)
	{
		if (building.type != building_type::HOSPITAL || building.beds > 0) continue;
		std::cout << "The hospital at " << building.x << " " << building.y << " has no beds set, so patients and staff share its " << building.capacity
			<< " places and staff can be turned away. To set them: change " << building.x << " " << building.y << " beds=N" << std::endl;
	}

	if (options.town.crime.offences && options.town.crime.police && std::none_of(options.town.buildings.begin(), options.town.buildings.end(),
		[](const scenario_building& building) { return building.type == building_type::POLICE; }))
	{
		std::cout << "The police are on but there is no police station, so no crime is recorded. To place one: place police X Y" << std::endl;
	}

	Simulation simulation(options);
	if (simulation.prison != nullptr)
	{
		for (const std::string& warning : simulation.prison->warnings()) std::cout << warning << std::endl;
	}
	output data_out(output::DATA::ON, output::DATA::ON, output::DATA::ON, output::DATA::ON, output::DATA::ON, output::DATA::ON,
		simulation.infection);

	if (simulation.governance != nullptr) data_out.add_governance(simulation.governance.get());
	if (simulation.approval != nullptr) data_out.add_approval(simulation.approval.get());
	if (simulation.money != nullptr && simulation.money->budgets()) data_out.add_money(simulation.money.get());
	data_out.add_run(simulation, options.town, options.seed);

	Log::info("MODEL STARTS");

	unsigned int max_count = options.town.days * CONSTANTS::DAY_LENGTH;
	for (unsigned int count = 0; count < max_count; count++)
	{
		if (escape_pressed())
		{
			Log::warning("MODEL ENDED BY USER");
			break;
		}
		simulation.step();
		data_out.record();
	}
	data_out.write_transport(simulation.transport.record(), options.town);
	data_out.write_no_bed(simulation.behaviour.no_bed());
	if (simulation.crime != nullptr) data_out.write_crime(*simulation.crime, simulation.crime->anyone_to_tell(simulation.governance.get()));
	if (simulation.harm != nullptr) data_out.write_harm(*simulation.harm);
	if (simulation.police != nullptr) data_out.write_police(*simulation.police);
	if (simulation.prison != nullptr) data_out.write_prison(*simulation.prison);
	Log::info("DONE");

	if (simulation.crime != nullptr)
	{
		//breaking a rule is counted by itself, and never among the crimes
		crime_day total;
		uint32_t broken = 0;
		for (const crime_day& one : simulation.crime->days())
		{
			broken += one.committed[(size_t)offence::RULE_BREAKING];
			for (size_t o = (size_t)offence::RULE_BREAKING + 1; o < crime_settings::DRAWN; o++)
			{
				total.committed[0] += one.committed[o];
				total.discovered[0] += one.discovered[o];
				total.reported[0] += one.reported[o];
				total.recorded[0] += one.recorded[o];
			}
		}
		std::cout << "Crime: " << total.committed[0] << " committed, " << total.discovered[0] << " discovered, ";
		if (simulation.crime->anyone_to_tell(simulation.governance.get())) std::cout << total.reported[0] << " reported, " << total.recorded[0] << " recorded";
		else std::cout << "not recorded";
		std::cout << "; rules broken " << broken << " times";
		if (simulation.harm != nullptr)
		{
			uint32_t hurt = 0, breaches = 0;
			for (const harm_day& one : simulation.harm->days()) { hurt += one.newly_hurt; breaches += one.breaches; }
			std::cout << "; hurt " << hurt << ", breaches " << breaches;
		}
		std::cout << std::endl;
	}

	if (simulation.police != nullptr)
	{
		size_t closed = 0, waiting = 0;
		for (const police_case& one : simulation.police->cases())
		{
			closed += one.stage == case_stage::CLOSED;
			waiting += one.stage == case_stage::TO_ARREST;
		}
		std::cout << "Police: " << simulation.police->officers().size() << " officers, " << simulation.police->cases().size()
			<< " cases taken on, " << closed << " closed, " << waiting << " waiting for an arrest";
		if (!simulation.police->ever_bound()) std::cout << "; police capacity never bound";
		std::cout << std::endl;
		police_day total;
		for (const police_day& one : simulation.police->days())
		{
			total.arrests += one.arrests;
			total.no_action += one.no_action;
			total.fined += one.fined;
			total.prison += one.prison;
			total.rules_noticed += one.rules_noticed;
			total.rules_fined += one.rules_fined;
		}
		std::cout << "Police: " << total.arrests << " arrests; cases ended " << total.no_action << " with no further action, " << total.fined
			<< " with a fine, " << total.prison << " for prison; " << total.rules_noticed << " breaches noticed, " << total.rules_fined
			<< " fined" << std::endl;
		std::cout << "Police: deterrence strength (level x officer hours a week / residents) / (0.5 x 80 / 600) = ("
			<< simulation.police->plan().level << " x " << simulation.police->officer_hours_a_week() << " / " << simulation.population.people.size()
			<< ") / (0.5 x 80 / 600) = " << simulation.police->deterrence_strength() << "; the pushed part of crime is multiplied by "
			<< simulation.police->deterrence() << std::endl;
	}

	if (simulation.prison != nullptr)
	{
		const Prison& prison = *simulation.prison;
		std::cout << "Prison: " << prison.size().places << " places, " << simulation.population.guards.size() << " guards, "
			<< prison.sentences().size() << " sentences; caught inside: " << prison.caught_by_outsiders() << " by outsiders, "
			<< prison.caught_by_guards() << " by guards, " << prison.caught_by_prisoners() << " by townspeople serving time" << std::endl;
		//139 prisoners for each 100,000 people: England and Wales, October 2026, from the World Prison Brief
		const size_t people = simulation.population.people.size();
		char real[16];
		std::snprintf(real, sizeof(real), "%.1f", 139.0 * (double)people / 100000);
		std::cout << "Real prisons hold about " << real << " for a town of " << people << "; this one holds " << prison.size().places
			<< ". The real figures, 139 per 100,000 people and so 0.83 per 600, are for comparison and are not targets."
			<< std::endl;
	}

	if (!options.town.changes.empty())
	{
		const Transport::disruption& buses = simulation.transport.disrupted();
		std::cout << (options.town.slowdowns.empty() ? "Because of closed roads: " : "Because of closed and slower roads: ") << simulation.movement().walks_over_open_ground() << " walks partly over open ground, " << simulation.cars.not_driven()
			<< " journeys not driven, " << simulation.cars.sent_round() << " cars sent another way, " << simulation.cars.parked_short() << " journeys parked short, "
			<< buses.lines_diverted << " bus lines diverted, " << buses.stops_missed << " stops missed out, " << buses.lines_suspended << " lines suspended, "
			<< buses.put_down_early << " people put down early" << std::endl;
	}
	else if (!options.town.slowdowns.empty())
	{
		std::cout << "Because of slower roads: " << simulation.cars.sent_round() << " cars sent another way, " << simulation.transport.disrupted().lines_diverted << " bus lines diverted" << std::endl;
	}

	const Cars& cars = simulation.cars;
	const Parking& parking = cars.parking();
	if (cars.walks_back() > 0) std::cout << "Cars left away from the door: " << cars.walks_back() << " walks back to one" << std::endl;
	if (parking.limited() && options.town.cars.owned > 0)
	{
		const Cars::parking_troubles& troubles = cars.troubles();
		const char* const KINDS[] = { "On drives", "At the kerb", "For staff", "For visitors", "In car parks" };
		for (size_t kind = 0; kind < (size_t)parking_kind::COUNT; kind++)
		{
			const Parking::tally& all = parking.all_of((parking_kind)kind);
			if (all.spaces > 0) std::cout << KINDS[kind] << ": " << all.spaces << " parking spaces, " << all.most_taken << " taken at the busiest, " << all.turned_away << " drivers turned away" << std::endl;
		}
		std::cout << "Parking: " << troubles.searching << " minutes looking for a space, " << troubles.walking << " walking from one, "
			<< troubles.gone_home << " journeys where the car went home (" << troubles.dropped << " given up after that), " << troubles.no_space << " cars left where they may not be" << std::endl;
		std::cout << "Minutes spent sharing: a car " << troubles.sharing_a_car << ", a bus or train " << simulation.transport.minutes_aboard() << std::endl;
		size_t wanted = troubles.no_car + cars.all().size();
		if (troubles.no_car > 0) std::cout << troubles.no_car << " of " << wanted << " cars had nowhere to be kept, so their households do without"
			<< (troubles.no_car * 20 > wanted ? ". That is a lot: give more houses a drive, or the streets more spaces." : ".") << std::endl;
	}

	if (simulation.money != nullptr && simulation.money->budgets())
	{
		std::cout << "Household money: the jobs the town began with pay " << simulation.money->average_wage()
			<< " on average for a day worked, where 1 is what the figures are given in" << std::endl;
	}

	if (!simulation.behaviour.no_bed().empty()) std::cout << "Needed a hospital bed when there was none: " << simulation.behaviour.no_bed().size() << std::endl;
	std::cout << "Infected: " << simulation.infection->num_infected() << std::endl;
	std::cout << "Recovered: " << simulation.infection->num_recovered() << std::endl;
}
