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
// is back in its own space, wherever it stands. They go everywhere in it, park as near as closed roads and full spaces
// let them, walk the rest, and walk back to it when they next want it. A car that is shut in stays where it is until a road
// opens.
//
// space_for alone decides where a driver leaves a car, and set_down_at where it stops to let somebody out. Parking.h says
// what spaces there are. Where there is no limit on them, nothing is ever full and cars stop at the door if they can.

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

#include "Agent.h"
#include "Behaviour.h"
#include "Enviroment.h"
#include "Parking.h"
#include "Places.h"
#include "Population.h"
#include "Routes.h"
#include "Scenario.h"

class Cars
{
public:
	// Whoever has a new job may park where their workplace keeps room for its staff.
	void give_job(size_t person, int place)
	{
		if (person < m_people.size() && m_people[person].house != NOWHERE) m_people[person].works_at = place;
	}
	struct car
	{
		size_t house = 0;        // the place it belongs to
		size_t place = 0;        // the car itself, which is a place like any other
		int taken_by = NOWHERE;  // who has it out, or NOWHERE when it stands outside its own house
		bool moving = false;     // otherwise it is parked, and empty
		bool left = false;       // parked away from where its driver went, who has to walk back to it
		int space = NOWHERE;     // the group of spaces it stands in, or none if it is moving, there are no limits, or it may not be there
		int own_space = NOWHERE; // and the one that is kept for it, on this square
		uint32_t own_x = 0, own_y = 0;
		bool no_space = false;   // it stands where it may not, until somebody moves it in the night
		bool gone = false;       // stolen or burnt: in nobody's reach, and taking no space
		uint32_t gone_until = 0; // the minute count it is found and brought home, which for a burnt one never comes

	private:
		friend class Cars;

		struct stop
		{
			uint32_t x = 0, y = 0;
			int place = NOWHERE;            // where people get out here are going, if anyone is getting out
			std::vector<size_t> gets_in;    // who is being picked up here, if anyone
			bool walk_on = false;           // this is only as near as the car gets, and they walk from here
			bool closed_off = false;        // because of closed roads
			int space = NOWHERE;            // to park in
		};
		std::vector<stop> route;            // what is left of the journey, the driver's own destination last
		uint32_t from_x = 0, from_y = 0;    // where this leg of it began
		uint32_t minutes_along = 0, leg_minutes = 0;
		vehicle_way another_way;            // to follow for this leg, if roads closed or reopened during it; no pieces if not
		bool cut_short = false;             // and it does not get there: they think again where it ends
		bool counted_short = false;         // among parked_short, for this journey
		bool closed_off = false;            // it was left where it is because of closed roads
		std::vector<int> full;              // spaces it has tried on this journey
		std::vector<size_t> walking_along;  // who is walking back to it with the driver, to be given a lift
	};

	Cars() = default;

	// Gives households their cars. Make it once every other place has been made, as each car is another one.
	// Draws no random numbers when nobody owns one, so a town without cars runs just as it did before there were any.
	// The routes must outlast it.
	Cars(const scenario& town, Places& places, const population_plan& population, const Routes& routes);

	const std::vector<car>& all() const { return m_cars; }
	bool can_drive(size_t person) const { return !m_people.empty() && m_people[person].drives; }

	// Call it when a road closes, reopens or changes speed, with the routes as they were. Whoever is driving finishes the stretch
	// of road they are on, at whatever pace can be kept there now, and then goes another way if that is quicker or the only one, or to park as near as they can get, or stops at the junction if that is best.
	void roads_changed(const Routes& before, const Places& places);

	// Takes a car that is parked and empty out of the town until that minute, and lets go of whoever was on the way to
	// it or waiting for it.
	void take_away(size_t place, uint32_t until, Places& places);
	// Call once a minute, before people move, in a town where cars can be taken: brings back those that are due.
	void start_the_minute(uint32_t minute_count, Places& places);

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
	double minutes_with_the_car(size_t person, int from, int to, const Places& places) const;

	// Whether someone setting off without a car would first spend a minute asking for a lift.
	bool would_ask_for_a_lift(uint32_t x, uint32_t y, const Places::building& there) const;

