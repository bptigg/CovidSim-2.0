#pragma once

// The buildings of a scenario as the simulation sees them, and who is inside each one. Being indoors matters because
// people breathe the same air there, which is where most infection happens.

#include <cstdint>
#include <vector>

#include "Agent.h"
#include "Constants.h"
#include "Population.h"
#include "Scenario.h"

class Places
{
public:
	struct building
	{
		building_type type = building_type::HOUSE;
		uint32_t x = 0, y = 0;
		uint32_t capacity = 0;
		uint32_t opens = 0, closes = 0;
		std::vector<Agent*> inside;

		bool always_open() const { return opens == closes; }
	};

	Places() = default;
	explicit Places(const scenario& town);

	size_t count() const { return m_buildings.size(); }
	const building& at(size_t which) const { return m_buildings[which]; }
	const std::vector<building>& all() const { return m_buildings; }

	// Open means people may go in: inside its hours, and on a weekday for schools and workplaces.
	bool open(size_t which, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day) const;

	// False if the building is full. Someone already inside another building leaves it first.
	bool enter(size_t which, Agent& agent);
	void leave(Agent& agent);

private:
	std::vector<building> m_buildings;
};

// Where someone should be at this moment, as a position in the Places list: their daily place, their home, or NOWHERE
// when they have neither. Houses are listed by the population plan, so the home here is already a building.
int where_to_be(const person_plan& person, const Places& places, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day);

const int WAKE_UP = 7 * 60;
const int BEDTIME = 22 * 60;
const int USUAL_OPENING = 9 * 60;  // when a building has no hours of its own
const int USUAL_CLOSING = 17 * 60;
