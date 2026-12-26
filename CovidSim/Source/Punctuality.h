#pragma once

// Keeps a record of who gets to where they are expected on time, and why the rest do not. It only watches: it changes
// nothing and draws nothing at random.
//
// Lateness is put down to one of two things: what people chose to do, or how the journey went. Each person is held
// against a clear-headed estimate of the journey, made from where they were when they set off. Whoever set off too late
// for that has themselves to blame, unless they had reckoned it up and got it wrong.

#include <array>
#include <cstdint>
#include <vector>

#include "Agent.h"
#include "Behaviour.h"
#include "Places.h"
#include "Population.h"
#include "Travel.h"

const int CALLED_LATE_AFTER = 5; // minutes

class Punctuality
{
public:
	// What came of the journeys people made to be somewhere at a set time. Whoever was there already, or was ill when
	// they should have been leaving, is not in it.
	struct tally
	{
		size_t journeys = 0;
		size_t late = 0;            // by more than five minutes, or never there at all
		size_t stayed_on = 0;       // of those: they were still out, or at work, when they should have been on their way
		size_t left_late = 0;       //           they were at home, and set off late
		size_t misjudged = 0;       //           they left when they thought they should, or in good time, and it took longer
		size_t never_there = 0;     // and of the late, however they are counted above: gave up, or never got in reach
		size_t left_in_time = 0;    // when a clear-headed estimate said to
		size_t left_in_time_and_late = 0;
		double minutes_late = 0;    // added up over those who got there; being early counts as nothing
		double minutes_early = 0;   // and the same for being early

		tally& operator+=(const tally& other);
		size_t got_there() const { return journeys - never_there; }
	};

	Punctuality() = default;
	explicit Punctuality(const population_plan& population);

	// Call once a minute for each person, when they have decided where to be and before they move.
	void watch(size_t person, uint32_t minute_count, const appointment& expected, const Agent& agent, const Places& places,
		const Travel& travel);

	// Everything so far for one kind of appointment, or for all of them. Journeys not yet over are left out.
	const tally& of(appointment::what kind) const { return m_tallies[(size_t)kind]; }
	tally altogether() const;

private:
	struct traveller
	{
		appointment to;
		int set_off = 0;       // the minute count
		int last_wanted = 0;   // and the last one at which they still meant to go
		double estimate = 0;   // clear-headed, when they set off
		int home = NOWHERE;
		bool from_home = true;
		bool over = true;      // nothing more to see: they are there, or it does not count
	};
	std::vector<traveller> m_people;
	std::array<tally, (size_t)appointment::what::COUNT> m_tallies{};

	void finish(traveller& who, int arrived); // or a negative number for never
};
