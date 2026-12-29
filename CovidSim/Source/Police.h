#pragma once

// What the police do about recorded crime. Each offence written down, but for breaking a rule, becomes a case, which an
// officer screens and then works on until there is somebody to arrest or it is closed. The police never see who really did
// anything: they have the record, and what Crime answers when asked about it. See "Police" in CovidSim/MODEL.md.
//
// No draw is made from the town's dice, so police who only look change nothing that anyone does.

#include <algorithm>
#include <cstdint>
#include <memory>
#include <vector>

#include "Agent.h"
#include "Approval.h"
#include "Behaviour.h"
#include "Cars.h"
#include "Crime.h"
#include "Enviroment.h"
#include "Governance.h"
#include "Money.h"
#include "Places.h"
#include "Population.h"
#include "Scenario.h"

// What the police are told to do. With no government they spend half their duty time on crime, take violence first and fine
// nobody for breaking rules, whatever the scenario says.
struct police_plan
{
	double level = 0.5;
	bool first[crime_settings::DRAWN] = {};
	bool rule_fines = false;
};
police_plan plan_for(const crime_settings& settings, bool governed);

enum class case_stage : uint8_t { NEW, SCREENED, TO_ARREST, HELD, CLOSED };
enum class case_end : uint8_t { OPEN, NOTHING_TO_GO_ON, WITHDRAWN, NOT_IDENTIFIED, NOT_CAUGHT, SUSPECT_DIED, OUT_OF_TIME,
	NO_ACTION, FINE, PRISON };
const char* name_of(case_stage stage);
const char* name_of(case_end end);

// Burglary, arson and an assault that injured, which can mean prison the first time.
bool serious(const police_record& record);

// What becomes of whoever is held, from one draw. Prison is at the bottom of it, so changing that share never changes who
// is let off.
case_end how_it_ends(double luck, double punished, double prison, bool serious, bool repeat);

struct police_case
{
	police_record record; // with the suspect filled in once the police have one
	case_stage stage = case_stage::NEW;
	case_end end = case_end::OPEN;
	uint32_t touched = 0, ended = 0; // minute counts: when it was last worked, and when it closed
	double done = 0;                 // of the minutes this stage takes
	int officer = NOWHERE;           // the person working it
	double minutes = 0;              // of officers' duty spent on it
	int arrested = -1, let_go = -1;  // minute counts
};

struct officer
{
	uint32_t person = 0;
	size_t police_station = 0;
	int on_case = NOWHERE;   // its place in cases()
	uint32_t busy_until = 0; // a minute count: seeing to a breach of the rules
	double owed = 0;         // minutes of casework due: up as they screen, down as they do casework
	bool counted = false;    // whether this job was chosen with both kinds waiting, and so moves what is owed
};

struct detainee
{
	uint32_t person = 0;
	size_t police_station = 0;
	uint32_t since = 0, until = 0; // minute counts
	bool infectious = false;       // at some time while held
};

// What happened on one day.
struct police_day
{
	uint32_t taken_on = 0;
	uint32_t open = 0; // at the end of it
	double officer_hours = 0, hours_working = 0;
	uint32_t minutes_bound = 0;  // a case that could be worked waited, with officers on duty and none free
	uint32_t days_waiting = 0;   // 1 if any case that could be worked had no officer at some minute
	uint32_t nothing_to_go_on = 0, withdrawn = 0, not_identified = 0, not_caught = 0, suspect_died = 0, out_of_time = 0;
	uint32_t arrests = 0, held = 0; // held: at the end of it
	uint32_t no_action = 0, fined = 0, prison = 0; // cases, by how they ended
	double pay_lost = 0;                           // days' pay missed by those held
	uint32_t rules_noticed = 0, rules_fined = 0;   // breaches of infection rules; those noticed and not fined were warned
	double hours_with_no_officer = 0;              // hours that someone was held with no officer on duty there, added up
	uint32_t held_infectious = 0;                  // people, counted the day it is first true of each holding
	uint32_t caught_in_station = 0;                // infections caught in a police station, officers' among them
	uint32_t no_adult_at_home = 0;                 // arrests that left a child's home with no grown-up up and about
};

class Prison;

// The town, which arrests change.
struct police_view
{
	Places& places;
	Enviroment& world;
	const Cars& cars;
	Behaviour& behaviour;
	const std::vector<std::shared_ptr<Agent>>& agents;
	Money* money = nullptr;             // where fines and missed pay go
	Approval* approval = nullptr;       // if asked for
	Governance* governance = nullptr;   // whose rules are being broken
	Prison* prison = nullptr;           // where some are sent; with none they are let go
};

