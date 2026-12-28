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
#include "Behaviour.h"
#include "Constants.h"
#include "Places.h"
#include "Police.h"
#include "Population.h"
#include "Scenario.h"

// How big a town's prison is: what the scenario says, and where it says nothing, 20 places, 16 outsiders and 5 guards for
// each full 600 people, and at least one lot.
struct prison_size
{
	uint32_t places = 0, outsiders = 0, staff = 0, start_infected = 0;
};
prison_size size_of_prison(const crime_settings& settings, uint32_t people, std::vector<std::string>* warnings = nullptr);

// Takes guards from the people who work in offices, aged 18 to 64, by keyed luck, and has them work at the police station
// nearest home, where they go in and out. Call straight after the town is planned. With no station there are none.
void hire_guards(population_plan& population, const Places& places, uint32_t many, uint32_t seed);

// The week is cut into 8-hour slots, counted from the first minute, and the guards take them strictly in turn, a fifth of
// them at a time. With fewer than five, the seats left over are empty.
bool guard_on_duty(uint32_t which, uint32_t guards, uint64_t slot);

class Prison
{
public:
	// The place is the one that Places::add_prison made, and the guards those that hire_guards took on. The outsiders are
	// made and put in it, and each guard is given the hours of their first shift.
	Prison(const scenario& town, size_t place, Places& places, const population_plan& population, Behaviour& behaviour,
		Police& police, uint32_t seed);

	size_t place() const { return m_place; }
	const std::vector<std::shared_ptr<Agent>>& outsiders() const { return m_outsiders; }
	uint32_t start_infected() const { return m_size.start_infected; }
	const prison_size& size() const { return m_size; }
	const std::vector<std::string>& warnings() const { return m_warnings; }

	bool guard(size_t person) const { return m_guard_of[person] != NOWHERE; }
	size_t gate(size_t guard) const { return m_guards[(size_t)m_guard_of[guard]].gate; } // the police station they go in by

	// Call once a minute, before anyone moves: the dead are taken away, and any guard whose shift has ended is given the
	// hours of their next.
	void start_the_minute(uint32_t minute_count, Places& places, Behaviour& behaviour, Police& police);
	// Call once a minute, after everyone has moved.
	void count_the_minute(const std::vector<std::shared_ptr<Agent>>& agents);
	uint32_t guard_minutes() const { return m_guard_minutes; }         // spent inside on duty, all guards together
	uint32_t minutes_unguarded() const { return m_minutes_unguarded; } // with nobody on duty inside
	// Call once a minute: whoever needs a bed goes to the nearest hospital with one free, and back once they do not.
	void see_to_beds(Places& places, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day);

	// Call once a minute, with whoever has just caught it: those who did so inside are counted.
	void note_infections(const std::vector<Agent*>& caught);
	uint32_t caught_by_outsiders() const { return m_caught_outsiders; }
	uint32_t caught_by_guards() const { return m_caught_guards; }
	uint32_t caught_by_prisoners() const { return m_caught_prisoners; }

	uint32_t turned_away() const { return m_turned_away; } // times an outsider needed a bed and there was none

private:
	struct officer_inside
	{
		uint32_t person;
		size_t gate;
		uint64_t slot; // the one they are in or are due for next
	};
	std::vector<officer_inside> m_guards; // in the order they take turns
	std::vector<int> m_guard_of;          // for each person, their place in that, or NOWHERE
	uint32_t m_guard_minutes = 0, m_minutes_unguarded = 0;

	void give_shift(uint32_t which, uint64_t after, Behaviour& behaviour, Police& police); // the first from that slot on

	size_t m_place;
	prison_size m_size;
	std::vector<std::string> m_warnings;
	std::vector<std::shared_ptr<Agent>> m_outsiders;
	std::vector<bool> m_refused; // already counted, for this spell of needing a bed
	uint32_t m_turned_away = 0;
	uint32_t m_caught_outsiders = 0, m_caught_guards = 0, m_caught_prisoners = 0;
};
