#pragma once

// Carries out what the government orders, whoever the government is. It counts the cases that come to light, asks
// once a day what is to be done, shuts what is ordered shut, and answers for everyone what they may do. It also hands
// out the things there are never enough of: protective equipment for the hospital, and vaccine.
//
// A town with no government has none of these, and nothing here runs. What it draws at random comes from a generator of
// its own, so that a government that orders nothing leaves a run exactly as it would have been, and two governments on
// one seed watch the same epidemic until the day one of them does something different.

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "Agent.h"
#include "Government.h"
#include "ApprovalSettings.h"
#include "Places.h"
#include "Population.h"
#include "Random.h"
#include "Scenario.h"

class Approval;
class Behaviour;

// Which measure shuts this kind of place, or measure::COUNT if nothing does. Hospitals, supermarkets, stations and open
// spaces are never shut.
measure shut_by(building_type type);

// Everyone, by number, with those readiest to do as they are told first. That is not luck: it is the careful and the
// conscientious.
std::vector<uint32_t> most_willing_first(const Behaviour& behaviour, size_t people);

// Whether people wear a mask here when masks are ordered. Not at home, at a desk, in a primary school, or where they
// are eating and drinking.
bool masks_worn_in(const Places::building& place);

// The youngest were not asked to wear masks, and are not expected to unasked either.
bool old_enough_for_a_mask(uint32_t age);

// Where someone who is staying at home still goes, once a day: for the shopping or some air, as England was told in March 2020.
bool allowed_while_staying_in(building_type type, bool been_out_today);

// One thing that changed in what the government orders, for events.csv.
struct government_change
{
	uint32_t minute = 0;
	std::string what, from, to;
};

class Governance
{
public:
	Governance(const scenario& town, const Places& places, const population_plan& population, const Behaviour& behaviour,
		std::unique_ptr<Government> government, unsigned int seed);

	// Call once a minute, after people have moved and before anyone breathes on anyone.
	void pass_a_minute(uint32_t minute_count, Places& places, const std::vector<std::shared_ptr<Agent>>& agents);

	const orders& in_force() const { return m_orders; }
	// What the government is to be told that benefits came to. Say before pass_a_minute on the first minute of a day.
	void set_benefit_cost(double cost) { m_today.benefit_cost = cost; }
	// Every change of them since the run began: the level, each measure on or off, vaccination, and what is added to or
	// multiplies each benefit that is paid.
	const std::vector<government_change>& changes() const { return m_changes; }
	const situation& what_it_knows() const { return m_today; } // as it was told at the start of the day

	// What Behaviour asks. Shut doors are shut to everyone; the rest is up to whoever does as they are told.
	bool sent_home(size_t person, const Places::building& daily_place) const; // no work or school for them there today
	bool may_go_to(size_t person, building_type type, bool been_out_today) const; // on an outing of their own
	bool may_mix(size_t person) const;                                        // with other households, on purpose

	// Whose opinions decide who does as they are told, or nothing for the same people always. It must outlast this.
	void set_approval(const Approval* approval) { m_approval = approval; }
	// Whether this person keeps to this order when it is in force: as they think today, or as complies says if nobody's opinion counts.
	bool keeps_to(size_t person, measure rule) const;

	// Someone breaks a rule, and ignores it until told to stop: any mask comes off there and then. Where staying at home
	// and no mixing are both ordered, breaking the first breaks the second too. Whatever fear keeps them from is as before.
	void break_rule(Agent& agent, const Places& places, choice rule);
	void stop_breaking(size_t person) { m_people[person].broken = 0; }
	// Has them keep the rules again there and then, mask and all: the police have stopped them.
	void made_to_keep(Agent& agent, const Places& places) { stop_breaking(agent.number()); dress(agent, places); }
	bool breaking(size_t person) const { return m_people[person].broken != 0; }

	// Who does as they are told when approval is off.
	bool complies(size_t person) const { return m_people[person].complies; }
	bool vaccinated(size_t person) const { return m_people[person].dosed_on >= 0; }
	uint32_t doses_given() const { return m_doses_given; }
	double ppe_in_store() const { return m_ppe_sets; }
	uint32_t hospital_staff() const { return m_hospital_staff; }

private:
	struct subject
	{
		bool complies = true;
		bool key_worker = true;
		bool old_enough_for_a_mask = true;
		bool counted = false;  // this illness has been heard of, or missed, already
		bool has_ppe = false;  // a set of equipment, for the shift they are on
		uint8_t broken = 0;    // the rules they are breaking, one bit for each, as choice numbers them
		int dosed_on = -1;     // the day they were vaccinated
		bool immunised = false; // and it has had time to work
	};

	const Approval* m_approval = nullptr;
	government_settings m_settings;
	rng::stream m_luck;
	std::unique_ptr<Government> m_government;
	orders m_orders;
	std::vector<government_change> m_changes;
	bool m_vaccinating = false; // ordered, and there is a vaccine to give
	bool m_benefit_paid[benefit_settings::COUNT] = {}; // by this town: an order about any other comes to nothing
	void note_changes(uint32_t minute, const orders& before);
	situation m_today;
	double m_poll = 0; // anger at the latest poll, which has not come in yet
	std::vector<subject> m_people;
	std::vector<uint32_t> m_reports; // how many cases are reported on each day of the run

	bool m_something_worn = false; // by anyone, last minute
	double m_ppe_sets = 0;         // in store, for the whole town
	uint32_t m_hospital_staff = 0;
	int m_ppe_ordered_on = -1;

	std::vector<uint32_t> m_queue; // those still to be vaccinated or asked, first in line first
	double m_doses = 0;
	uint32_t m_doses_given = 0;

	void start_the_day(int day, Places& places, const std::vector<std::shared_ptr<Agent>>& agents);
	void take_stock(int day, const Places& places, const std::vector<std::shared_ptr<Agent>>& agents);
	void vaccinate(int day, const std::vector<std::shared_ptr<Agent>>& agents);
	void dress(Agent& agent, const Places& places);
};
