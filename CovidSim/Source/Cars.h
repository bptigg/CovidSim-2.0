#pragma once

// The cars people own, the journeys they make in them, and the lifts they give one another.
//
// A car is a place like a bus is, so whoever is in it breathes the air of the car and nobody else's: nothing passes
// between them and the people in the street. Someone driving alone is out of the epidemic altogether until they arrive.
// It is lifts that spread the disease: to people of the same household, who share their air at home anyway, and to
// friends, who mostly do not. How willing people are to give them is set in the scenario; the few figures that are not
// are gathered at the top of Cars.cpp. All of them are assumptions.
//
// A car belongs to a household and only one person can have it at a time. It is theirs from when they take it out until it
// is home again, wherever it stands. They go everywhere in it, unless closed roads keep it from where they are going. Then
// they park as near as they can get, walk the rest, and walk back to it when they next want it. A car that is shut in
// stays where it is until a road opens.
//
// parking_for alone decides where a car stops, and the car is given a space there, and gives it up again, through a
// parking_ledger. There is no limit on spaces yet, so nothing is ever full.

#include <cstdint>
#include <functional>
#include <memory>
#include <unordered_map>
#include <vector>

#include "Agent.h"
#include "Behaviour.h"
#include "Enviroment.h"
#include "Places.h"
#include "Population.h"
#include "Routes.h"
#include "Scenario.h"

// Which squares the cars that are standing still stand on.
class parking_ledger
{
public:
	void claim(uint32_t x, uint32_t y) { m_parked[square(x, y)]++; }
	void release(uint32_t x, uint32_t y)
	{
		auto here = m_parked.find(square(x, y));
		if (--here->second == 0) m_parked.erase(here);
	}
	uint32_t parked_at(uint32_t x, uint32_t y) const
	{
		auto here = m_parked.find(square(x, y));
		return here == m_parked.end() ? 0 : here->second;
	}

private:
	std::unordered_map<uint64_t, uint32_t> m_parked;
	static uint64_t square(uint32_t x, uint32_t y) { return (uint64_t)x << 32 | y; }
};

class Cars
{
public:
	struct car
	{
		size_t house = 0;        // the place it belongs to
		size_t place = 0;        // the car itself, which is a place like any other
		int taken_by = NOWHERE;  // who has it out, or NOWHERE when it stands outside its own house
		bool moving = false;     // otherwise it is parked, and empty
		bool left = false;       // parked away from where its driver went, who has to walk back to it

	private:
		friend class Cars;

		struct stop
		{
			uint32_t x = 0, y = 0;
			int place = NOWHERE;            // where people get out here are going, if anyone is getting out
			std::vector<size_t> gets_in;    // who is being picked up here, if anyone
			bool walk_on = false;           // this is only as near as the car gets, and they walk from here
		};
		std::vector<stop> route;            // what is left of the journey, the driver's own destination last
		uint32_t from_x = 0, from_y = 0;    // where this leg of it began
		uint32_t minutes_along = 0, leg_minutes = 0;
		vehicle_way another_way;            // to follow for this leg, if roads closed or reopened during it; no pieces if not
		bool cut_short = false;             // and it does not get there: they think again where it ends
		bool counted_short = false;         // among parked_short, for this journey
		std::vector<size_t> walking_along;  // who is walking back to it with the driver, to be given a lift
	};

	Cars() = default;

	// Gives households their cars. Make it once every other place has been made, as each car is another one.
	// Draws no random numbers when nobody owns one, so a town without cars runs just as it did before there were any.
	// The routes must outlast it.
	Cars(const scenario& town, Places& places, const population_plan& population, const Routes& routes);

	const std::vector<car>& all() const { return m_cars; }
	bool can_drive(size_t person) const { return !m_people.empty() && m_people[person].drives; }

	// Call it when a road closes or reopens, with the routes as they were. Whoever is driving finishes the stretch of road
	// they are on and then goes another way, or to park as near as they can get, or stops at the junction if that is best.
	void roads_changed(const Routes& before, const Places& places);

	// Drives everything on by a minute, finds lifts for whoever asked for one, and sets off. Call it before people move.
	void run_cars(Places& places, Enviroment& world, const Behaviour& behaviour,
		const std::vector<std::shared_ptr<Agent>>& agents, int minute_of_day);

	// Where this person should head for on the way to where they want to be: the place itself, by whatever means, or
	// the car they are walking back to, or NOWHERE while they are in one, waiting for one, or about to set off in one, and
	// should stay as they are.
	int where_next(size_t person, int wanted, const Agent& agent, const Places& places);

	// Whether a car is on its way to pick this person up. They wait for it where they are.
	bool waiting(size_t person) const { return !m_people.empty() && m_people[person].waiting_for != NOWHERE; }

	// How long it would take this person to drive somewhere from where they are, with any walk to the car and from where it
	// is parked, or a negative number if they have no car to use or it is as well to walk. Nobody counts on a lift.
	double minutes_by_car(size_t person, int where, const Agent& agent, const Places& places) const;

	// The same between two places, for someone who has a car out with them. Negative if they have none.
	double minutes_with_the_car(size_t person, const Places::building& from, const Places::building& to, const Places& places) const;

	// Whether someone setting off without a car would first spend a minute asking for a lift.
	bool would_ask_for_a_lift(uint32_t x, uint32_t y, const Places::building& there) const;

