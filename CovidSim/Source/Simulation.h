#pragma once

#include <memory>
#include <random>
#include <vector>

#include "Agent.h"
#include "Enviroment.h"
#include "Infection.h"
#include "Movement.h"
#include "Population.h"
#include "Scenario.h"
#include "friendship.h"

struct simulation_options
{
	unsigned int seed = std::random_device{}();
	scenario town;
};

//The town and everyone in it. One step is one minute.
class Simulation
{
public:
	std::vector<std::shared_ptr<Agent>> agents;
	std::shared_ptr<Enviroment> world;
	std::shared_ptr<Infection> infection;
	population_plan population; //who lives where, and who goes where each day
private:
	std::unique_ptr<friendship> m_friendships;
	std::unique_ptr<Movement> m_movement;
public:
	Simulation(const simulation_options& options);

	void step();
};
