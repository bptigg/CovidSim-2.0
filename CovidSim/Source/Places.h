#pragma once

// The places of a scenario as the simulation sees them, and who is inside each one. Being indoors matters because
// people breathe the same air there, which is where most infection happens.
//
// A place number counts the scenario's buildings first, then its stations, so that a station can be somewhere people
// work like anywhere else.

#include <cstdint>
#include <vector>

#include "Agent.h"
#include "Air.h"
#include "Constants.h"
#include "Air.h"
#include "Scenario.h"

const int NOWHERE = -1;

// How the people who work in a place divide up the week.
enum class work_pattern
{
	OFFICE_HOURS, // everyone together, Monday to Friday: offices and schools
	SHIFTS        // round the clock or round the week: shops, pubs, hospitals, stations
};

work_pattern pattern_for(building_type type);

const int WORKING_DAY = 8 * 60;    // the longest shift anyone works
const int USUAL_OPENING = 9 * 60;  // when a workplace has no hours of its own
const int USUAL_CLOSING = 17 * 60;
const int DAYS_OFF = 2;            // a week

// How many people a vehicle of each kind is made for, and so how big it is.
uint32_t usual_room(transport_type type);

class Places
{
public:
	struct building
	{
		building_type type = building_type::HOUSE;
		bool station = false;
		bool vehicle = false; //a bus or train, which moves and only takes people on at a stop
		bool car = false;     //and if it is a vehicle, whether it is somebody's car
		uint32_t x = 0, y = 0;
		uint32_t capacity = 0;
		uint32_t built_for = 0;         // how many the room was made for, which is what its size goes by, however many are let in
		uint32_t opens = 0, closes = 0; // minutes after midnight; the same time twice means always open
		uint32_t staff_needed = 0;
		uint32_t shifts = 1;            // how many shifts it takes to cover the hours
		bool garden = false;            // houses only: somewhere of their own to sit outside
		uint32_t beds = 0;              // hospitals only: for patients alone; 0 if they share the capacity with the staff
		bool ordered_shut = false;      // the government has shut it to the public
		bool damaged = false;           // burnt, and shut to everyone until it is mended, whatever any government says
		air_space air{};                // how people share air here
		double shared_air = 0;          // how much of one person's breath each person breathes a minute, worked out once
		std::vector<Agent*> inside;
		uint32_t staff_inside = 0;

		//Stations and vehicles have a building type too, which means nothing, so asking for the type alone is a trap.
		bool is_a_home() const { return type == building_type::HOUSE && !station && !vehicle; }
		bool is_a_police_station() const { return type == building_type::POLICE && !station && !vehicle; }
		bool is_a_prison() const { return type == building_type::PRISON && !station && !vehicle; }
		bool always_open() const { return opens == closes; }

		//Whether one more could come in. Where there are beds, only patients take them up, and staff always get in.
		bool has_room(bool as_staff) const;
		bool shut() const { return ordered_shut || damaged; }
		work_pattern pattern() const { return station ? work_pattern::SHIFTS : pattern_for(type); }
	};

	Places() = default;
	explicit Places(const scenario& town);

	size_t count() const { return m_buildings.size(); }
	const building& at(size_t which) const { return m_buildings[which]; }
	const std::vector<building>& all() const { return m_buildings; }

	// Inside its hours, and on a weekday for offices and schools. This says the building is in use, not that anyone is there.
	bool within_hours(size_t which, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day) const;

	// Open to the public: inside its hours, and with somebody working if the place needs staff at all.
	bool serving(size_t which, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day) const;

	// Shuts a place to the public by order, whatever its hours, or lets it open again.
	void order_shut(size_t which, bool shut) { m_buildings[which].ordered_shut = shut && !m_buildings[which].is_a_prison(); }

	// Shuts a place that has been damaged, or says it is mended. Nobody is moved out by this.
	void damage(size_t which, bool damaged) { m_buildings[which].damaged = damaged && !m_buildings[which].is_a_prison(); }

	// Keeps a list of everyone who goes in or out of anywhere, for whoever needs to know. They must empty it.
	void note_who_moves() { m_noting = true; }
	std::vector<Agent*>& moved() { return m_moved; }

	// When the shift numbered from 0 starts and ends. Office hours are one shift covering the whole day.
	void shift_times(size_t which, uint32_t shift, uint32_t& starts, uint32_t& ends) const;

	// Adds the prison, which is off the map at a square given for those going in and out, and returns its place number. It
	// has room for this many prisoners and staff together, is made for the prisoners, and nothing shuts it. Its air is a
	// hospital ward's, in cells of this many, times these.
	size_t add_prison(uint32_t places, uint32_t staff, uint32_t cell, double airing, double close, uint32_t x, uint32_t y);

	// Adds a vehicle, which belongs to no square until it is moved, and returns its place number.
	size_t add_vehicle(transport_type type, uint32_t capacity);
	size_t add_car(uint32_t seats);

	// Moves a vehicle to a square.
	void move(size_t which, uint32_t x, uint32_t y);

	// False if the place is full. Someone already inside another place leaves it first.
	bool enter(size_t which, Agent& agent, bool as_staff);
	void leave(Agent& agent);

private:
	bool m_noting = false;
	std::vector<Agent*> m_moved;
	std::vector<building> m_buildings;
};

// Whether a time of day falls in a stretch that may run past midnight.
bool between_times(int minute_of_day, uint32_t starts, uint32_t ends);
