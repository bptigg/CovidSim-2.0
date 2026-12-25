#pragma once

// Works out who lives where, who goes to which school, and who works where, from a scenario. The simulation then puts
// people in those places; nothing here depends on the simulation, so it can be checked on its own.

#include <cstdint>
#include <string>
#include <vector>

#include "Scenario.h"

const int NOWHERE = -1;

struct person_plan
{
	uint32_t age = 0;
	int house = NOWHERE;       // which of the scenario's houses, or NOWHERE if there was no room
	int daily_place = NOWHERE; // the building they go to on a working day: school, university or workplace
	bool staff = false;        // they work at daily_place rather than attend it
};

struct population_plan
{
	std::vector<person_plan> people;

	// Positions in the scenario's building list, so that the simulation can find each place again
	std::vector<size_t> houses;
	std::vector<size_t> workplaces; // every building with staff, schools and hospitals included
};

// Everyone in the town, in the order the simulation holds them. Uses the shared random generator.
population_plan plan_population(const scenario& town);

// Which school a child of this age belongs in, or building_type::COUNT for none
building_type school_for_age(uint32_t age);
