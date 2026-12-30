#pragma once

// Those who decide. Once a day a government is told how things stand and says what is ordered from then on. It sees
// only what a real one would - the cases it hears of, the beds in use, the deaths - and never who is really infected.
//
// Everything a government is told and everything it can say is a plain number, so that a trained network can stand in
// for the rules without anything else having to change. Governance carries the orders out, whoever gave them, which is
// what makes two governments comparable.

#include <cstdint>
#include <memory>

#include "GovernmentSettings.h"

// What the government knows at the start of a day.
struct situation
{
	int day = 0;                  // days since the run started
	uint32_t people = 0;          // in the town when the run started
	uint32_t cases_this_week = 0; // reported in the last seven days, not all there were
	uint32_t cases_last_week = 0; // and in the seven days before those
	uint32_t in_hospital = 0;
	uint32_t hospital_beds = 0;
	uint32_t deaths = 0;          // since the run started
	double ppe_in_store = 0;      // sets for each member of hospital staff
	double vaccinated = 0;        // share of people who have had a dose
	bool vaccine_ready = false;
	double public_anger = 0;      // 1 less average approval, at the weekly poll a week ago; 0 until one is in, or with approval off
	double benefit_cost = 0;      // paid out in benefits on the day that ended, in days' pay; 0 with benefits off
};

// What is ordered of one benefit: its full rate, before anything is taken off, is multiplied and then added to.
struct benefit_order
{
	double times = 1;
	double extra = 0; // a day

	double of(double full) const { return full * times + extra; }
	bool operator==(const benefit_order&) const = default;
};

// What is in force until the government next speaks.
struct orders
{
	uint32_t level = 0; // for the record; what follows from it is spelt out below
	bool in_force[government_settings::MEASURES] = {};
	bool vaccinate = false;
	benefit_order benefits[benefit_settings::COUNT]; // in the order of the enum; as the scenario has them unless said

	bool has(measure what) const { return in_force[(size_t)what]; }
	bool operator==(const orders&) const = default;
};

class Government
{
public:
	virtual ~Government() = default;
	virtual orders decide(const situation& today) = 0; // asked once a day, in order
};

// Raises the level the day the figures call for it, and eases it one level at a time once they have stayed below what
// that level needs for long enough. The wait is what stops the level flapping up and down from one day to the next.
class RuleGovernment : public Government
{
public:
	explicit RuleGovernment(const government_settings& settings) : m_settings(settings) {}
	orders decide(const situation& today) override;

private:
	government_settings m_settings;
	uint32_t m_level = 0;
	uint32_t m_quiet_days = 0; // running, with the figures below what this level needs

	uint32_t level_called_for(const situation& today) const;
};

// The government these settings ask for, or nothing if they ask for none.
std::unique_ptr<Government> make_government(const government_settings& settings);
