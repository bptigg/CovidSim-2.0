// Prints a number for everything about everyone at the end of each hour of a run, to check that a change to the program
// left the run exactly as it was. Build it before and after with the same compiler and options, and compare what they
// say: the first line that differs gives the hour. See fingerprint.h.
//
// fingerprint town.cvsn seed days [ill=N] [approval_log=file.csv] [crime_log=file.csv] [setting=value ...]
//
// Each line: the hour, the number, the measures in force, and the doses given so far. ill is how many people start ill; 0 for nobody.
// approval_log writes down what people think, as approval.csv does, for a town with approval on.
// crime_log writes down every offence and attempt at the end, as "crime true.csv" does, for a town with crime on.

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <string>

#include "Output.h"
#include "fingerprint.h"

int main(int argc, char** argv)
{
	if (argc < 4) { std::cerr << "Usage: fingerprint town.cvsn seed days [ill=N] [approval_log=file.csv] [crime_log=file.csv] [setting=value ...]\n"; return 1; }
	simulation_options options;
	std::string problem = load_scenario(options.town, argv[1]);
	std::string log, offences;
	size_t ill = 1;
	int days = 0;
	try
	{
		options.seed = (unsigned int)std::stoul(argv[2]);
		days = std::stoi(argv[3]);
		for (int i = 4; i < argc && problem.empty(); i++)
		{
			std::string text = argv[i];
			size_t equals = text.find('=');
			if (equals == std::string::npos) problem = "I do not know what to do with " + text + ".";
			else if (text.substr(0, equals) == "ill") ill = std::stoul(text.substr(equals + 1));
			else if (text.substr(0, equals) == "approval_log") log = text.substr(equals + 1);
			else if (text.substr(0, equals) == "crime_log") offences = text.substr(equals + 1);
			else problem = change_scenario(options.town, text.substr(0, equals), text.substr(equals + 1));
		}
	}
	catch (const std::exception&) { problem = "The seed, the days and ill each need to be a whole number."; }
	if (problem.empty()) problem = check_scenario(options.town);
	if (!problem.empty()) { std::cerr << problem << "\n"; return 1; }

	Simulation simulation(options);
	if (ill == 0)
	{
		//the first person starts ill however the scenario reads, so they are cured before anyone moves
		simulation.infection->start_them_off({});
		simulation.agents[0]->set_infection_state(Agent::infection_state::SUCEPTIBLE);
	}
	if (ill > 1) simulation.infection->start_them_off({ simulation.agents.begin(), simulation.agents.begin() + (std::ptrdiff_t)std::min(ill, simulation.agents.size()) });

	std::ofstream opinions;
	if (!log.empty() && simulation.approval != nullptr)
	{
		opinions.open(log);
		write_approval_headings(opinions);
	}

	fingerprint so_far;
	for (int hour = 0; hour < days * 24; hour++)
	{
		for (int minute = 0; minute < 60; minute++) simulation.step();
		so_far.add_everyone(simulation);
		if (opinions.is_open() && hour % 24 == 0) write_approval(opinions, *simulation.approval);
		std::printf("%d %016llx %s %u\n", hour, (unsigned long long)so_far.value(), orders_in_force(simulation).c_str(),
			simulation.governance == nullptr ? 0u : simulation.governance->doses_given());
	}
	so_far.add_next_draw();
	std::printf("end %016llx\n", (unsigned long long)so_far.value());
	if (!offences.empty() && simulation.crime != nullptr)
	{
		std::ofstream file(offences);
		write_true_crime(file, *simulation.crime, simulation.crime->anyone_to_tell(simulation.governance.get()));
	}
}