// Whether being kept away this minute costs this person a day's pay: it is the minute their shift starts, whatever the
// job, and they are neither hurt, which Harm counts, nor sent home by the government or a damaged workplace. With budgets
// those two make no difference: nobody locked up is paid.
bool misses_a_shift(const person_plan& plan, size_t person, const crime_moment& moment, const police_view& view);

class Police
{
public:
	Police(const scenario& town, const Places& places, const population_plan& population, bool governed, unsigned int seed);

	// Takes on whatever has been written down by this minute count.
	void take_on(uint32_t count, const Crime& crime);

	// Call once a minute, before anyone moves: whoever's time is up, has died or needs a bed is let go.
	void end_what_is_over(uint32_t count, const Crime& crime, const police_view& view);

	// Call once a minute, straight after the cars have been run and before anyone moves, so that nobody about to drive off is
	// taken: officers choose their jobs, make their arrests and do a minute of work.
	void work(const crime_moment& moment, const Crime& crime, const police_view& view);

	// Indoors, though not in anything that moves, a bus stop or a hospital; not at work, waiting for a lift or needing a
	// bed; and not held already.
	bool can_be_arrested(size_t person, const police_view& view) const;
	// The nearest station with a cell free, if there is one.
	std::optional<size_t> station_for(size_t person, const police_view& view) const;
	// Takes them there and holds them. Only for someone who can be arrested and has a station to go to.
	void arrest(size_t person, uint32_t count, const police_view& view);

	// Call once a minute, after what was done this minute has taken effect: a free officer may notice a rule being broken.
	void catch_breaches(const crime_moment& moment, const Crime& crime, const police_view& view);

	// Call once a minute, with whoever has just caught it.
	void note_infections(const std::vector<Agent*>& caught, uint32_t count, const police_view& view);

	// Gives someone other hours in the police's own copy of the plan, by which missed shifts are counted.
	void set_shift(size_t person, uint32_t starts, uint32_t ends, uint8_t rest_days)
	{
		m_people[person].shift_starts = starts;
		m_people[person].shift_ends = ends;
		m_people[person].rest_days = rest_days;
	}

	void lose_job(size_t person) { m_people[person].staff = false; m_people[person].daily_place = NOWHERE; }
	// And another job, which makes an officer of them if it is at a police station.
	void give_job(size_t person, const job& one, bool at_a_station);

	const std::vector<police_case>& cases() const { return m_cases; }
	const std::vector<officer>& officers() const { return m_officers; }
	const std::vector<detainee>& held() const { return m_held; }
	const std::vector<police_day>& days() const { return m_days; }
	const police_plan& plan() const { return m_plan; }
	bool ever_bound() const { return m_ever_bound; } // whether a case ever waited for want of a free officer

	// How much police time there is for each resident, 1 being two officers at half their time for 600 people, and what
	// that leaves of the push to offend. Both are settled at the start, from the officers' rota.
	double deterrence_strength() const { return m_strength; }
	double deterrence() const { return 1 - std::min(1.0, m_settings.deterrence * m_strength); }
	double officer_hours_a_week() const { return m_hours_a_week; }

private:
	crime_settings m_settings;
	police_plan m_plan;
	uint32_t m_seed;
	std::vector<police_case> m_cases; // one for each record taken on, in the order they were reported
	std::vector<size_t> m_open;       // those not closed
	std::vector<officer> m_officers;  // in person order
	std::vector<size_t> m_stations;   // place numbers
	std::vector<person_plan> m_people;
	std::vector<bool> m_fined_before; // or given prison, for a crime: what makes the next one a repeat
	std::vector<detainee> m_held;
	std::vector<police_day> m_days;
	size_t m_taken = 0; // records looked at
	bool m_ever_bound = false;
	double m_hours_a_week = 0, m_strength = 0;

	police_day& on(uint32_t count);
	bool on_duty(const officer& one, const crime_moment& moment, const police_view& view) const;
	bool can_be_worked(const police_case& one, const police_view& view) const;
	int choose(officer& who, const police_view& view) const; // the case that this free officer takes, or NOWHERE
	void release(size_t which, uint32_t count, const police_view& view); // the one so far down those held
	void miss_shifts(const crime_moment& moment, const police_view& view);
	void count_those_held(const crime_moment& moment, const police_view& view);
	bool leaves_no_adult(size_t person, const police_view& view) const;
	void a_minute_of(officer& one, uint32_t count, const Crime& crime);
	void close(size_t which, case_end end, uint32_t count);
	void free_the_officer(police_case& one);
};
