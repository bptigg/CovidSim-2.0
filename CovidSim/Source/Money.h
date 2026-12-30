#pragma once

// The pay each household loses because the government has shut the places it works in, or fear has kept someone from
// them, day by day: a tally, for whoever needs to know how hard pressed a household is.
//
// And, if the scenario asks for household budgets, what each home has: every midnight pay goes in, needs are paid first
// and wants from what is left. Nobody owes anything. Nothing here is drawn at random.

#include <algorithm>
#include <cstdint>
#include <memory>
#include <vector>

#include "Agent.h"
#include "ApprovalSettings.h"
#include "BenefitSettings.h"
#include "Benefits.h"
#include "Jobs.h"
#include "Places.h"
#include "Population.h"

// Whether this person had a day's work that day, and lost it because the place was shut by order. Only pubs, shops and the
// like stop paying: offices work from home, and schools are assumed to go on paying. Ask before the orders change.
bool lost_a_days_work(const person_plan& person, const Places& places, CONSTANTS::DAY_OF_THE_WEEK day);

// Old enough to be paid for it, and not yet of an age to have retired.
bool of_working_age(uint32_t age);

// One home's budget, in days' pay of an average job.
struct home_money
{
	double savings = 0;
	double at_start = 0, came_in = 0, spent = 0, taken = 0;  // since the run began
	double needs = 0, wants = 0, benefit = 0;                // on the day that ended
	double paid_needs = 0, paid_wants = 0;                   // and of those, what was paid for
	double short_wants = 0, short_needs = 0;                 // how much of each has been going unpaid, from 0 to 1
	double used_to = 0;                                      // the share of wants that they went without to begin with
	uint32_t days_unpaid = 0;                                // days running with no pay coming in
};

// The town's money on the day that ended. Averages are over the living, and a home counts if anyone in it is alive.
struct money_day
{
	double average_savings = 0;                                             // of a home
	uint32_t with_none = 0, homes_disgruntled = 0, homes_desperate = 0;     // homes with more than 0.1 of each
	double disgruntled = 0, desperate = 0;
	double pay = 0, furlough = 0, sick_pay = 0, benefit = 0, not_paid = 0;  // not paid: of fines and losses
	double pension = 0;
	uint32_t without_work = 0, jobs_lost = 0, jobs_found = 0, outings_cut = 0;
	// With benefits on, what each came to, in the order of the enum, and how many homes had it. They add up to benefit.
	double benefits_paid[benefit_settings::COUNT] = {};
	uint32_t benefit_homes[benefit_settings::COUNT] = {};
	double clawed_back = 0; // child benefit that high pay took off
};

// What a home with these needs a day has when the run begins. Looked up, so that it changes nobody else's luck.
double savings_at_start(const budget_settings& budget, uint32_t seed, uint32_t home, double needs);

class Money
{
public:
	// Budgets need the places, for what each job pays. Without them, only the tally is kept.
	Money(const money_settings& settings, const population_plan& population, const budget_settings& budget = {},
		const Places* places = nullptr, uint32_t seed = 0, const benefit_settings& benefits = {});

	// Benefits count only with budgets, and then take the place of money.benefit.
	bool benefits() const { return budgets() && m_benefits.on; }
	// What the government has ordered of them, from the next midnight that money is counted.
	void set_orders(const orders& ordered) { m_orders = ordered; }

	// Call once a day at midnight, before the government speaks, with the day of the week that has just ended.
	// Those kept from work are whom crime has hurt, or burnt out: they lose the day where it is not paid for.
	void end_the_day(const Places& places, CONSTANTS::DAY_OF_THE_WEEK ended, const std::vector<std::shared_ptr<Agent>>& agents,
		const std::vector<bool>& stayed_off = {}, const std::vector<bool>& kept_from_work = {}, const std::vector<bool>& off_sick = {},
		const std::vector<bool>& away = {}); // away: in prison or waiting to go, and so paid no pension

