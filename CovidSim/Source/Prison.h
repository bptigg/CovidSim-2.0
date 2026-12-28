#pragma once

// The prison, off the map: permanent outsiders fill most of it, townspeople guard it, and both ways in and out are through
// a police station. See "Prison" in CovidSim/MODEL.md.
//
// Outsiders are not townspeople. They are numbered past the end of the town, are in no list of agents and on no square of
// the map, and are always inside the prison or a hospital unless dead. Nothing here draws from the town's dice.

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "Agent.h"
#include "Constants.h"
#include "Places.h"
#include "Scenario.h"

// How big a town's prison is: what the scenario says, and where it says nothing, 20 places, 16 outsiders and 5 guards for
// each full 600 people, and at least one lot.
struct prison_size
{
	uint32_t places = 0, outsiders = 0, staff = 0, start_infected = 0;
};
prison_size size_of_prison(const crime_settings& settings, uint32_t people, std::vector<std::string>* warnings = nullptr);

class Prison
{
public:
	// The place is the one that Places::add_prison made. The outsiders are made and put in it.
	Prison(const scenario& town, size_t place, Places& places, uint32_t seed);

	size_t place() const { return m_place; }
	const std::vector<std::shared_ptr<Agent>>& outsiders() const { return m_outsiders; }
	uint32_t start_infected() const { return m_size.start_infected; }
	const prison_size& size() const { return m_size; }
	const std::vector<std::string>& warnings() const { return m_warnings; }

	// Call once a minute, before anyone moves: the dead are taken away.
	void start_the_minute(Places& places);
	// Call once a minute: whoever needs a bed goes to the nearest hospital with one free, and back once they do not.
	void see_to_beds(Places& places, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day);

	uint32_t turned_away() const { return m_turned_away; } // times an outsider needed a bed and there was none

private:
	size_t m_place;
	prison_size m_size;
	std::vector<std::string> m_warnings;
	std::vector<std::shared_ptr<Agent>> m_outsiders;
	std::vector<bool> m_refused; // already counted, for this spell of needing a bed
	uint32_t m_turned_away = 0;
};
