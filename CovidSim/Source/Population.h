#pragma once

// Works out who lives where, who goes to which school, and who works where and when, from a scenario. The simulation
// then puts people in those places; nothing here depends on the simulation, so it can be checked on its own.

#include <cstdint>
#include <vector>

#include "Places.h"
#include "Scenario.h"

struct person_plan
{
	uint32_t age = 0;
	int house = NOWHERE;        // the place they live, or NOWHERE if there was no room for them
	int daily_place = NOWHERE;  // where they go on a working day: school, university or work
	bool staff = false;         // they work at daily_place rather than attend it
	bool in_workforce = true;   // grown-ups only: they want work, whether or not they have any
	uint32_t shift_starts = 0;  // when they are due there, and when they leave
	uint32_t shift_ends = 0;
	uint8_t rest_days = 0;      // one bit per day, Monday first; nobody is due anywhere on those days

	bool rests_on(CONSTANTS::DAY_OF_THE_WEEK day) const { return (rest_days & (1 << (int)day)) != 0; }
};

struct population_plan
{
	std::vector<person_plan> people;

	// Place numbers, as Places counts them
	std::vector<size_t> houses;
	std::vector<size_t> workplaces; // everywhere with staff: shops and stations as well as offices and schools

	std::vector<uint32_t> guards; // who guards the prison, in person order: see hire_guards in Prison.h
};

// Everyone in the town, in the order the simulation holds them. Uses the shared random generator.
population_plan plan_population(const scenario& town, const Places& places);

// Where someone should be at this moment: their daily place, their home, or NOWHERE when they have neither.
int where_to_be(const person_plan& person, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day);

// Which school a child of this age belongs in, or building_type::COUNT for none
building_type school_for_age(uint32_t age);
