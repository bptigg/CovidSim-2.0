#pragma once

#include <memory>
#include <random>
#include <vector>

#include "Agent.h"
#include "Enviroment.h"
#include "Infection.h"
#include "Movement.h"
#include "Scenario.h"
#include "friendship.h"

struct simulation_options
{
	unsigned int seed = std::random_device{}();
	scenario town;
};

//Length of each side of the grid. The town grows with the population, so that it is always as crowded as the
//default town of 200 people on a 40x40 grid, which the infection chance is set for: one
//COVID-19 case there infects about 3 others (R0 of 3, an assumed early value) if nobody is immune.
unsigned int town_size(unsigned int people);

//The town and everyone in it. One step is one minute.
class Simulation
{
public:
	std::vector<std::shared_ptr<Agent>> agents;
	std::shared_ptr<Enviroment> world;
	std::shared_ptr<Infection> infection;
private:
	std::unique_ptr<friendship> m_friendships;
	std::unique_ptr<Movement> m_movement;
public:
	Simulation(const simulation_options& options);

	void step();
};