	// Takes money from this person's household: this many days' pay of one of its earners, or whole ones where nobody earns.
	// With budgets it comes out of their savings too, as far as those go.
	void take(size_t person, double days);
	// Held or in prison as their shift began on this day of the run, the first being 0: a day's pay that they never get.
	void miss_a_day(size_t person, uint32_t day);
	// They earn nothing more. Their household still counts them among its earners, so that what is lost weighs the same.
	void lose_job(size_t person);
	// With budgets only: they work at this place from now on, and are paid what it pays.
	void give_job(size_t person, const Places& places, const job& one);
	bool has_lost_job(size_t person) const { return budgets() && m_lost_job[person]; }
	// How many went without a day's pay on the day that ended because crime kept them from work.
	double kept_pay() const { return m_kept_pay; }

	// All of these are for the household this person lives in, and in days' pay for each of its earners: 1 means that
	// everyone there who works lost the whole of the day.
	double lost(size_t person) const { return m_households[m_lives_in[person]].lost; }       // on the day that ended
	double covered(size_t person) const { return m_households[m_lives_in[person]].covered; } // by furlough, that day
	double hardship(size_t person) const { return m_households[m_lives_in[person]].hardship; } // what they have lost so far, fading

	// How hard the lack of money pushes them to take what is not theirs, from 0 to 1: lost pay without budgets,
	// as much of it as the scenario says pushes hardest, and with them how desperate the home is.
	double pull_to_theft(size_t person, double hardship_at) const
	{
		return budgets() ? desperate(person) : std::min(1.0, hardship(person) / hardship_at);
	}

	// The rest only with budgets.
	bool budgets() const { return !m_homes.empty(); }
	const home_money& home(size_t person) const { return m_homes[m_lives_in[person]]; }
	double disgruntled(size_t person) const; // at going without: wants beyond what they were used to, or needs if that is more
	double desperate(size_t person) const { return home(person).short_needs; }
	// The share of outings that cost money which they think better of, and how often anyone did on the day that ended.
	double cut_back(size_t person) const { return m_budget.cut_back * disgruntled(person); }
	void outings_were_cut(uint32_t times) { m_today.outings_cut = times; }
	const money_day& today() const { return m_today; }
	uint32_t days_ended() const { return m_days_ended; }
	double wage(size_t person) const { return m_wages[person]; } // for a day worked, by the job they began the run with
	double average_wage() const; // of those with a job

private:
	struct household
	{
		uint32_t earners = 0;
		double lost = 0, covered = 0, hardship = 0;
	};

	void tally(size_t person, double days);
	void budget_the_day(const Places& places, CONSTANTS::DAY_OF_THE_WEEK ended, const std::vector<std::shared_ptr<Agent>>& agents,
		const std::vector<bool>& stayed_off, const std::vector<bool>& kept_from_work, const std::vector<bool>& off_sick,
		const std::vector<bool>& away);
	bool draws_pension(const person_plan& person) const;
	double share_of_needs(size_t home, bool has_a_house, uint32_t grown_ups) const;
	// Every home as a claim sees it, but for its rent, savings and pension, which the caller knows.
	std::vector<benefit_home> claimants(const std::vector<std::shared_ptr<Agent>>* agents, const std::vector<bool>& away) const;
	bool claims(size_t home) const;
	bool due_lost_job_pay(size_t person) const;

	money_settings m_settings;
	budget_settings m_budget;
	benefit_settings m_benefits;
	std::vector<home_money> m_homes;  // as m_households, and empty without budgets
	std::vector<double> m_wages;      // for a day worked, by person
	// The day each person last missed, plus 1; two, because the first minute of a day comes before the last one is added up
	std::vector<uint32_t> m_missed[2];
	std::vector<bool> m_lost_job;
	// Kept with benefits on: the pay of each home and of each person, averaged over the days lately, and the days of lost job
	// pay that each person has had since the job went
	std::vector<double> m_average_pay, m_average_own;
	std::vector<uint32_t> m_lost_job_days;
	uint32_t m_seed = 0;
	orders m_orders; // the latest, of which only what they say of benefits counts here
	uint32_t m_days_ended = 0, m_jobs_lost = 0;
	double m_not_paid = 0;
	money_day m_today;
	double m_kept_pay = 0;
	std::vector<person_plan> m_people;
	std::vector<size_t> m_lives_in;
	std::vector<household> m_households; // and one each for people with no home
};
