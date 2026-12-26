#pragma once

// The cars people own, the journeys they make in them, and the lifts they give one another.
//
// A car is a place like a bus is, so whoever is in it breathes the air of the car and nobody else's: nothing passes
// between them and the people in the street. Someone driving alone is out of the epidemic altogether until they arrive.
// It is lifts that spread the disease: to people of the same household, who share their air at home anyway, and to
// friends, who mostly do not. How willing people are to give them is set in the scenario; the few figures that are not
// are gathered at the top of Cars.cpp. All of them are assumptions.
//
// A car belongs to a household and only one person can have it at a time. Whoever takes it out goes everywhere in it
// until it is home again, so it is never left behind by someone who could have driven it.

#include <cstdint>
#include <memory>
#include <vector>

#include "Agent.h"
#include "Behaviour.h"
#include "Enviroment.h"
#include "Places.h"
#include "Population.h"
#include "Routes.h"
#include "Scenario.h"

class Cars
{
public:
	struct car
	{
		size_t house = 0;        // the place it belongs to
		size_t place = 0;        // the car itself, which is a place like any other
		int taken_by = NOWHERE;  // who has it out, or NOWHERE when it stands outside its own house
		bool moving = false;     // otherwise it is parked, and empty

	private:
		friend class Cars;

		struct stop
		{
			uint32_t x = 0, y = 0;
			int place = NOWHERE;            // where people get out here are going, if anyone is getting out
			std::vector<size_t> gets_in;    // who is being picked up here, if anyone
		};
		std::vector<stop> route;            // what is left of the journey, the driver's own destination last
		uint32_t from_x = 0, from_y = 0;    // where this leg of it began
		uint32_t minutes_along = 0, leg_minutes = 0;
		vehicle_way another_way;            // to follow for this leg, if roads closed or reopened during it; no pieces if not
		bool cut_short = false;             // and it does not get there: everyone gets out where it ends
	};

	Cars() = default;

	// Gives households their cars. Make it once every other place has been made, as each car is another one.
	// Draws no random numbers when nobody owns one, so a town without cars runs just as it did before there were any.
	// The routes must outlast it.
	Cars(const scenario& town, Places& places, const population_plan& population, const Routes& routes);

	const std::vector<car>& all() const { return m_cars; }
	bool can_drive(size_t person) const { return !m_people.empty() && m_people[person].drives; }

	// Call it when a road closes or reopens, with the routes as they were. Whoever is driving finishes the stretch of road
	// they are on and then goes another way. If there is none, they stop at the junction and everyone goes on without the car.
	void roads_changed(const Routes& before, const Places& places);

	// Drives everything on by a minute, finds lifts for whoever asked for one, and sets off. Call it before people move.
	void run_cars(Places& places, Enviroment& world, const Behaviour& behaviour,
		const std::vector<std::shared_ptr<Agent>>& agents, int minute_of_day);

	// Where this person should head for on the way to where they want to be: the place itself, by whatever means, or
	// NOWHERE while they are in a car, waiting for one, or about to set off in one, and should stay as they are.
	int where_next(size_t person, int wanted, const Agent& agent, const Places& places);

	// Whether a car is on its way to pick this person up. They wait for it where they are.
	bool waiting(size_t person) const { return !m_people.empty() && m_people[person].waiting_for != NOWHERE; }

	// How long it would take this person to drive somewhere from where they are, or a negative number if they have no car
	// to hand or it is near enough to walk to. Nobody counts on a lift.
	double minutes_by_car(size_t person, int where, const Agent& agent, const Places& places) const;

	// The same between two places, for someone who has a car out with them. Negative if they have none.
	double minutes_with_the_car(size_t person, const Places::building& from, const Places::building& to) const;

	// Whether someone setting off without a car would first spend a minute asking for a lift.
	bool would_ask_for_a_lift(uint32_t x, uint32_t y, const Places::building& there) const;

	// What has happened since the run began: journeys by car, and people given a lift by their own household or a friend.
	size_t journeys() const { return m_journeys; }
	size_t family_lifts() const { return m_family_lifts; }
	size_t friend_lifts() const { return m_friend_lifts; }

	// And what closed roads have done: journeys that somebody would have driven but went some other way, cars that went
	// another way during a journey, and those that could get no further.
	size_t not_driven() const { return m_not_driven; }
	size_t sent_round() const { return m_sent_round; }
	size_t given_up() const { return m_given_up; }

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

	car_settings m_settings;
	const Routes* m_routes = nullptr;
	std::vector<car> m_cars;
	std::vector<traveller> m_people;
	std::vector<std::vector<size_t>> m_lives_at; // house to the people who live there
	std::vector<std::vector<size_t>> m_kept_at;  // and to the cars they own
	std::vector<trip> m_setting_off;
	std::vector<request> m_asking;

	uint32_t drive(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) const; // minutes, with parking, or Routes::NO_WAY
	int car_to_hand(size_t person, const Agent& agent, const Places& places) const;
	int free_to_drive(size_t person, const Agent& agent, const Places& places) const;

	// Finding lifts, before setting off
	std::vector<car::stop> stops_for(const trip& journey, const Places& places) const;
	uint32_t minutes_for(const trip& journey, const Places& places) const; // or Routes::NO_WAY
	void about_to_go(const trip& journey);
	bool fit_in(trip& journey, const request& asked, const Agent& rider, const Places& places) const;
	bool find_a_lift(const request& asked, const Places& places, const Behaviour& behaviour,
		const std::vector<std::shared_ptr<Agent>>& agents, int minute_of_day);

	// And driving
	void set_off(const trip& journey, Places& places, Enviroment& world, const std::vector<std::shared_ptr<Agent>>& agents);
	void next_leg(size_t which, Places& places, Enviroment& world);
	void drive_on(size_t which, Places& places, Enviroment& world, const std::vector<std::shared_ptr<Agent>>& agents);
	void pull_over(size_t which, Places& places, Enviroment& world);
	void get_in(car& one, size_t person, Agent& agent, Places& places);
	void get_out(Agent& agent, uint32_t x, uint32_t y, Places& places, Enviroment& world);

	size_t m_journeys = 0, m_family_lifts = 0, m_friend_lifts = 0;
	size_t m_not_driven = 0, m_sent_round = 0, m_given_up = 0;
};
