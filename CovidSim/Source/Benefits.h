#pragma once

// What each benefit comes to for one home on one day: facts about the home go in and amounts come out. Nothing is kept
// here and nothing is drawn at random. Money says who counts, keeps the averages and pays.

#include <cstdint>

#include "BenefitSettings.h"
#include "Government.h"

// One home as a claim sees it. Whoever is dead or held counts for nothing.
struct benefit_home
{
	uint32_t working_age = 0, old = 0, children = 0; // 18 to 64, 65 and over, and under 18
	uint32_t lost_job = 0;                           // of the first, those still within their days of lost job pay
	double rent = 0;                                 // a day; 0 with no house
	double average_pay = 0;                          // a day, of everyone there together
	double top_pay = 0;                              // and of the best paid alone
	double savings = 0;
	double pension = 0;                              // paid to the home that day
};

// Each benefit's amount for the day, in the order of the enum
struct benefit_sums
{
	double paid[benefit_settings::COUNT] = {};
	double clawed_back = 0; // child benefit that the pay of the best paid took off

	double of(benefit which) const { return paid[(size_t)which]; }
	double total() const;
};

// What a government has ordered of them changes the full rates; it cannot switch on one that the scenario has off.
benefit_sums benefits_for(const benefit_settings& benefits, const benefit_home& home, const orders& ordered = {});
