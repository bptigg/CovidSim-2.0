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
#include "Keyed.h"
#include "Money.h"
#include "Places.h"
#include "Population.h"
#include "Scenario.h"

// What harm came of crime on one day, and how things stood at the end of it.
struct harm_day
{
	double pay_lost = 0; // days' pay of one earner: taken, or not earned
	uint32_t newly_hurt = 0;
	uint32_t hurt = 0, in_a_bed = 0; // at the end of it
	uint32_t no_bed = 0;             // who found none that day
	uint32_t cars_gone = 0, places_shut = 0; // at the end of it
	uint32_t strained = 0, fallen_out = 0;   // friendships, at the end of it
	uint32_t wary = 0;                       // people, at the end of it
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

	// Hurts someone from this minute: off work for this many days, and needing a hospital bed for that many, either of
	// which may be none. Someone hurt again is better when the later of the two would have been.
	void injure(Agent& agent, uint32_t minute_count, uint32_t days_off, uint32_t bed_days);

	// Sets fire to a place from this minute. A car is gone for good. Anywhere else that shuts when burnt is shut for
	// this many days, everyone in it put out; homes, hospitals, stations and open spaces do not shut.
	void burn(size_t place, uint32_t minute_count, uint32_t days, Places& places, Cars& cars);

	// They work from now on at this place, on these hours.
	void give_job(size_t person, const job& one);

	// Whom crime had hurt, or burnt out of work, when their shift began on the day that ended. Good from midnight until the next.
	const std::vector<bool>& kept_from_work() const { return m_kept_yesterday; }
	// And how many of them went without pay for it, on the day of this minute.
	void paid(uint32_t minute_count, double days) { on(minute_count).pay_lost += days; }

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
	std::vector<person_plan> m_people;
	std::vector<std::vector<uint32_t>> m_living_in;  // who lives at each place
	std::vector<std::vector<uint32_t>> m_starting;   // the staff whose shift begins at each minute of the day
	std::vector<uint32_t> m_hurt_until, m_bed_until; // for each person
	std::vector<uint32_t> m_injured;                 // who is hurt now
	std::vector<std::pair<size_t, std::vector<uint32_t>>> m_unfound_hurt; // who was hurt by what is not yet found out
	std::vector<std::pair<size_t, uint32_t>> m_burnt; // the places shut by fire, and until when
	std::vector<bool> m_kept_today, m_kept_yesterday;
	std::vector<size_t> m_houses; // the place number of each house
	size_t m_no_bed_before = 0;

	harm_day& on(uint32_t minute_count);
	double between(uint32_t offender, uint32_t about, uint32_t day, keyed::purpose why, double from, double to) const; // days
};
