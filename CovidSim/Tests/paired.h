#pragma once

// Runs a town with and without something, from the same seeds, to see what that something does. Each pair starts with the
// same people in the same homes, which takes some of the luck out of the comparison. The rest stays: the two runs of a pair
// share one stream of random draws, and go their own ways from the first draw that differs.
//
// Print what the difference comes to, and do not assert it unless it holds whatever the draws are.

#include <cmath>
#include <functional>
#include <iostream>
#include <string>
#include <vector>

#include "Simulation.h"

struct paired_run
{
	std::vector<unsigned int> susceptible; // at the end of each hour
	size_t caught_on_transport = 0;
	RideRecord::trips trips; // over every line

	bool operator==(const paired_run& other) const
	{
		return susceptible == other.susceptible && caught_on_transport == other.caught_on_transport
			&& trips.started == other.trips.started && trips.finished == other.trips.finished && trips.lost == other.trips.lost;
	}
};

inline paired_run run_one(const scenario& town, unsigned int seed, int days)
{
	simulation_options options;
	options.seed = seed;
	options.town = town;
	Simulation simulation(options);
	paired_run result;
	for (int minute = 1; minute <= days * 1440; minute++)
	{
		simulation.step();
		if (minute % 60 == 0) result.susceptible.push_back(simulation.infection->num_sucept());
	}
	result.caught_on_transport = simulation.transport.record().infections().size();
	for (const RideRecord::trips& line : simulation.transport.record().by_line())
	{
		result.trips.started += line.started;
		result.trips.finished += line.finished;
		result.trips.lost += line.lost;
	}
	return result;
}

struct pair_of_runs { paired_run off, on; };

inline std::vector<pair_of_runs> run_pairs(const std::string& what, const scenario& off, const scenario& on, int seeds, int days)
{
	std::vector<pair_of_runs> pairs;
	for (int seed = 1; seed <= seeds; seed++) pairs.push_back({ run_one(off, (unsigned int)seed, days), run_one(on, (unsigned int)seed, days) });

	auto say = [&](const char* name, const std::function<double(const paired_run&)>& of)
	{
		double without = 0, with = 0, squares = 0, n = (double)pairs.size();
		for (auto& pair : pairs) { without += of(pair.off) / n; with += of(pair.on) / n; }
		for (auto& pair : pairs) squares += std::pow(of(pair.on) - of(pair.off) - (with - without), 2);
		std::cout << "    " << what << ", " << name << ": " << without << " off, " << with << " on, difference " << with - without
			<< " give or take " << (n > 1 ? std::sqrt(squares / (n - 1) / n) : 0) << "\n"; // one standard error
	};
	say("still susceptible", [](const paired_run& run) { return (double)run.susceptible.back(); });
	say("caught on transport", [](const paired_run& run) { return (double)run.caught_on_transport; });
	say("trips finished", [](const paired_run& run) { return (double)run.trips.finished; });
	return pairs;
}
