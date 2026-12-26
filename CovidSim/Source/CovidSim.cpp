#include <iostream>
#include <sstream>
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

	Simulation simulation(options);
	output data_out(output::DATA::ON, output::DATA::ON, output::DATA::ON, output::DATA::ON, output::DATA::ON, output::DATA::ON,
		simulation.infection);

	if (simulation.governance != nullptr) data_out.add_governance(simulation.governance.get());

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
	Log::info("DONE");

	if (!options.town.changes.empty())
	{
		const Transport::disruption& buses = simulation.transport.disrupted();
		std::cout << "Because of closed roads: " << simulation.movement().walks_over_open_ground() << " walks partly over open ground, " << simulation.cars.not_driven()
			<< " journeys not driven, " << simulation.cars.sent_round() << " cars sent another way, " << simulation.cars.parked_short() << " journeys parked short, "
			 << simulation.cars.walks_back() << " walks back to a car, "
			<< buses.lines_diverted << " bus lines diverted, " << buses.stops_missed << " stops missed out, " << buses.lines_suspended << " lines suspended, "
			<< buses.put_down_early << " people put down early" << std::endl;
	}

	std::cout << "Infected: " << simulation.infection->num_infected() << std::endl;
	std::cout << "Recovered: " << simulation.infection->num_recovered() << std::endl;
}
