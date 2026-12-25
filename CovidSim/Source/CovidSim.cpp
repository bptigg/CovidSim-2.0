#include <iostream>
#include <sstream>
#include <string>

#include "Log.h"
#include "Output.h"
#include "Simulation.h"

#ifdef _WIN32
#include <Windows.h>
#endif

bool read_options(int argc, char* argv[], simulation_options& options)
{
	for (int i = 1; i < argc; i += 2)
	{
		std::string name = argv[i];
		std::istringstream value(i + 1 < argc ? argv[i + 1] : "");
		unsigned int number = 0;
		if ((value >> number).fail() || value.peek() != std::istringstream::traits_type::eof() || std::string(argv[i + 1])[0] == '-')
		{
			return false;
		}

		if (name == "--seed") { options.seed = number; }
		else if (name == "--days") { options.days = number; }
		else if (name == "--people") { options.people = number; }
		else { return false; }
	}
	return options.people >= MIN_PEOPLE;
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
	if (read_options(argc, argv, options) == false)
	{
		std::cout << "Usage: CovidSim [--seed number] [--days number] [--people number, at least " << MIN_PEOPLE << "]" << std::endl;
		return 1;
	}
	std::cout << "Seed: " << options.seed << std::endl;

	Simulation simulation(options);
	output data_out(output::DATA::ON, output::DATA::ON, output::DATA::ON, output::DATA::ON, simulation.infection);

	Log::info("MODEL STARTS");

	unsigned int max_count = options.days * CONSTANTS::DAY_LENGTH;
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
	Log::info("DONE");

	std::cout << "Infected: " << simulation.infection->num_infected() << std::endl;
	std::cout << "Recovered: " << simulation.infection->num_recovered() << std::endl;
}
