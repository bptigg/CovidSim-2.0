#pragma once

// Luck that is looked up rather than drawn. The same seed, person, day and purpose always give the same number, whatever
// else has been drawn and in whatever order, so nothing here can change anybody else's luck. It is whole-number sums all
// the way, and so the same on every computer, unlike the draws in Random.h.

#include <cstdint>

namespace keyed
{
	// What the number is for. Never renumber these, or the same seed gives another run.
	enum class purpose : uint32_t { USUAL_APPROVAL = 1, ORDER_FOR_CHOICE = 100, // and up to 100 more, one for each choice
		// Crime. 208 to 211 are kept for harm, wary, identified and outcome, and 213 for friendship. Police, prison and riots
		// take the numbers after that.
		CRIME = 200, CRIME_MINUTE = 201, RULE_TO_BREAK = 202, CRIME_TARGET = 203, CRIME_GO_AHEAD = 204, CRIME_NOTICED = 205,
		CRIME_REPORT = 206, CRIME_RECORD = 207, CRIME_SEEN = 212,
		FEAR_ABSENT = 300, FEAR_MASK = 301,
		// What each person is like, drawn once
		CRIME_BASELINE = 400, CRIME_WILLING = 401, CRIME_MINDS_APPROVAL = 402, CRIME_MINDS_HARDSHIP = 403, CRIME_NEAR = 404,
		CRIME_ARSON = 405 };

	inline uint64_t scatter(uint64_t x) // splitmix64
	{
		x += 0x9E3779B97F4A7C15u;
		x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9u;
		x = (x ^ (x >> 27)) * 0x94D049BB133111EBu;
		return x ^ (x >> 31);
	}

	// From 0 up to but not including 1.
	inline double luck(uint32_t seed, uint32_t person, uint32_t day, uint32_t why)
	{
		uint64_t x = scatter(scatter(((uint64_t)seed << 32) | person) ^ (((uint64_t)day << 32) | why));
		return (double)(x >> 11) * 0x1.0p-53;
	}
}
