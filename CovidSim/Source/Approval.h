#pragma once

// What each person thinks of the government, how frightened they are, and which rules they would keep to because of it.
// Worked out once a day at midnight, about the day that has just ended, before the government speaks. A town with no
// government has this too: people there can still be frightened.
//
// Governance and Behaviour read it, to decide who keeps to the orders and who is too frightened to go out or mix without
// them. Governance also asks it who takes the vaccine when it is their turn. Fear can also keep someone off work or school,
// or put a mask on them. With every strength, mix, fear_absent and fear_mask at 0 nobody does anything differently.

#include <array>
#include <cstdint>
#include <vector>

#include "Agent.h"
#include "Government.h"
#include "Scenario.h"

class Behaviour;

// Whether anyone can see that this person is ill. Everyone infectious, for now: the place to change when some cases have
// no symptoms.
inline bool visibly_ill(const Agent& agent) { return agent.get_infection_state() == Agent::infection_state::INFECTED; }

// What happened in the town on the day that ended.
struct town_news
{
	double visibly_ill = 0; // share of the people there were at the start
	double no_bed = 0;      // of those who needed a hospital bed, the share who found none
	bool governed = false;  // whether there is a government to blame or thank
	double reported = 0;    // cases it said there were in the last week, as a share of the people there were at the start
	double stayed_off = 0;  // how many people fear kept off work or school
	double masked_unasked = 0; // and how many it put a mask on who were not wearing one because they were told to
};

// And to one person.
struct person_news
{
	bool dead = false;
	bool kept_away = false;         // their work or school was shut to them, on a day they would have gone
	bool someone_close_ill = false; // someone they live with or know
	bool no_bed_close = false;      // they or someone close needed a hospital bed and there was none
	double pay_lost = 0, pay_covered = 0; // by their household: see Money
};

// The town in one line, for the record. The dead are left out.
struct approval_summary
{
	double approval = 0, fear = 0;
	std::array<double, approval_settings::PARTS> parts{};
	std::array<double, approval_settings::CHOICES> follow{}, unasked{}; // share who would, if it were ordered; and if it were not
	double most_afraid = 0; // share whose fear is at its most
	double at_an_end = 0;   // share of everybody's parts that are at 0 or at 1
	town_news news;
};

class Approval
{
public:
	Approval(const scenario& town, const Behaviour& behaviour, unsigned int seed);

	// Call once a day from day 0, on which nothing has happened yet, with the orders that were in force the day before.
	void start_the_day(int day, const orders& yesterday, const town_news& town, const std::vector<person_news>& news);

	// Something else that changes what one person thinks, from the next morning on.
	void nudge(size_t person, approval_part part, double amount) { m_people[person].pending[(size_t)part] += amount; }

	int day() const { return m_day; }
	double of(size_t person) const; // the plain average of the five parts
	double part(size_t person, approval_part which) const { return m_people[person].now[(size_t)which]; }
	double usual(size_t person) const { return m_people[person].usual; }
	double fear(size_t person) const { return m_people[person].fear; }

	bool follows(size_t person, choice what) const { return (m_people[person].follows >> (int)what & 1) != 0; }  // if it is ordered or offered
	bool unasked(size_t person, choice what) const { return (m_people[person].unasked >> (int)what & 1) != 0; }  // with nobody asking, out of fear
	// What fear alone makes them do, whatever the orders are. Whoever stays in keeps apart from other households too.
	bool stays_in_unasked(size_t person) const { return unasked(person, choice::STAY_AT_HOME); }
	bool keeps_apart_unasked(size_t person) const { return unasked(person, choice::NO_MIXING) || stays_in_unasked(person); }

	// Whether fear keeps this person off work or school for the shift or lessons that begin on this day. Looked up and not
	// drawn, so asking changes nobody else's luck.
	bool stays_off(size_t person, int day) const;

	// Whether fear puts a mask on this person today, without anyone telling them.
	bool masks_unasked(size_t person) const { return m_people[person].masks_unasked; }
	bool anyone_masks_unasked() const { return m_anyone_masks_unasked; }

	approval_summary summary() const;

private:
	static const size_t PARTS = approval_settings::PARTS;
	static const size_t CHOICES = approval_settings::CHOICES;

	struct opinion
	{
		std::array<double, PARTS> now{}, pending{};
		double usual = 0.5;
		double fear = 0;      // how much more frightened than usual
		double days_lost = 0; // lately, as a share of days
		std::array<uint32_t, CHOICES> place{}; // in line for each choice, the most willing first
		uint8_t follows = 0, unasked = 0;      // one bit for each choice, worked out once a day
		bool masks_unasked = false;            // drawn once a day too
		bool dead = false;
	};

	approval_settings m_settings;
	uint32_t m_seed;
	std::vector<opinion> m_people;
	std::array<double, CHOICES> m_ordinarily{}; // how many follow each when everyone thinks what they usually do
	int m_day = 0;
	bool m_anyone_masks_unasked = false;
	town_news m_news;
	std::vector<double> m_seen; // the share visibly ill, for each day so far

	orders m_orders; // on the last day that was judged
	std::array<int, government_settings::MEASURES> m_changed_on{}; // the day each measure last came in or went, or -1
	int m_last_change = 0; // of any of them; the start of the run counts as one

	void make_up_their_minds();
};
