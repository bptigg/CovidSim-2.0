// Times the simulation at several town sizes, on empty grids: covidsim_benchmark [people ...]
// Or on a real town, from eight in the morning of its first day: covidsim_benchmark --town file.cvsn
#include <chrono>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <string>

#include "Simulation.h"

namespace
{
	const int FROM_MINUTE = 8 * 60, TIMED_MINUTES = 200;

	int time_town(const char* filepath)
	{
		simulation_options options;
		options.seed = 1;
		std::string problem = load_scenario(options.town, filepath);
		if (!problem.empty())
		{
			std::cerr << problem << std::endl;
			return 1;
		}
		using clock = std::chrono::steady_clock;
		auto start = clock::now();
		Simulation simulation(options);
		auto ready = clock::now();
		for (int minute = 0; minute < FROM_MINUTE; minute++) simulation.step();
		auto morning = clock::now();
		for (int minute = 0; minute < TIMED_MINUTES; minute++) simulation.step();
		auto seconds = [](clock::duration time) { return std::chrono::duration<double>(time).count(); };
		double per_minute = seconds(clock::now() - morning) / TIMED_MINUTES;
		std::cout << std::fixed << std::setprecision(1) << options.town.name << " of " << options.town.people << " people: startup "
			<< seconds(ready - start) << " s, " << std::setprecision(3) << per_minute * 1e3 << " ms per simulated minute over the "
			<< TIMED_MINUTES << " from 08:00, " << per_minute * 1e9 / options.town.people << " ns per person per minute" << std::endl;
		return 0;
	}
}

int main(int argc, char* argv[])
{
	if (argc == 3 && std::string(argv[1]) == "--town") return time_town(argv[2]);

	std::vector<unsigned int> sizes;
	for (int i = 1; i < argc; i++) sizes.push_back((unsigned int)std::atoi(argv[i]));
	if (sizes.empty()) sizes = { 200, 1000, 5000, 30000 };

	using clock = std::chrono::steady_clock;
	auto seconds = [](clock::duration time) { return std::chrono::duration<double>(time).count(); };

	std::cout << std::fixed << "people   startup s   ms per simulated minute   s per 21 days   ns per person per minute\n";
	for (unsigned int people : sizes)
	{
		simulation_options options;
		options.seed = 1;
		options.town.people = people;
		options.town.grid_size = town_size(people);
		auto start = clock::now();
		Simulation simulation(options);
		// 10% infectious throughout, so that infection is timed under load.
		std::vector<std::shared_ptr<Agent>> ill(simulation.agents.begin(), simulation.agents.begin() + people / 10);
		for (auto& agent : ill)
		{
			agent->set_infection_state(Agent::infection_state::INFECTED);
			agent->set_recovery_time(1000000);
		}
		simulation.infection->start_them_off(ill);
		auto ready = clock::now();

		int minutes = 0;
		while (seconds(clock::now() - ready) < 2) { simulation.step(); minutes++; }
		double per_minute = seconds(clock::now() - ready) / minutes;
		std::cout << std::setw(6) << people << std::setw(12) << std::setprecision(2) << seconds(ready - start)
			<< std::setw(26) << std::setprecision(3) << per_minute * 1e3
			<< std::setw(16) << std::setprecision(1) << per_minute * 21 * 1440
			<< std::setw(27) << per_minute * 1e9 / people << std::endl;
	}
}
