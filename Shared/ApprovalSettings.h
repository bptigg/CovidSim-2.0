#pragma once

// What a scenario says about what people think of their government, and about the pay they lose to what it orders.
//
// Not one figure here comes from data. They are guesses, to be varied: see "Approval" in CovidSim/MODEL.md.

#include <cstddef>
#include <cstdint>
#include <string>

struct money_settings
{
	double furlough = 0;         // the share of a day's pay that is still paid to somebody whose work is shut by order
	double hardship_fades = 0.02; // how much of the hardship that is left goes each day

	bool operator==(const money_settings&) const = default;
};

// What a scenario says about each home's money: what comes in, what has to be paid, and what is kept. The unit is one day's
// pay of an average job. See "Household money" in CovidSim/MODEL.md. Guesses, all of them.
struct budget_settings
{
	bool on = false;
	// Pay for a day worked, by the kind of place
	double wage_office = 1.1, wage_health = 1.1, wage_school = 1.1, wage_police = 1.2;
	double wage_transport = 1, wage_other = 1, wage_shop = 0.7, wage_venue = 0.65;
	double rent = 0.4;                             // a day for each home, and none for someone with no home
	double needs_adult = 0.25, needs_child = 0.12; // a day: food and bills
	double wants_adult = 0.25;                     // a day
	double savings = 20;        // what homes start with, on average, in days of their own needs
	double savings_spread = 1;  // how uneven that is: 0 for all alike
	double cushion = 14;        // below this many days of needs in hand, wants are cut
	double sinks_in = 7;        // days for feelings to follow the facts
	double benefit = 0.5;       // the share of needs that a home with no pay is given
	uint32_t benefit_after = 7; // days without pay first
	double sick_pay = 1;        // the share of a day's pay that somebody off ill is still paid
	double job_found = 0.02;    // the chance each day that somebody without work finds it, if a job is free
	double cut_back = 0.8;      // the share of paid outings dropped by the most disgruntled
	double pension = 0;         // for each of 65 and over without work, a share of their own needs; 0 for no pension

	bool operator==(const budget_settings&) const = default;
};

// An empty string if they make sense, or a sentence saying what is wrong.
std::string check_budget(const budget_settings& budget);

// What a person's approval is made of, each from 0 to 1. It is the plain average of the five.
// The number of each is saved in scenario files: add to the end, never renumber.
enum class approval_part : uint8_t { TRUST = 0, WORRY = 1, PATIENCE = 2, MONEY = 3, FAIRNESS = 4, COUNT };

// What people decide for themselves whether to do. These are saved by number too.
enum class choice : uint8_t { MASKS = 0, NO_MIXING = 1, STAY_AT_HOME = 2, VACCINE = 3, COUNT };

struct approval_settings
{
	static const size_t PARTS = (size_t)approval_part::COUNT;
	static const size_t CHOICES = (size_t)choice::COUNT;

	bool on = false;

	// A part that is switched off stays at its usual level, and still counts in the average.
	bool moves[PARTS] = { true, true, true, true, true };

	double usual = 0.5;    // approval when nothing is happening, in the middle of the town
	double spread = 0.2;   // how far above and below that people's usual levels are
	double drift = 0.05;   // how much of the way back to usual each part goes each day
	double lopsided = 1;   // how much more people who disapprove mind what is done to them, and less they are won over; 0 for not at all

	double trust_reversal = 0.1;    // lost when an order is reversed soon after its last change
	double trust_steady = 0.005;    // gained each day once orders have not changed for a while
	uint32_t trust_days = 14;       // how many days that while is, and how many count as soon
	double trust_no_bed_close = 0;  // lost each day that they or someone close need a hospital bed and there is none
	double trust_no_bed_town = 0;   // lost each day by everyone, times the share of those needing a bed who find none

	double worry_seen = 0.02;       // gained each day when as many more people are visibly ill than a week ago as worry_at says
	double worry_cases = 0.02;      // and when as many cases as that are reported in a week
	double worry_at = 0.01;         // share of the town
	double worry_close = 0.03;      // and each day that someone they live with or know is ill

	double patience_restricted = 0.01; // lost each day that a restriction applies to them, kept to or not
	double money_lost = 0.03;          // lost for a day when nobody in the household who works is paid
	double money_covered = 0.005;      // gained for a day when furlough pays them all
	double fairness_hit = 0.03;        // lost each day, times how much more of the last days they have lost than others have
	uint32_t fairness_days = 14;       // how many days those last days are

	// How much what people do depends on approval, and on fear by itself. With 0 for all of them, the same people do as
	// they are told as if there were no approval.
	double by_approval[CHOICES] = { 0, 0, 0, 0 };
	double by_worry[CHOICES] = { 0, 0, 0, 0 };
	double mix = 0; // 0 for the same people keeping to every rule, 1 for different ones for each

	// What fear does besides, at its most: it counts for that much of the chance, and for none when there is no fear.
	// Unsourced, like the rest.
	double fear_absent = 0.005; // the chance each day that someone due at work or school stays at home
	double fear_mask = 0.3;     // the chance each day that they wear a mask where one would be ordered, without being told

	bool operator==(const approval_settings&) const = default;
};

// An empty string if the settings make sense, or a sentence saying what is wrong.
std::string check_approval(const approval_settings& approval, const money_settings& money);
