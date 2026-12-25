#pragma once

#include <memory>
#include <random>
#include <vector>

#include "Agent.h"
#include "Enviroment.h"
#include "Infection.h"
#include "Movement.h"
#include "friendship.h"

const unsigned int MIN_PEOPLE = 10; //everyone needs up to five different friends

struct simulation_options
{
	unsigned int seed = std::random_device{}();
	unsigned int days = 21;
	unsigned int people = 200;
};

//Length of each side of the grid. The town grows with the population, so that it is always as crowded as the
//default town of 200 people on a 40x40 grid, which the infection chance is calibrated for.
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
