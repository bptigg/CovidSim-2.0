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
#include "TransitNetwork.h"

class Transport
{
public:
	Transport() = default;
	Transport(const scenario& town, Places& places, const Routes& routes); // which must outlast it

	// The place numbers of every vehicle, in no particular order.
	const std::vector<size_t>& vehicles() const { return m_vehicle_places; }
	size_t minutes_aboard() const { return m_minutes_aboard; } // that people have spent on them, all added up

	// Call it when a road closes, reopens or changes speed, with the routes as they were, before the vehicles run. Buses go
	// round by other roads where that is quicker, or the only way. Stops they cannot reach are missed out, and a line with fewer than two left stops running. A bus on the move
	// finishes the stretch of road it is on first. Whoever is aboard and can no longer get where they meant to leaves at the
	// next stop, and whoever is waiting, or on the way to a stop, thinks again.
	void roads_changed(const Routes& before, Places& places, Enviroment& world);

	// What closed roads have done since the run began, and for the first of these slow ones too.
	struct disruption
	{
		size_t lines_diverted = 0;   // times that some stops of a line became further apart, or nearer, by road, or a line began to go round a slow road
		size_t stops_missed = 0;     // times that a line began to miss out one of its stops
		size_t lines_suspended = 0;  // times that a line stopped running
		size_t put_down_early = 0;   // people who had to leave a vehicle before they meant to
	};
	const disruption& disrupted() const { return m_disrupted; }
	bool running(size_t line) const { return m_lines[line].running; } // counting only those with at least two stops
	size_t stops_served(size_t line) const { return m_lines[line].running ? m_lines[line].stops.size() : 0; }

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
		size_t drawn = 0;        // which of the line's stops it is, as the scenario has them
		uint32_t minutes_back = 0; // from the next stop to this one, or 0 if it is the same as minutes_to_next
	};

	struct line
	{
		transport_type type = transport_type::BUS;
		int number = 0;             // among the scenario's lines
		bool loop = false;
		std::vector<stop_on_line> stops;    // that it calls at now
		std::vector<stop_on_line> as_drawn; // and when every road is open
		bool running = true;                // rather than suspended
		bool diverted = false;              // some stops are further apart than drawn, or nearer
		bool any_vehicles = true;           // that are not kept from it by closed roads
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

		// While closed roads keep it from its line. Its leg means nothing until it is back.
		enum class straying { NOT, ON_THE_WAY, AT_A_LOST_STOP, STANDING } where = straying::NOT; // standing until a road reopens
		vehicle_way way;            // that it is following, for this many minutes, to a stop as drawn or to no stop
		uint32_t way_minutes = 0;
		int makes_for = NOWHERE;
		size_t called_at = 0;       // the stop it was at last, as drawn, which is kept up only while it strays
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
	size_t m_minutes_aboard = 0;
	std::vector<journey> m_journeys;
	RideRecord m_record;
	size_t m_first_station = 0;                     // its place number; stations are numbered from there

	// The stations that people use, and the ways between them
	std::vector<size_t> m_stations;                 // place numbers
	std::vector<int> m_station_number;              // place number to position in m_stations, or -1
	transit_network m_ways;                         // empty if nobody can go anywhere this way

	int stop_number(size_t station) const { return (int)(station - m_first_station); }
	bool waiting_at_stop(size_t person, const Agent& agent) const;
	void work_out_routes();
	void find_longest_waits();

	// While roads are closed
	disruption m_disrupted;
	bool m_service_changed = false;
	bool m_slower = false; // whether any road is slower than usual, or was until the last change
	void call_where_it_can(line& along, const Routes* laid, const Places& places); // which stops, and how long it takes between them; laid: with no road closed or slower, if any is slower
	int stop_called_at(const line& along, size_t drawn) const;      // the position of a stop as drawn among those it calls at, or NOWHERE
	bool can_drive(uint32_t x, uint32_t y, size_t station, const Places& places) const;
	int next_that_it_can_reach(vehicle& one, uint32_t x, uint32_t y, bool only_if_called_at, const Places& places) const; // and faces that way
	void follow(vehicle& one, vehicle_way way, int to) const;
	void go_by_way_of(vehicle& one, vehicle_way way, int otherwise_to, const Places& places) const;
	void adapt(vehicle& one, const line& as_it_was, const Routes& before, const Places& places) const;
	void leave_lost_stop(size_t which, Places& places, Enviroment& world);
	void stray(size_t which, Places& places, Enviroment& world);    // for a minute
	void put_everyone_down(size_t which, Places& places, Enviroment& world);
	void tell_riders(size_t which, Places& places);
	void work_out_service();
	size_t last_called_at(const vehicle& one) const;                // place number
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
