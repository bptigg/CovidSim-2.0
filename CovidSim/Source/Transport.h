#pragma once

// The transport lines of a scenario, the vehicles running along them, and the journeys people make by them. A vehicle
// is a place like any other, so the air on a crowded bus carries the disease as the air in a crowded room does.
//
// How fast each kind of transport goes and how often it runs are assumptions, gathered at the top of Transport.cpp.

#include <cstdint>
#include <utility>
#include <vector>

#include "Agent.h"
#include "Enviroment.h"
#include "Places.h"
#include "RideRecord.h"
#include "Scenario.h"
#include "Routes.h"

class Transport
{
public:
	Transport() = default;
	Transport(const scenario& town, Places& places, const Routes& routes); // which must outlast it

	// The place numbers of every vehicle, in no particular order.
	const std::vector<size_t>& vehicles() const { return m_vehicle_places; }

	// Runs the vehicles for a minute, setting people down and taking them up. Call it before people move.
	void run_vehicles(Places& places, Enviroment& world);

	// Where this person should head for on the way to where they want to be: the place itself if they are walking all
	// the way, the station to catch something from, or NOWHERE while they are aboard and being carried.
	int where_next(size_t person, int wanted, const Agent& agent, const Places& places);

	void forget_journey(size_t person);
	void goes_by_car(size_t person); // so whatever they meant to catch can leave without them

	// Who caught it on the way and where, and what became of people's trips. Watching only.
	const RideRecord& record() const { return m_record; }

	// Writes down everyone in this list who is at a stop or aboard something, or that somebody has died.
	void note_infections(const std::vector<Agent*>& caught_it, uint32_t minute_count, const Places& places);
	void note_death(const Agent& agent);

	// How long it could take to get from one spot to a place this way, counting the longest anyone waits for each
	// vehicle they catch: whoever means to be on time does not count on one coming at once. Negative if they would walk.
	double minutes_by(uint32_t x, uint32_t y, int where, const Places& places) const;

private:
	struct stop_on_line
	{
		size_t station;          // place number
		uint32_t minutes_to_next; // to the next stop along
	};

	struct line
	{
		transport_type type = transport_type::BUS;
		int number = 0;             // among the scenario's lines
		bool loop = false;
		std::vector<stop_on_line> stops;
		uint32_t headway = 10;      // minutes between vehicles
		uint32_t vehicle_capacity = 100;
		uint32_t longest_wait = 0;  // the longest gap between one vehicle and the next
		uint32_t usual_wait() const { return longest_wait / 2; }
	};

	struct vehicle
	{
		size_t which_line = 0;
		size_t place = 0;
		size_t leg = 0;             // the stop it last left
		uint32_t minutes_along = 0; // how far into that leg it is
		bool forwards = true;
		bool waiting_at_stop = false;
	};

	// What a person is doing about getting somewhere.
	struct journey
	{
		int final_place = NOWHERE;
		int catch_it_at = NOWHERE;  // the station to wait at, as a place number
		int on_line = NOWHERE;      // which line they are waiting for
		int get_off_at = NOWHERE;   // the station to leave the vehicle at
		bool aboard = false;
		bool plan_again = true;
	};

	// The stations to get on and off at, as positions in m_stations, or -1 for someone better off walking all the way.
	struct route
	{
		int from = -1;
		int to = -1;
		double walk_there = 0, walk_on = 0; // squares
	};

	const Routes* m_routes = nullptr;
	bool m_reckons = false; // whether people count the wait and the real walk, and look which way a bus is going
	std::vector<line> m_lines;
	std::vector<vehicle> m_vehicles;
	std::vector<size_t> m_vehicle_places;
	std::vector<journey> m_journeys;
	RideRecord m_record;
	size_t m_first_station = 0;                     // its place number; stations are numbered from there

	// The stations, and how long it takes to get between any two of them
	std::vector<size_t> m_stations;                 // place numbers
	std::vector<int> m_station_number;              // place number to position in m_stations, or -1
	std::vector<uint32_t> m_minutes_between;        // from each station to each other, laid out row by row
	std::vector<int> m_next_line;                   // which line to take for the next hop
	std::vector<int> m_next_station;                // and where that hop ends

	int stop_number(size_t station) const { return (int)(station - m_first_station); }
	bool waiting_at_stop(size_t person, const Agent& agent) const;
	uint32_t minutes_from(size_t from, size_t to) const;
	int line_for_hop(size_t from, size_t to) const;
	void work_out_routes();
	void find_longest_waits();
	static size_t next_stop(const line& along, const vehicle& one);       // the one it left, if it is about to turn round
	static uint32_t minutes_of_leg(const line& along, const vehicle& one);
	static uint32_t round_trip(const line& along);                        // there and back, with every stop
	std::pair<uint32_t, uint32_t> between_stops(const line& along, size_t from_station, size_t to_station, double how_far, const Places& places) const;
	std::pair<uint32_t, uint32_t> where_it_is(const vehicle& one, const Places& places) const;
	bool drive_on(vehicle& one) const; // for a minute; true if it spent it letting people off and on
	route best_route(uint32_t x, uint32_t y, int wanted, const Places& places) const;
	void plan(size_t person, int wanted, const Agent& agent, const Places& places);
	void set_down(size_t vehicle, size_t station, Places& places, Enviroment& world);
	bool goes_to(const vehicle& one, size_t station) const; // before it turns round
	void take_up(size_t vehicle, size_t station, Places& places);
};
