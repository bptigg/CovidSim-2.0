#pragma once

// How each person decides where to be. Work, school and sleep come first, and around them people go out when they feel
// like it: how much depends on what they are like, what they want at that moment, the time, the day and the weather.
//
// The numbers behind the decisions are assumptions. They are gathered at the top of Behaviour.cpp so that they can be
// changed in one place, and so that a trained network can later be put in their stead and the two compared.

#include <cstdint>
#include <vector>

#include "Agent.h"
#include "Places.h"
#include "Population.h"
#include "Scenario.h"

// What a person is like. Each runs from 0 to 1 and hardly changes.
struct person_traits
{
	double sociability = 0.5;        // how much they want other people about
	double caution = 0.5;            // how carefully they behave when ill
	double conscientiousness = 0.5;  // how reliably they turn up to things
	double routine = 0.5;            // how much they like staying in and doing the same thing
};

// What a person wants at the moment. Each runs from 0 for not at all to 1 for very much.
struct person_needs
{
	double tiredness = 0.3;
	double hunger = 0.3;
	double company = 0.3;
	double supplies = 0.3; // the shopping
};

class Behaviour
{
public:
	Behaviour() = default;
	Behaviour(const scenario& town, const Places& places, const population_plan& population);

	const person_traits& traits(size_t person) const { return m_people[person].traits; }
	const person_needs& needs(size_t person) const { return m_people[person].needs; }

	// For experiments: makes everyone equally careful about going out while ill.
	void set_caution_for_everyone(double caution);

	// Where this person should be now, as a place number, or NOWHERE if they have nowhere to be.
	int where_to_be(size_t person, uint32_t minute_count, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day,
		double weather, const Places& places, const Agent& agent);

	// Whether this person is on duty at this place at this moment, rather than visiting it.
	bool working_now(size_t person, int place, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day) const;

	// They could not get in, so they will think again.
	void give_up(size_t person);

	// Moves what people want along, and is called once a minute for everyone.
	void pass_a_minute(size_t person, const Agent& agent, int minute_of_day, const Places& places);

private:
	struct resident
	{
		person_traits traits;
		person_needs needs;
		person_plan plan;                // their home and workplace, as place numbers
		int going_to = NOWHERE;          // the outing they are on, if any
		int outing_ends = -1;            // the minute count it finishes at
		int illness_decided_on_day = -1; // they make up their mind once a day about going out while ill
		bool staying_in = false;
	};

	std::vector<resident> m_people;
	std::vector<std::vector<size_t>> m_by_type; // which places are of each kind, for finding somewhere to go
	behaviour_model m_model = behaviour_model::RULES;

	int choose(size_t person, uint32_t minute_count, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day,
		double weather, const Places& places, bool feels_ill);
	int somewhere_to_go(building_type type, uint32_t x, uint32_t y, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day, const Places& places) const;
};
