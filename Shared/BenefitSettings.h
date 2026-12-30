#pragma once

// What a scenario says about benefits: money for homes that cannot pay their way. They count only with household budgets.
//
// Amounts are a day, where 1 is an average day's pay after tax, about 130 pounds in the United Kingdom in 2026. Most follow
// British rates and some are guesses: see "Benefits" in CovidSim/MODEL.md.

#include <cstddef>
#include <cstdint>
#include <string>

// Add to the end, never renumber: what a government says of each is saved in this order.
enum class benefit : uint8_t { LOW_PAY = 0, CHILD = 1, LOST_JOB = 2, PENSION_TOP_UP = 3, COUNT };

struct benefit_settings
{
	static const size_t COUNT = (size_t)benefit::COUNT;

	bool on = false; // and then each of these, unless switched off
	bool low_pay = true, child = true, lost_job = true, pension_top_up = true;

	// Low pay, as universal credit
	double single = 0.107, couple = 0.168; // allowances
	double further_adult = 0.107;          // [G] as much as someone alone
	double per_child = 0.077;
	double rent_share = 1;                 // [G] of the rent, that is paid
	double work_allowance = 0.108;         // pay that a home with children keeps in full
	double taper = 0.55;                   // of each unit of pay above that, how much comes off
	double savings_from = 46, savings_to = 123; // savings above the first count against it, and above the second end it
	double savings_count = 0.00057;        // a day, for each unit above savings_from
	uint32_t averaged_over = 30;           // [G] days that pay is averaged over, for this and child benefit
	double claimed_by = 1;                 // [G] the share of homes that claim what they can

	// Child benefit
	double first_child = 0.030, next_child = 0.020;
	double claw_from = 1.013, claw_to = 1.351; // the highest earner's pay a day, over which it shrinks to nothing

	// For whoever lost a job during the run
	double lost_job_pay = 0.105;
	uint32_t lost_job_days = 182;

	// What a home with nobody under 65 is lifted to, besides its rent
	double old_single = 0.261, old_couple = 0.398;

	bool is_on(benefit which) const;

	bool operator==(const benefit_settings&) const = default;
};

// An empty string if the settings make sense, or a sentence saying what is wrong.
std::string check_benefits(const benefit_settings& benefits);
