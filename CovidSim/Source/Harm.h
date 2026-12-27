#pragma once

// What offences do to the town. Crime only looks, and leaves a short list of news each minute; this reads the news and is
// the only thing about crime that changes anything. A town has one only if offences happen and one of the switches that
// let them do something is on. See "Crime" in CovidSim/MODEL.md.

#include <cstdint>
#include <memory>
#include <vector>

#include "Agent.h"
#include "Approval.h"
#include "Behaviour.h"
#include "Cars.h"
#include "Crime.h"
#include "Governance.h"
#include "Money.h"
#include "Places.h"
#include "Population.h"
#include "Scenario.h"

// What harm came of crime on one day, and how things stood at the end of it.
struct harm_day
{
	uint32_t breaches = 0;
	uint32_t caught = 0, caught_in_breach = 0; // infections, and those while a breach was going on
};

class Harm
{
public:
	// The last is how many squares apart two people out of doors can be and one catch it from the other.
	Harm(const crime_settings& crime, const population_plan& population, unsigned int seed, int outdoor_squares);

	// Call once a minute, before anyone moves.
	void end_what_is_over(uint32_t minute_count, Places& places, Cars& cars, Behaviour& behaviour, Governance* governance,
		const std::vector<std::shared_ptr<Agent>>& agents);

	// Call once a minute, after Crime has looked and before anyone breathes on anyone.
	void happen(const Crime& crime, uint32_t minute_count, Places& places, Cars& cars, Behaviour& behaviour, Governance* governance,
		Approval* approval, Money* money, const std::vector<std::shared_ptr<Agent>>& agents);

	// Has this person break a rule now, and until midnight.
	void break_rule(Agent& agent, choice rule, uint32_t minute_count, const Places& places, Governance& governance);

	// And after, with whoever has just caught it. A breach counts if theirs, or that of someone infectious who was with them.
	// It is not to say that the breach caused it.
	void note_infections(uint32_t minute_count, const std::vector<Agent*>& caught, const Governance* governance,
		const std::vector<std::shared_ptr<Agent>>& agents);

	const std::vector<harm_day>& days() const { return m_days; }

private:
	crime_settings m_settings;
	uint32_t m_seed;
	int m_outdoor_squares;
	std::vector<uint32_t> m_breaking; // who has broken a rule since midnight
	std::vector<harm_day> m_days;

	harm_day& on(uint32_t minute_count);
};
