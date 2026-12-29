#pragma once

// The prison, off the map: permanent outsiders fill most of it, townspeople guard it, and both ways in and out are through
// a police station. See "Prison" in CovidSim/MODEL.md.
//
// Outsiders are not townspeople. They are numbered past the end of the town, are in no list of agents and on no square of
// the map, and are always inside the prison or a hospital unless dead. Nothing here draws from the town's dice.

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "Agent.h"
#include "Behaviour.h"
#include "Constants.h"
#include "Places.h"
#include "Police.h"
#include "Population.h"
#include "Scenario.h"

// How big a town's prison is: what the scenario says, and where it says nothing, 20 places, 16 outsiders and 5 guards for
// each full 600 people, and at least one lot.
struct prison_size
{
	uint32_t places = 0, outsiders = 0, staff = 0, start_infected = 0;
};
prison_size size_of_prison(const crime_settings& settings, uint32_t people, std::vector<std::string>* warnings = nullptr);

// Takes guards from the people who work in offices, aged 18 to 64, by keyed luck, and has them work at the police station
// nearest home, where they go in and out. Call straight after the town is planned. With no station there are none.
void hire_guards(population_plan& population, const Places& places, uint32_t many, uint32_t seed);

// The week is cut into 8-hour slots, counted from the first minute, and the guards take them strictly in turn, a fifth of
// them at a time. With fewer than five, the seats left over are empty.
bool guard_on_duty(uint32_t which, uint32_t guards, uint64_t slot);

// Whether this sentence costs them their job: one draw, when they are sentenced, and only for someone who has one.
bool loses_job(uint32_t seed, uint32_t person, uint32_t count, double chance);

// The days a sentence lasts, for offences settled together: the longest of them, run at the scenario's speed.
uint32_t days_inside(const crime_settings& settings, const std::vector<police_record>& offences);

// Where someone sentenced is: still in a police cell for want of a place, in the prison, or in a hospital bed. Who has a
// place in the prison is whoever has a bunk, in hospital or not.
enum class whereabouts : uint8_t { WAITING, INSIDE, HOSPITAL };
enum class sentence_end : uint8_t { SERVING, SERVED, EARLY, DIED };

struct prisoner
{
	uint32_t person = 0;
	size_t gate = 0;                 // the police station they went in by, and will come out at
	uint32_t since = 0, until = 0;   // minute counts
	whereabouts now = whereabouts::WAITING;
	bool lost_job = false;
	bool stranded = false;           // no grown-up was left at home with a child
	int bunk = NOWHERE;
	int freed = -1;                  // the minute count they got out, or died
	sentence_end how = sentence_end::SERVING;
	bool infectious_when_freed = false;
	bool refused = false; // already counted, for this spell of needing a bed
	bool hired_again = false; // they have found work since, so the job they lost is no longer missed
	person_plan job;      // what they did when sentenced, by which the shifts they miss are counted
};

// What happened on one day. The first three, and the outsiders' beds, are as they stood at the end of it.
struct prison_day
{
	uint32_t outsiders_inside = 0, townspeople_inside = 0, waiting = 0;
	uint32_t guard_minutes = 0, minutes_unguarded = 0;
	uint32_t caught_by_outsiders = 0, caught_by_guards = 0, caught_by_prisoners = 0; // inside
	uint32_t outsider_beds = 0;
	uint32_t turned_away = 0;                    // prisoners who needed a bed and found none
	uint32_t turned_away_outsider_in_bed = 0;    // anyone in the town turned away while an outsider had one
	uint32_t outsiders_dead = 0, townspeople_dead = 0;
	uint32_t sentenced = 0, released = 0, released_infectious = 0, released_early = 0, jobs_lost = 0, no_adult_at_home = 0;
	double pay_lost = 0;                         // days' pay
};

class Prison
{
public:
	// The place is the one that Places::add_prison made, and the guards those that hire_guards took on. The outsiders are
	// made and put in it, and each guard is given the hours of their first shift.
	// The plan, and the copy of it with homes as place numbers, are changed when somebody loses a job.
	Prison(const scenario& town, size_t place, Places& places, population_plan& population, std::vector<person_plan>& located,
		Behaviour& behaviour, Police& police, uint32_t seed);

	size_t place() const { return m_place; }
	const std::vector<std::shared_ptr<Agent>>& outsiders() const { return m_outsiders; }
	uint32_t start_infected() const { return m_size.start_infected; }
	const prison_size& size() const { return m_size; }
	const std::vector<std::string>& warnings() const { return m_warnings; }

	bool guard(size_t person) const { return m_guard_of[person] != NOWHERE; }
	size_t gate(size_t guard) const { return m_guards[(size_t)m_guard_of[guard]].gate; } // the police station they go in by

