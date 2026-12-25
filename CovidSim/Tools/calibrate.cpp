// Fits the one global figure of the disease - how catching it is - to the one thing about this disease that has
// actually been measured: how often someone passes it to the people they live with.
//
// Everything else in the model is set as a ratio to that. The procedure is deliberately narrow: a town of nothing but
// houses, one case in each, nobody going anywhere, so that no other way of catching it can muddy the answer. The
// infectiousness of each case is drawn from the same long-tailed distribution the simulation uses, because the attack
// rate of a stochastic model is well below what the same average hazard would give without it.
//
// Run it with no arguments to fit, or with a number to score that figure.

#include <cmath>
#include <iostream>
#include <sstream>
#include <string>

#include "Editor.h"
#include "EditorCommands.h"
#include "Simulation.h"

namespace
{
	const uint32_t HOUSES = 2500; // one household is one replicate, so this is how many we average over

	// Builds a town of nothing but houses, puts one case in each, and leaves them to it. Gives back the share of
	// the other people in each house who caught it, averaged over every house.
	double attack_rate(double how_catching, unsigned int seed)
	{
		scenario_editor editor;
		editor.start(scenario());
		std::ostringstream out;
		uint32_t across = 1;
		while (across * across < HOUSES) across++;
		run_command(editor, "set grid_size " + std::to_string(across + 2), out);
		run_command(editor, "fill house 0 0 " + std::to_string(across - 1) + " " + std::to_string(across - 1), out);

		simulation_options options;
		options.seed = seed;
		options.town = editor.town();
		options.town.people = HOUSES * 4;
		options.town.behaviour = behaviour_model::TIMETABLE; // nobody goes anywhere, so the house is the only risk
		options.town.disease.infection_chance = how_catching;
		options.town.disease.immunity_time = 1000 * 1440;    // nobody catches it twice while we are counting
		Simulation simulation(options);

		// one case in each house, and only one
		std::vector<std::shared_ptr<Agent>> first_cases;
		std::vector<bool> has_a_case(simulation.places.count(), false);
		std::vector<int> house_of(simulation.agents.size(), -1);
		for (size_t i = 0; i < simulation.agents.size(); i++)
		{
			int house = simulation.population.people[i].house;
			if (house < 0) continue;
			house_of[i] = house;
			if (has_a_case[(size_t)house]) continue;
			has_a_case[(size_t)house] = true;
			first_cases.push_back(simulation.agents[i]);
		}
		simulation.infection->start_them_off(first_cases);

		int days = (int)(options.town.disease.latent_max + options.town.disease.infectious_mean) / 1440 + 10;
		for (int minute = 0; minute < days * 1440; minute++) simulation.step();

		// who caught it, not counting the person who brought it in
		std::vector<size_t> others(simulation.places.count(), 0), caught(simulation.places.count(), 0);
		std::vector<bool> brought_it(simulation.agents.size(), false);
		for (auto& agent : first_cases) brought_it[agent->number()] = true;
		for (size_t i = 0; i < simulation.agents.size(); i++)
		{
			if (house_of[i] < 0 || brought_it[i]) continue;
			others[(size_t)house_of[i]]++;
			if (simulation.agents[i]->get_infection_state() != Agent::infection_state::SUCEPTIBLE)
			{
				caught[(size_t)house_of[i]]++;
			}
		}
		double total = 0;
		size_t houses_counted = 0;
		for (size_t place = 0; place < others.size(); place++)
		{
			if (others[place] == 0) continue;
			total += (double)caught[place] / (double)others[place];
			houses_counted++;
		}
		return houses_counted == 0 ? 0 : total / (double)houses_counted;
	}
}

namespace
{
	// How many people one case passes it to, in a town where everyone else can still catch it. Counted over a
	// single round of the disease, from a scattering of first cases, so that nobody is running out of people to
	// infect yet.
	double passed_on_to(const scenario& town, double outside, unsigned int seed)
	{
		simulation_options options;
		options.seed = seed;
		options.town = town;
		options.town.disease.outside_the_home = outside;
		Simulation simulation(options);
		std::vector<std::shared_ptr<Agent>> first_cases;
		for (size_t i = 0; i < simulation.agents.size(); i += 12) first_cases.push_back(simulation.agents[i]);
		simulation.infection->start_them_off(first_cases);
		int one_round = (int)(town.disease.latent_max + town.disease.infectious_mean) / 1440 + 3;
		for (int minute = 0; minute < one_round * 1440; minute++) simulation.step();
		unsigned int caught = (unsigned int)(simulation.agents.size() - first_cases.size())
			- simulation.infection->num_sucept();
		return (double)caught / (double)first_cases.size();
	}
}

int main(int argc, char** argv)
{
	const double TARGET = 0.30; // what studies of COVID-19 report for a household with one case and no precautions

	//Fitting how much to scale up contact outside the home, so that a town gives the R0 that was observed.
	if (argc > 2 && std::string(argv[1]) == "outside")
	{
		const double WANTED = 3.0;
		scenario town;
		std::string problem = load_scenario(town, argv[2]);
		if (!problem.empty()) { std::cout << problem << "\n"; return 1; }
		if (argc > 3)
		{
			std::cout << "scaling " << argv[3] << " gives R0 " << passed_on_to(town, std::stod(argv[3]), 1) << "\n";
			return 0;
		}
		std::cout << "Fitting how much to scale up contact outside the home, so that " << argv[2]
			<< " gives an R0 of " << WANTED << ".\n";
		double low = 1, high = 400, fitted = 1;
		for (int step = 0; step < 12; step++)
		{
			double middle = std::sqrt(low * high);
			double r0 = (passed_on_to(town, middle, 1 + (unsigned int)step) + passed_on_to(town, middle, 101 + (unsigned int)step)) / 2;
			std::cout << "  " << middle << " gives R0 " << r0 << "\n";
			fitted = middle;
			if (r0 < WANTED) low = middle; else high = middle;
			if (std::abs(r0 - WANTED) < 0.15) break;
		}
		std::cout << "\noutside the home: " << fitted << "\n";
		return 0;
	}

	if (argc > 1)
	{
		double how_catching = std::stod(argv[1]);
		std::cout << "how catching " << how_catching << " gives a household attack rate of "
			<< attack_rate(how_catching, 1) * 100 << "%\n";
		return 0;
	}

	std::cout << "Fitting how catching the disease is to a household attack rate of " << TARGET * 100 << "%\n";
	std::cout << "over " << HOUSES << " households of about four people, nobody leaving the house.\n\n";
	double low = 1e-6, high = 1e-2;
	double fitted = 0;
	for (int step = 0; step < 18; step++)
	{
		double middle = std::sqrt(low * high); // the answer spans orders of magnitude, so halve the exponent
		double rate = attack_rate(middle, 1 + (unsigned int)step);
		std::cout << "  " << middle << " gives " << rate * 100 << "%\n";
		fitted = middle;
		if (rate < TARGET) low = middle; else high = middle;
		if (std::abs(rate - TARGET) < 0.004) break;
	}
	std::cout << "\nhow catching: " << fitted << "\n";
	std::cout << "Check it against a second seed before using it, as each run has a few hundredths of noise.\n";
	return 0;
}
