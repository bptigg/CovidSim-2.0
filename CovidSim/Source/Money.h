#pragma once

// The pay each household loses because the government has shut the places it works in, or fear has kept someone from
// them, day by day. Nobody spends or owes
// anything here: it is a tally, for whoever needs to know how hard pressed a household is.

#include <cstdint>
#include <memory>
#include <vector>

#include "Agent.h"
#include "ApprovalSettings.h"
#include "Places.h"
#include "Population.h"

// Whether this person had a day's work that day, and lost it because the place was shut by order. Only pubs, shops and the
// like stop paying: offices work from home, and schools are assumed to go on paying. Ask before the orders change.
bool lost_a_days_work(const person_plan& person, const Places& places, CONSTANTS::DAY_OF_THE_WEEK day);

class Money
{
public:
	Money(const money_settings& settings, const population_plan& population);

	// Call once a day at midnight, before the government speaks, with the day of the week that has just ended.
	// Those kept from work are whom crime has hurt, or burnt out: they lose the day where it is not paid for.
	void end_the_day(const Places& places, CONSTANTS::DAY_OF_THE_WEEK ended, const std::vector<std::shared_ptr<Agent>>& agents,
		const std::vector<bool>& stayed_off = {}, const std::vector<bool>& kept_from_work = {});

	// Takes money from this person's household: this many days' pay of one of its earners, or whole ones where nobody earns.
	void take(size_t person, double days);
	// They earn nothing more. Their household still counts them among its earners, so that what is lost weighs the same.
	void lose_job(size_t person) { m_people[person].staff = false; m_people[person].daily_place = NOWHERE; }
	// How many went without a day's pay on the day that ended because crime kept them from work.
	double kept_pay() const { return m_kept_pay; }

	// All of these are for the household this person lives in, and in days' pay for each of its earners: 1 means that
	// everyone there who works lost the whole of the day.
	double lost(size_t person) const { return m_households[m_lives_in[person]].lost; }       // on the day that ended
	double covered(size_t person) const { return m_households[m_lives_in[person]].covered; } // by furlough, that day
	double hardship(size_t person) const { return m_households[m_lives_in[person]].hardship; } // what they have lost so far, fading

private:
	struct household
	{
		uint32_t earners = 0;
		double lost = 0, covered = 0, hardship = 0;
	};

	money_settings m_settings;
	double m_kept_pay = 0;
	std::vector<person_plan> m_people;
	std::vector<size_t> m_lives_in;
	std::vector<household> m_households; // and one each for people with no home
};
