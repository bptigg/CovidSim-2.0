#pragma once

// Luck that is looked up rather than drawn. The same seed, person, day and purpose always give the same number, whatever
// else has been drawn and in whatever order, so nothing here can change anybody else's luck. It is whole-number sums all
// the way, and so the same on every computer, unlike the draws in Random.h.

#include <cstdint>

namespace keyed
{
	// What the number is for. Never renumber these, or the same seed gives another run.
	enum class purpose : uint32_t { USUAL_APPROVAL = 1, ORDER_FOR_CHOICE = 100, // and up to 100 more, one for each choice
		// Crime. 208 and 209 are harm and wary, and 213 friendship. The police ask CRIME_IDENTIFIED and draw from 214 to 217;
		// prison and riots take the numbers after that.
		CRIME = 200, CRIME_MINUTE = 201, RULE_TO_BREAK = 202, CRIME_TARGET = 203, CRIME_GO_AHEAD = 204, CRIME_NOTICED = 205,
		CRIME_REPORT = 206, CRIME_RECORD = 207, CRIME_HARM = 208, CRIME_WARY = 209, CRIME_IDENTIFIED = 210, CRIME_OUTCOME = 211,
		CRIME_SEEN = 212, FRIENDSHIP = 213, CASE_WITHDRAWN = 214, HOURS_HELD = 215, BREACH_NOTICED = 216, BREACH_FINED = 217,
		GUARD_CHOSEN = 218, OUTSIDER_AGE = 219, JOB_LOST = 220,
		FEAR_ABSENT = 300, FEAR_MASK = 301,
		// What each person is like, drawn once
		CRIME_BASELINE = 400, CRIME_WILLING = 401, CRIME_MINDS_APPROVAL = 402, CRIME_MINDS_HARDSHIP = 403, CRIME_NEAR = 404,
		CRIME_ARSON = 405,
		// Harm: who is struck, how, and for how long; and whether a wary person goes out after all
		CRIME_STRUCK = 406, CRIME_VIOLENCE = 407, CRIME_HURT_DAYS = 408, CRIME_BED = 409, CRIME_BED_DAYS = 410,
		CRIME_CAR_DAYS = 411, CRIME_SHUT_DAYS = 412, WARY_TRIP = 413, WARY_CLUB = 414,
		// Household money
		SAVINGS_AT_START = 500, JOB_FOUND = 501, CUT_BACK_TRIP = 502, CUT_BACK_CLUB = 503,
		// Benefits
		BENEFIT_CLAIMED = 504 };

	inline uint64_t scatter(uint64_t x) // splitmix64
	{
		x += 0x9E3779B97F4A7C15u;
		x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9u;
		x = (x ^ (x >> 27)) * 0x94D049BB133111EBu;
		return x ^ (x >> 31);
	}

	// The seed and one person together, for draws that are about someone else besides.
	inline uint32_t pair(uint32_t seed, uint32_t one) { return (uint32_t)scatter(((uint64_t)seed << 32) | one); }

	// From 0 up to but not including 1.
	inline double luck(uint32_t seed, uint32_t person, uint32_t day, uint32_t why)
	{
		uint64_t x = scatter(scatter(((uint64_t)seed << 32) | person) ^ (((uint64_t)day << 32) | why));
		return (double)(x >> 11) * 0x1.0p-53;
	}
}
