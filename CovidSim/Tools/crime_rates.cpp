// Finds the base rates of crime that make a town's police record as much as it is told to.
//
// crime_rates town.cvsn [runs] [days] [target.burglary=N ...] [setting=value ...]
//
// Pretending never does harm, so the rates leave out what harm changes: who is off work or in, what is shut, who is wary.
// Targets are recorded offences per 1,000 people a year. The runs only pretend: every grown-up tries every offence every
// day, nothing happens, and each try counts by the chance they had of meaning to, so a few days go as far as thousands of
// real ones. With no target it says what to expect of the town as it stands. With targets it first puts the town in the
// reference state, with nothing restricted and nobody ill, and then says what the rates would need to be. Nothing is saved.

#include <cstdio>
#include <iostream>
#include <map>
#include <string>

#include "Simulation.h"
#include "crime_rates.h"
#include "Police.h"

int main(int argc, char** argv)
{
	if (argc < 2) { std::cout << "Usage: crime_rates town.cvsn [runs] [days] [target.burglary=N ...] [setting=value ...]\n"; return 1; }
	const size_t DRAWN = crime_settings::DRAWN;
	scenario town;
	std::string problem = load_scenario(town, argv[1]);
	int numbers[2] = { 4, 14 }, given = 0;
	std::map<size_t, double> targets;
	for (int i = 2; i < argc && problem.empty(); i++)
	{
		std::string text = argv[i];
		size_t equals = text.find('=');
		if (equals == std::string::npos)
		{
			if (given < 2 && !text.empty() && text.find_first_not_of("0123456789") == std::string::npos && text.size() < 6) numbers[given++] = std::stoi(text);
			else problem = "I do not know what to do with " + text + ".";
		}
		else if (text.rfind("target.", 0) == 0)
		{
			std::string name = text.substr(7, equals - 7), value = text.substr(equals + 1);
			size_t which = DRAWN;
			for (size_t o = 0; o < DRAWN; o++) if (name == name_of((offence)o)) which = o;
			if (which == (size_t)offence::RULE_BREAKING) problem = "There is no figure to aim at for rule-breaking: vary its rate instead.";
			else if (which == DRAWN) problem = "There is no offence called " + name + ".";
			else
			{
				try
				{
					size_t used = 0;
					targets[which] = std::stod(value, &used);
					if (used != value.size()) problem = "A target needs to be a number.";
				}
				catch (const std::exception&) { problem = "A target needs to be a number."; }
			}
		}
		else problem = change_scenario(town, text.substr(0, equals), text.substr(equals + 1));
	}
	if (problem.empty() && (numbers[0] < 1 || numbers[1] < 1)) problem = "It needs at least one run of at least one day.";

	town.crime.offences = true;
	if (!targets.empty())
	{
		town.government.model = government_model::RULES;
		for (uint32_t& level : town.government.measure_at) level = 0;
		town.disease.infection_chance = 0;
	}
	if (problem.empty()) problem = check_scenario(town);
	if (!problem.empty()) { std::cout << problem << "\n"; return 1; }

	crime_expected total;
	double approval = 0;
	bool approval_on = false, told = false;
	for (int run = 0; run < numbers[0]; run++)
	{
		simulation_options options;
		options.seed = 1 + (unsigned int)run;
		options.town = town;
		Simulation simulation(options);
		simulation.crime->pretend(true);
		for (int minute = 0; minute < numbers[1] * 1440; minute++) simulation.step();
		const crime_expected& found = simulation.crime->expected();
		for (size_t o = 0; o < DRAWN; o++)
		{
			total.committed[o] += found.committed[o];
			total.discovered[o] += found.discovered[o];
			total.reported[o] += found.reported[o];
			total.recorded[o] += found.recorded[o];
		}
		approval_on = simulation.approval != nullptr;
		if (approval_on) approval += simulation.approval->summary().approval / numbers[0];
		told = simulation.crime->anyone_to_tell(simulation.governance.get());
	}
	double per_1000_a_year = 1000.0 * 365 / ((double)town.people * numbers[0] * numbers[1]);

	if (!targets.empty())
	{
		std::cout << "Reference run: government=rules, every measure off, nobody catching anything.\n";
		if (approval_on) std::printf("Average approval: %.3f\n", approval);
		else std::cout << "Average approval: off\n";
		std::cout << "Reporting rates:";
		for (size_t o = 0; o < DRAWN; o++) std::printf(" %s %g", name_of((offence)o), town.crime.reports[o]);
		std::printf(", arson %g\n", town.crime.reports_arson);
		if (town.crime.police) std::printf("Police: level %g, deterrence %g. Solve with deterrence 0 unless that is meant to be in the rates.\n",
			plan_for(town.crime, true).level, town.crime.deterrence);
		else std::cout << "Police: off\n";
	}
	std::printf("%d runs of %d days, %u people. Offences per 1,000 people a year%s:\n", numbers[0], numbers[1], town.people,
		told ? "" : " (with no government nothing is recorded)");
	std::printf("%-14s %12s %12s %12s %12s\n", "offence", "committed", "discovered", "reported", "recorded");
	for (size_t o = 0; o < DRAWN; o++)
	{
		std::printf("%-14s %12.4f %12.4f", name_of((offence)o), total.committed[o] * per_1000_a_year, total.discovered[o] * per_1000_a_year);
		if (told) std::printf(" %12.4f %12.4f\n", total.reported[o] * per_1000_a_year, total.recorded[o] * per_1000_a_year);
		else std::printf(" %12s %12s\n", "not recorded", "not recorded");
	}
	if (targets.empty()) return 0;

	double rates[DRAWN];
	bool refused = false;
	std::cout << "\nRates that would meet the targets:\n";
	for (size_t o = 0; o < DRAWN; o++)
	{
		rates[o] = town.crime.rates[o];
		if (targets.count(o) == 0) { std::printf("%-14s not run\n", name_of((offence)o)); continue; }
		std::string cannot = solve_rate(town.crime.rates[o], targets[o], total.recorded[o] * per_1000_a_year, rates[o]);
		refused = refused || !cannot.empty();
		if (cannot.empty()) std::printf("%-14s %g\n", name_of((offence)o), rates[o]);
		else std::printf("%-14s %s\n", name_of((offence)o), cannot.c_str());
	}
	if (refused) return 1;
	std::string list;
	for (double rate : rates)
	{
		char text[40];
		std::snprintf(text, sizeof text, "%.10f", rate);
		list += (list.empty() ? "" : ",") + std::string(text);
	}
	std::cout << "set crime.rates " << list << "\n";
}