	// What has happened since the run began: journeys by car, and people given a lift by their own household or a friend.
	size_t journeys() const { return m_journeys; }
	size_t family_lifts() const { return m_family_lifts; }
	size_t friend_lifts() const { return m_friend_lifts; }

	// And what closed roads have done: journeys that somebody would have driven but went some other way, cars that went
	// another way during a journey, which they also do because a road is slow, journeys on which somebody had to get out short of where they were going and walk, and
	// walks back to a car, for that reason or because it was parked away from the door.
	size_t not_driven() const { return m_not_driven; }
	size_t sent_round() const { return m_sent_round; }
	size_t parked_short() const { return m_parked_short; }
	size_t walks_back() const { return m_walks_back; }

	// What looking for a space has done. Minutes are added up over everyone, and those at the end of a drive are spent
	// driving on from a full place, or walking from the space to where they were going.
	struct parking_troubles
	{
		size_t no_car = 0;          // cars that households went without, for want of anywhere to keep one
		size_t searching = 0, walking = 0;
		size_t gone_home = 0;       // journeys on which they took the car home, to go some other way
		size_t dropped = 0;         // and of those, when they then thought better of it
		size_t no_space = 0;        // cars left where they may not be
		size_t sharing_a_car = 0;   // minutes that people spent in a car with somebody else
	};
	const parking_troubles& troubles() const { return m_troubles; }
	const Parking& parking() const { return m_parking; }
	std::vector<int> knows_to_be_full(size_t person) const; // groups of spaces, and three at most

	// For tests, where there are no limits: makes every car stop at the square this gives, rather than at the door.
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
		int errand_for = NOWHERE;   // who they are walking to a car to give a lift to, before coming home
		uint32_t errand_x = 0, errand_y = 0; // and where that is
		int works_at = NOWHERE;
		int not_by_car = NOWHERE;   // where they found nowhere to park, and will not try again to drive to today
		int found_full[3] = { NOWHERE, NOWHERE, NOWHERE }; // the last few spaces they were turned away from today
		bool on_the_way_without = false; // to there, having gone home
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
		bool closed_off = false;
		int space = NOWHERE;
	};

	car_settings m_settings;
	uint32_t m_minute = 0; // as last told
	const Routes* m_routes = nullptr;
	std::vector<car> m_cars;
	std::vector<traveller> m_people;
	std::vector<std::vector<size_t>> m_lives_at; // house to the people who live there
	std::vector<std::vector<size_t>> m_kept_at;  // and to the cars they own
	std::vector<trip> m_setting_off;
	std::vector<request> m_asking;
	Parking m_parking;
	parking_troubles m_troubles;
	std::vector<size_t> m_on_errands; // whoever is walking to a car for one
	parking_rule m_park_at;

	parking_place set_down_at(uint32_t x, uint32_t y, const Places::building& there) const;
	parking_place space_for(uint32_t x, uint32_t y, int where, const car& one, size_t driver, const Places& places) const;
	double by_way_of(uint32_t x, uint32_t y, int where, const parking_place& stops, bool come_what_may, const Places& places) const;
	double door_to_door(uint32_t x, uint32_t y, int where, const car& one, size_t driver, const Places& places) const; // from the car, or negative
	double going_back_for_it(uint32_t x, uint32_t y, const car& one, size_t driver, int where, const Places& places) const; // from somewhere else
	int worth_going_back_for(size_t person, uint32_t x, uint32_t y, int where, const Places& places) const; // the car, or NOWHERE
	int back_at_the_car(size_t person, const Agent& agent, const Places& places);
	bool aim(const car& one, car::stop& stop, bool last, uint32_t x, uint32_t y, const Places& places) const;
	void park(car& one, int space, const Places& places);
	void let_go(size_t person, const Places& places);
	int on_an_errand(size_t person, const Agent& agent, const Places& places);
	void drop_errand(size_t person, const Places& places);
	void found_it_full(size_t which, Places& places, Enviroment& world);
	void take_it_home(size_t which, Places& places, Enviroment& world);
	void clear_the_streets(Places& places, const std::vector<std::shared_ptr<Agent>>& agents);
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
