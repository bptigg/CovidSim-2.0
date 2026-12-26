#pragma once

// Keeps a record of what happens on public transport: who caught the disease there and where exactly, and what became of
// the trips people meant to make. It only watches: it changes nothing and draws nothing at random.
//
// Lines and stops are numbered as the scenario numbers them, and vehicles as Transport::vehicles() lists them. -1 is none.

#include <cstddef>
#include <cstdint>
#include <vector>

#include "Agent.h"

class RideRecord
{
public:
	struct infection
	{
		uint32_t minute = 0;  // since the run started
		uint32_t person = 0;
		int line = -1;        // the vehicle's, or at a stop the one they were waiting for; staff wait for none
		int stop = -1;        // or for a vehicle, the one it called at last
		int vehicle = -1;     // none for somebody at a stop
		bool staff = false;   // at work there, rather than a passenger
	};

	// A trip is one journey by public transport, changes and all, from choosing to go that way to the last stop of it.
	// Those not finished, lost or made by car are still going on.
	struct trips
	{
		size_t started = 0;
		size_t finished = 0;
		size_t went_by_car = 0;  // took a car instead, having meant to catch something
		size_t lost = 0;         // changed their mind, or died, before the last stop
		size_t lost_at_stop = 0; // and of those, the ones who were already waiting
		size_t left_behind = 0;  // times someone was left at the stop by a full vehicle; the same person may be, again and again
	};

	RideRecord() = default;
	RideRecord(size_t people, size_t lines, size_t stops);

	const std::vector<infection>& infections() const { return m_infections; }
	const std::vector<trips>& by_line() const { return m_by_line; } // the first line of the trip, or the full vehicle's
	const std::vector<trips>& by_stop() const { return m_by_stop; } // where the trip starts, or where they were left

	// For Transport to say what is happening. Places here are place numbers.
	void caught(const infection& one) { m_infections.push_back(one); }
	int going_to(size_t person) const { return m_people[person].to; } // NOWHERE if they are not on a trip
	void rides(size_t person, int to, int line, int stop, int last_stop); // starts a trip, or carries on with it after a change
	void set_down(size_t person, int stop);
	void finished(size_t person);
	void lost(size_t person, bool at_stop);
	void by_car(size_t person);
	void left_behind(int line, int stop);

private:
	struct traveller
	{
		int to = -1;
		int line = -1, stop = -1; // where the trip started
		int last_stop = -1;
	};
	std::vector<traveller> m_people;
	std::vector<infection> m_infections;
	std::vector<trips> m_by_line, m_by_stop;

	void count(const traveller& who, size_t trips::*what);
};
