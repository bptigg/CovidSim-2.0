// Makes, shows and changes .cvsn scenario files, which are binary and cannot be edited as text.
#include <cmath>
#include <iostream>
#include <string>

#include "Scenario.h"
#include "Simulation.h"

namespace
{
	int fail(const std::string& problem)
	{
		std::cerr << problem << std::endl;
		return 1;
	}

	std::string usage()
	{
		return "cvsn new  town.cvsn [setting=value ...]   make a scenario\n"
			"cvsn show town.cvsn                        print its settings\n"
			"cvsn set  town.cvsn setting=value ...      change its settings\n\n"
			"For a ready-made disease, use disease=covid or disease=flu. The settings and their usual values are:\n\n"
			+ describe_scenario(scenario());
	}
}

int main(int argc, char* argv[])
{
	std::string command = argc > 1 ? argv[1] : "";
	if (argc < 3 || (command != "new" && command != "show" && command != "set") || (command == "show" && argc > 3) || (command == "set" && argc == 3))
	{
		return fail(usage());
	}
	std::string filepath = argv[2];

	scenario town;
	if (command != "new")
	{
		std::string problem = load_scenario(town, filepath);
		if (!problem.empty()) return fail(problem);
	}
	if (command == "show")
	{
		std::cout << describe_scenario(town) << "\n" << town.buildings.size() << " buildings, " << town.stations.size() << " stations, "
			<< town.lines.size() << " transport lines" << std::endl;
		return 0;
	}

	bool grid_given = false;
	for (int i = 3; i < argc; i++)
	{
		std::string change = argv[i];
		size_t equals = change.find('=');
		if (equals == std::string::npos) return fail("Write each change as setting=value, not " + change + ".");
		std::string problem = change_scenario(town, change.substr(0, equals), change.substr(equals + 1));
		if (!problem.empty()) return fail(problem);
		if (change.substr(0, equals) == "grid_size") grid_given = true;
	}
	// a new town is as crowded as the default one unless a size was asked for
	if (command == "new" && !grid_given) town.grid_size = town_size(town.people);

	std::string problem = save_scenario(town, filepath);
	if (!problem.empty()) return fail(problem);
	std::cout << "Saved " << filepath << std::endl;
	return 0;
}
