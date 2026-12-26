// Says who gets to work, school, clubs and meet-ups on time in a scenario, and why the rest do not.
//
// punctuality town.cvsn [runs] [days] [setting=value ...]
//
// The settings are changed before the runs, so that one town can be tried several ways: cars.owned=0.78, say.

#include <iomanip>
#include <iostream>
#include <string>

#include "Simulation.h"

int main(int argc, char** argv)
{
	if (argc < 2) { std::cout << "Usage: punctuality town.cvsn [runs] [days] [setting=value ...]\n"; return 1; }
	scenario town;
	std::string problem = load_scenario(town, argv[1]);
	int numbers[2] = { 4, 14 }, given = 0;
	for (int i = 2; i < argc && problem.empty(); i++)
	{
		std::string text = argv[i];
		size_t equals = text.find('=');
		if (equals != std::string::npos) problem = change_scenario(town, text.substr(0, equals), text.substr(equals + 1));
		else if (given < 2 && text.find_first_not_of("0123456789") == std::string::npos && text.size() < 6) numbers[given++] = std::stoi(text);
		else problem = "I do not know what to do with " + text + ".";
	}
	if (problem.empty()) problem = check_scenario(town);
	if (!problem.empty()) { std::cout << problem << "\n"; return 1; }

	const char* const NAMES[] = { "", "work", "school", "clubs", "meet-ups" };
	Punctuality::tally kinds[(size_t)appointment::what::COUNT];
	for (int run = 0; run < numbers[0]; run++)
	{
		simulation_options options;
		options.seed = 1 + (unsigned int)run;
		options.town = town;
		Simulation simulation(options);
		for (int minute = 0; minute < numbers[1] * 1440; minute++) simulation.step();
		for (size_t kind = 1; kind < (size_t)appointment::what::COUNT; kind++)
		{
			kinds[kind] += simulation.punctuality.of((appointment::what)kind);
		}
	}

	auto share = [](double part, double whole) { return whole == 0 ? 0 : 100 * part / whole; };
	auto print = [&](const std::string& name, const Punctuality::tally& all)
	{
		std::cout << "| " << name << " | " << all.journeys << " | " << share(all.journeys - all.late, all.journeys) << "% | "
			<< share(all.stayed_on, all.journeys) << "% | " << share(all.left_late, all.journeys) << "% | "
			<< share(all.misjudged, all.journeys) << "% | " << share(all.never_there, all.journeys) << "% | "
			<< (all.got_there() == 0 ? 0 : all.minutes_late / all.got_there()) << " | "
			<< (all.got_there() == 0 ? 0 : all.minutes_early / all.got_there()) << " | "
			<< all.left_in_time << " | " << share(all.left_in_time - all.left_in_time_and_late, all.left_in_time) << "% |\n";
	};
	std::cout << std::fixed << std::setprecision(1)
		<< "| To | Journeys | On time | Late: stayed on | left late | misjudged it | Never got there | Minutes late, on average | early | Left in time | of those, on time |\n"
		<< "| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |\n";
	Punctuality::tally all;
	for (size_t kind = 1; kind < (size_t)appointment::what::COUNT; kind++)
	{
		print(NAMES[kind], kinds[kind]);
		all += kinds[kind];
	}
	print("everything", all);
	return 0;
}