	// Everyone ever sentenced, in the order they were.
	const std::vector<prisoner>& sentences() const { return m_sentences; }
	bool holds(size_t person) const { return m_holding[person] != NOWHERE; } // sentenced and not yet out
	size_t waiting_at(size_t police_station) const; // those sentenced who are still in its cells
	// Sends someone whom the police are holding at that station, from now and for this many days: into the prison if it
	// has a place for them, and otherwise they wait where they are.
	void sentence(size_t person, size_t police_station, uint32_t count, uint32_t days, bool stranded, const police_view& view);

	// They have found work: no more pay is counted as lost to any job that a sentence has cost them.
	void give_job(size_t person)
	{
		for (prisoner& one : m_sentences) if (one.person == person) one.hired_again = true;
	}

	// The police need a cell at a station whose cells are full, and someone sentenced is waiting in one: whoever has a place
	// and the least time left goes home early, and the one there who has waited longest takes it.
	bool can_make_room(size_t police_station) const;
	void make_room(size_t police_station, uint32_t count, const police_view& view);

	// Call once a minute: whoever is inside as their shift starts loses that day's pay, and so, unless the scenario says
	// not, does whoever lost their job to it, for the rest of the run. Never twice for one day.
	void miss_shifts(const crime_moment& moment, const police_view& view);
	double pay_lost() const // in days' pay
	{
		double sum = 0;
		for (const prison_day& one : m_days) sum += one.pay_lost;
		return sum;
	}

	// Call once a minute, before anyone moves: the dead are taken away, whoever has served their time is let out, any
	// guard whose shift has ended is given the hours of their next, and free places are filled from those waiting.
	void start_the_minute(uint32_t minute_count, const police_view& view, Police& police);
	// Call once a minute, after everyone has moved.
	void count_the_minute(uint32_t count, const std::vector<std::shared_ptr<Agent>>& agents, const Behaviour& behaviour);
	const std::vector<prison_day>& days() const { return m_days; }
	uint32_t guard_minutes() const { return total(&prison_day::guard_minutes); }         // spent inside on duty, all guards together
	uint32_t minutes_unguarded() const { return total(&prison_day::minutes_unguarded); } // with nobody on duty inside
	// Call once a minute: whoever needs a bed, outsider or sentenced, goes to the nearest hospital with one free, and back
	// once they do not.
	void see_to_beds(const police_view& view, uint32_t count, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day);

	// Call once a minute, with whoever has just caught it: those who did so inside are counted.
	void note_infections(uint32_t count, const std::vector<Agent*>& caught);
	uint32_t caught_by_outsiders() const { return total(&prison_day::caught_by_outsiders); }
	uint32_t caught_by_guards() const { return total(&prison_day::caught_by_guards); }
	uint32_t caught_by_prisoners() const { return total(&prison_day::caught_by_prisoners); }

	uint32_t turned_away() const { return total(&prison_day::turned_away); } // times a prisoner needed a bed and there was none

private:
	std::vector<prisoner> m_sentences;
	std::vector<int> m_holding; // for each person, the sentence they are serving, or NOWHERE
	population_plan* m_population;
	std::vector<person_plan>* m_located;
	Police* m_police;
	std::vector<uint32_t> m_paid_to; // for each person, the day after the last that they lost pay for
	std::vector<prison_day> m_days;
	std::vector<bool> m_counted_dead; // of the outsiders
	size_t m_no_bed_seen = 0;         // of Behaviour's list of those who went without
	prison_day& on(uint32_t count);
	uint32_t total(uint32_t prison_day::* what) const
	{
		uint32_t sum = 0;
		for (const prison_day& one : m_days) sum += one.*what;
		return sum;
	}
	bool m_pay_after;
	uint32_t m_seed;
	double m_job_lost;
	uint32_t m_cells; // that the bunks are dealt round

	struct officer_inside
	{
		uint32_t person;
		size_t gate;
		uint64_t slot; // the one they are in or are due for next
	};
	std::vector<officer_inside> m_guards; // in the order they take turns
	std::vector<int> m_guard_of;          // for each person, their place in that, or NOWHERE

	void give_shift(uint32_t which, uint64_t after, Behaviour& behaviour, Police& police); // the first from that slot on

	int nearest_hospital(const Places& places, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day) const; // with a bed free, or NOWHERE
	int free_bunk() const; // the lowest that no townsperson has, or NOWHERE
	void admit(prisoner& one, const police_view& view); // if there is a place
	void end(prisoner& one, uint32_t count, sentence_end how, const police_view& view);

	size_t m_place;
	prison_size m_size;
	std::vector<std::string> m_warnings;
	std::vector<std::shared_ptr<Agent>> m_outsiders;
	std::vector<bool> m_refused; // already counted, for this spell of needing a bed
};
