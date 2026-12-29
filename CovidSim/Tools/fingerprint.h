#pragma once

// One number for everything about everyone, to tell whether two runs are the same run. It is only worth comparing between
// programs built by the same compiler with the same options.

#include <bit>
#include <cstdint>
#include <string>

#include "Random.h"
#include "Simulation.h"

class fingerprint
{
	uint64_t m_hash = 14695981039346656037u; // FNV-1a, a whole number at a time

public:
	void add(uint64_t part) { m_hash = (m_hash ^ part) * 1099511628211u; }
	void add_real(double part) { add(std::bit_cast<uint64_t>(part)); }
	uint64_t value() const { return m_hash; }

	void add_everyone(const Simulation& simulation)
	{
		for (size_t i = 0; i < simulation.agents.size(); i++)
		{
			const Agent& agent = *simulation.agents[i];
			auto [x, y] = agent.get_location();
			for (uint64_t part : { (uint64_t)x, (uint64_t)y, (uint64_t)(int64_t)agent.get_inside(), (uint64_t)agent.working_here(),
				(uint64_t)agent.get_infection_state(), (uint64_t)agent.get_task_state(), (uint64_t)agent.needs_care(),
				(uint64_t)agent.ready_for_care(), (uint64_t)agent.in_hospital(), (uint64_t)agent.had_care(), (uint64_t)agent.keeping_apart(),
				(uint64_t)simulation.behaviour.friends_of(i).size() }) add(part);
			const person_needs& needs = simulation.behaviour.needs(i);
			for (double part : { agent.gives_off(), agent.takes_in(), agent.falls_ill(), //masks and the vaccine show here
				needs.tiredness, needs.hunger, needs.company, needs.supplies }) add_real(part);
		}
		for (const Places::building& place : simulation.places.all())
		{
			if (place.is_a_prison()) continue; //who is in it from outside the town is not part of the town
			for (uint64_t part : { (uint64_t)place.x, (uint64_t)place.y, (uint64_t)place.inside.size(), (uint64_t)place.staff_inside, (uint64_t)place.ordered_shut }) add(part);
		}
	}

	//Draws one more number, so that a run which drew one more or one fewer is caught even if nothing has come of it yet.
	//Only at the end: it changes whatever comes after.
	void add_next_draw() { add_real(rng::Luck()); }
};

// One digit for each measure, in the order they are listed, or a dash for a town with no government. Two runs that match
// while nothing was ordered prove little.
inline std::string orders_in_force(const Simulation& simulation)
{
	if (simulation.governance == nullptr) return "-";
	std::string digits;
	for (bool on : simulation.governance->in_force().in_force) digits += on ? '1' : '0';
	return digits;
}