	// What has happened since the run began: journeys by car, and people given a lift by their own household or a friend.
	size_t journeys() const { return m_journeys; }
	size_t family_lifts() const { return m_family_lifts; }
	size_t friend_lifts() const { return m_friend_lifts; }

	// And what closed roads have done: journeys that somebody would have driven but went some other way, cars that went
	// another way during a journey, journeys on which somebody had to get out short of where they were going and walk, and
	// walks back to a car.
	size_t not_driven() const { return m_not_driven; }
	size_t sent_round() const { return m_sent_round; }
	size_t parked_short() const { return m_parked_short; }
	size_t walks_back() const { return m_walks_back; }

	const parking_ledger& parking() const { return m_parking; }

	// For tests: makes every car stop at the square this gives, rather than at the door of where it is going.
	using parking_rule = std::function<grid_square(const Places::building& there)>;
	void park_away_from_doors(parking_rule where) { m_park_at = std::move(where); }

private:
	struct traveller
	{
		bool drives = false;
		int house = NOWHERE;
		int wants = NOWHERE;        // where they last wanted to be
		int asked_about = NOWHERE;  // the journey they have already looked for a car for, so as not to ask every minute
		int waiting_for = NOWHERE;  // the car that is on its way to them
		int going_to = NOWHERE;     // where they are being taken, once a car is waiting, coming or carrying them
		int setting_off = NOWHERE;  // the journey they are about to drive, as a position in m_setting_off
		int walking_to = NOWHERE;   // the car they are walking back to: their own, or one they will be given a lift in
		bool at_the_car = false;    // and are waiting beside, for its driver to go
		int waited = 0;             // minutes the driver has stood there for them
	};

	// A journey about to begin, while lifts are being found.
	struct trip
	{
		struct lift { size_t rider; int to; uint32_t x, y; };
		size_t which_car = 0;
		size_t driver = 0;
		int to = NOWHERE;
		std::vector<lift> lifts;
	};
	struct request { size_t rider = 0; int to = NOWHERE; };

	// Where a car stops for somebody going somewhere.
	struct parking_place
	{
		bool any = false;      // or it cannot get any nearer than it is
		uint32_t x = 0, y = 0;
		bool walk_on = false;  // it is not at the door
	};

	car_settings m_settings;
	const Routes* m_routes = nullptr;
	std::vector<car> m_cars;
	std::vector<traveller> m_people;
	std::vector<std::vector<size_t>> m_lives_at; // house to the people who live there
	std::vector<std::vector<size_t>> m_kept_at;  // and to the cars they own
	std::vector<trip> m_setting_off;
	std::vector<request> m_asking;
	parking_ledger m_parking;
	parking_rule m_park_at;

	parking_place parking_for(uint32_t x, uint32_t y, const Places::building& there) const;
	double door_to_door(uint32_t x, uint32_t y, const Places::building& there, parking_place* where = nullptr) const; // from the car, or negative
	double going_back_for_it(uint32_t x, uint32_t y, const car& one, const Places::building& there, const Places& places) const; // from somewhere else
	int worth_going_back_for(size_t person, uint32_t x, uint32_t y, int where, const Places& places) const; // the car, or NOWHERE
	int back_at_the_car(size_t person, const Agent& agent, const Places& places);
	bool aim(car::stop& stop, uint32_t x, uint32_t y, const Places& places) const;
	void park(car& one, const Places& places);
	void count_short(car& one);
	bool at_home(const car& one, const Places& places) const;
	uint32_t drive(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) const; // minutes, with parking, or Routes::NO_WAY
	int car_to_hand(size_t person, const Agent& agent, const Places& places) const;
	int free_to_drive(size_t person, const Agent& agent, const Places& places) const;

	// Finding lifts, before setting off
	std::vector<car::stop> stops_for(const trip& journey, const Places& places) const;
	uint32_t minutes_for(const trip& journey, const Places& places) const; // or Routes::NO_WAY
	void about_to_go(const trip& journey);
	bool fit_in(trip& journey, const request& asked, uint32_t x, uint32_t y, const Places& places) const; // whoever is at this square
	bool find_a_lift(const request& asked, const Places& places, const Behaviour& behaviour,
		const std::vector<std::shared_ptr<Agent>>& agents, int minute_of_day);

	// And driving
	void set_off(const trip& journey, Places& places, Enviroment& world, const std::vector<std::shared_ptr<Agent>>& agents);
	void next_leg(size_t which, Places& places, Enviroment& world);
	void drive_on(size_t which, Places& places, Enviroment& world, const std::vector<std::shared_ptr<Agent>>& agents);
	void pull_over(size_t which, Places& places, Enviroment& world);
	void go_no_further(size_t which, Places& places, Enviroment& world);
	void nobody_waits_for(size_t which);
	void walk_on(Agent& agent, const Places::building& from, Places& places, Enviroment& world);
	void get_in(car& one, size_t person, Agent& agent, Places& places);
	void get_out(Agent& agent, uint32_t x, uint32_t y, Places& places, Enviroment& world);

	size_t m_journeys = 0, m_family_lifts = 0, m_friend_lifts = 0;
	size_t m_not_driven = 0, m_sent_round = 0, m_parked_short = 0, m_walks_back = 0;
};
