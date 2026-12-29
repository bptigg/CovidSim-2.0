#pragma once

// How each person decides where to be. Work, school and sleep come first, and around them people go out when they feel
// like it: how much depends on what they are like, what they want at that moment, the time, the day and the weather.
//
// The numbers behind the decisions are assumptions. They are gathered at the top of Behaviour.cpp so that they can be
// changed in one place, and so that a trained network can later be put in their stead and the two compared.

#include <cstdint>
#include <map>
#include <set>
#include <utility>
#include <vector>

#include "Agent.h"
#include "Jobs.h"
#include "Keyed.h"
#include "Places.h"
#include "Population.h"
#include "Scenario.h"

// What a person is like. Each runs from 0 to 1 and hardly changes.
struct person_traits
{
	double sociability = 0.5;        // how much they want other people about
	double caution = 0.5;            // how carefully they behave when ill
	double conscientiousness = 0.5;  // how reliably they turn up to things
	double routine = 0.5;            // how much they like staying in and doing the same thing
};

// What a person wants at the moment. Each runs from 0 for not at all to 1 for very much.
struct person_needs
{
	double tiredness = 0.3;
	double hunger = 0.3;
	double company = 0.3;
	double supplies = 0.3; // the shopping
};

class Approval;
class Governance;
class Routes;
class Travel;

// Somewhere a person is expected at a set time, and is on the way to or already at.
struct appointment
{
	enum class what : uint8_t { NOTHING, WORK, SCHOOL, CLUB, MEET_UP, COUNT };

	what kind = what::NOTHING;
	int where = NOWHERE;
	int due = 0;             // the minute count they are expected at
	double reckoned = -1;    // how long they thought it would take to get there, or less than nothing if they never thought
	bool excused = false;    // they were too ill to come at the time, so nobody would call them late

	bool same_as(const appointment& other) const { return kind == other.kind && where == other.where && due == other.due; }
};

class Behaviour
{
public:
	Behaviour() = default;
	Behaviour(const scenario& town, const Places& places, const population_plan& population, const Routes& routes); // which must outlast it

	const person_traits& traits(size_t person) const { return m_people[person].traits; }
	const person_needs& needs(size_t person) const { return m_people[person].needs; }

	// For experiments: makes everyone equally careful about going out while ill.
	void set_caution_for_everyone(double caution);

	// Whose orders people follow, or nothing for nobody's. It must outlast this.
	void set_governance(const Governance* governance) { m_governance = governance; }

	// Whose fear keeps them in or apart without being told, or nothing for nobody's. It must outlast this.
	void set_approval(const Approval* approval) { m_approval = approval; }

	// How people reckon how long it takes to get anywhere. It must outlast this, and has to be set before anyone moves.
	void set_travel(const Travel* travel) { m_travel = travel; }

	// What this person is expected at, if that is where they are going or where they are.
	const appointment& expected_at(size_t person) const { return m_people[person].expected; }

	// Whether this person is free to meet people from other households on purpose: calling on a friend, going to a
	// club, sharing a car, or anything else arranged between them. Always, with no government; otherwise as they are told, if they
	// are the sort to do as they are told. Fear can keep them apart with or without one.
	bool may_meet(size_t person) const;

	// Whether they would go to this kind of place on an outing of their own, by their orders and by their fear.
	bool may_go_to(size_t person, building_type type, bool been_out_today) const;
	// No work or school for them there today: it is damaged, or the government has sent them home.
	bool shut_out(size_t person, const Places::building& daily_place) const;

	// Where this person should be now, as a place number, or NOWHERE if they have nowhere to be.
	int where_to_be(size_t person, uint32_t minute_count, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day,
		double weather, const Places& places, const Agent& agent);

	// Whether this person is on duty at this place at this moment, rather than visiting it.
	//Whether someone part way through an outing stays where they are, thinks better of it and goes home early, or
	//puts off going home a while longer.
	bool staying_on(size_t person, uint32_t minute_count, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day,
		double weather, const Places& places, bool feels_ill);
	//An arrangement between people to be in the same place at the same time: a club that meets every week, or
	//friends agreeing to meet this evening. Meetings are how people come together on purpose, rather than by
	//happening to pick the same pub, and they are what a disease travels along.
	struct meeting
	{
		int where = NOWHERE;       // the place they meet at
		uint16_t starts = 0;       // minutes after midnight
		uint16_t lasts = 120;
		uint8_t on_days = 0;       // one bit per day, Monday first
		bool regular = true;       // a standing arrangement, or a one-off
		int day_arranged = -1;     // for a one-off, the day it is for
		std::vector<uint32_t> who;
	};

	const std::vector<meeting>& meetings() const { return m_meetings; }

	//What friends have arranged between themselves and have not finished with, by a number that is never used twice.
	//Whoever suggested it comes first in who. Meetups.cpp looks after these.
	const std::map<uint32_t, meeting>& meet_ups() const { return m_meet_ups; }

	//Who someone knows. Friends live in other households, so that visiting one means two households meeting, which
	//is how a disease gets from one home to another. People sharing a house with strangers are the exception.
	const std::vector<uint32_t>& friends_of(size_t person) const { return m_people[person].friends; }

	// How close two friends are, from 1, as they start, to 0, when they have fallen out for good. Only crime between
	// friends ever lowers it, both ways alike.
	double strength(size_t one, size_t other) const;
	void strain(size_t one, size_t other, double lost);
	void mend_friendships(double a_day); // call once a day
	bool fallen_out(size_t one, size_t other) const { return strength(one, other) <= 0; }
	// Whether they feel like seeing one another this minute: always at full strength, and by luck in proportion below.
	bool still_keen(size_t one, size_t other, uint32_t minute_count) const;
	void seed_friendships(unsigned int seed) { m_seed = seed; }

	// Whoever is wary, after being a victim, makes only this share of their optional trips until that minute count.
	// Work, school and the shopping are not optional.
	void set_wary_trips(double share) { m_wary_trips = share; }
	void make_wary(size_t person, uint32_t until) { m_people[person].wary_until = std::max(m_people[person].wary_until, until); }
	bool wary(size_t person, uint32_t minute_count) const { return minute_count < m_people[person].wary_until; }
	// Whoever is short of money thinks better of this share of the outings that cost something. See Money.
	void set_cut_back(size_t person, double chance) { m_people[person].cut_back = chance; }
	// How often anyone has, since this was last asked.
	uint32_t take_outings_cut() { return std::exchange(m_outings_cut, 0u); }
	size_t strained_friendships() const; // and not yet fallen out
	size_t fallen_friendships() const;
	bool house_shared(int house) const { return house >= 0 && m_house_shares.count(house) > 0; }
	bool working_now(size_t person, int place, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day) const;

	// They work here from now on, on these hours, and whatever they had set off for is forgotten.
	void give_job(size_t person, const job& one);
	// Gives someone other hours, at the same place, and other days off: one bit per day, Monday first.
	void set_shift(size_t person, uint32_t starts, uint32_t ends, uint8_t rest_days);
	// They work nowhere from now on: nobody hires anyone.
	void lose_job(size_t person) { m_people[person].plan.staff = false; m_people[person].plan.daily_place = NOWHERE; }

	//Forgets what friends arranged once it is over, so that a long run does not fill up with old evenings. Called once
	//a minute, and has a look round once an hour.
	void clear_away_meet_ups(uint32_t minute_count);

	// Someone the police are holding stays in the station, and drops whatever they had on: they work, visit, meet and
	// offend nowhere until let go.
	void hold(size_t person, size_t police_station);
	void let_go(size_t person) { m_people[person].held_at = NOWHERE; }
	bool held(size_t person) const { return m_people[person].held_at != NOWHERE; }

	// They could not get in, so they will think again.
	void give_up(size_t person);

	// They are at the door and were not let in, because it is not open or because it is full. Someone early for their
	// friends waits; anyone else gives up.
	void turned_away(size_t person, uint32_t minute_count, bool not_open);

	// Everyone who needed a hospital bed when there was none free in the town, once for each illness, and when it first
	// happened. A bed they walked past in a hospital with nobody on duty is a free one.
	struct went_without { uint32_t minute = 0; uint32_t person = 0; };
	const std::vector<went_without>& no_bed() const { return m_no_bed; }
	// And those hurt by crime who found none, listed apart: it is not the epidemic that left them without.
	const std::vector<went_without>& no_injury_bed() const { return m_no_injury_bed; }

	// Notes that they needed a bed at this minute count and there was none, for an illness or, if hurt, for an injury;
	// and that they are over it, so that another time would be counted again.
	void note_no_bed(size_t person, uint32_t minute_count, bool hurt = false);
	void over_illness(size_t person) { m_people[person].no_bed_counted = false; }
	void over_injury(size_t person) { m_people[person].no_injury_bed_counted = false; }

	// Whether this person has needed a bed and found none free at this minute count or since.
	bool had_no_bed(size_t person, uint32_t since) const { return m_people[person].no_bed_at >= (int)since; }

	// Each time fear has kept someone off work or school, for the day their shift or lessons began on.
	struct absence { int day = 0; uint32_t person = 0; };
	const std::vector<absence>& stayed_off() const { return m_stayed_off; }

	// Whether illness, or needing a bed, kept them in as their shift began on this day of the run.
	bool off_sick(size_t person, int day) const { return m_people[person].off_sick_on[day & 1] == day; }

	// Moves what people want along, and is called once a minute for everyone.
	void pass_a_minute(size_t person, Agent& agent, uint32_t minute_count, int minute_of_day, const Places& places);

private:
	// How long someone thinks a journey they have coming up will take. Kept for a few minutes, or until they move, so that
	// it is not worked out afresh for everyone every minute.
	struct reckoning
	{
		int where = NOWHERE;
		int due = -1;
		uint32_t x = 0, y = 0;
		int worked_out_at = 0;
		int minutes = 0;
	};

	struct resident
	{
		person_traits traits;
		person_needs needs;
		person_plan plan;                // their home and workplace, as place numbers
		int going_to = NOWHERE;          // the outing they are on, if any
		int outing_ends = -1;            // the minute count it finishes at
		int illness_decided_on_day = -1; // they make up their mind once a day about going out while ill
		bool staying_in = false;
		int went_out_on_day = -1;        // the last day they set out somewhere of their own accord
		int meant_to_stay = 0;           // how long they meant the outing to last, in minutes
		appointment setting_off_for;     // what they have already left for, before it was due, and will not turn back from
		reckoning way_to_work, way_to_club, way_to_friends;
		appointment expected;            // what they are off to or at, this minute
		appointment meeting;             // and when the outing they are on is to meet friends, that
		int kept_away_at = -1000000;     // the last minute count at which illness kept them from work, a club or anything else
		int no_bed_at = -1;              // the last minute count at which they needed a hospital bed and there was none free
		int off_sick_on[2] = { -1, -1 }; // days; two, because the first minute of a day comes before the last one is added up
		bool no_bed_counted = false;     // this illness is in the list of those who went without
		bool no_injury_bed_counted = false; // and this injury
		int think_again_at = -1;         // the next minute count at which they wonder whether to leave
		uint8_t stayed_on = 0;           // how many times they have put off going home
		int apart_decided_on_day = -1;   // and once a day about keeping apart from the people they live with
		bool keeps_apart = false;
		int fear_decided_for = -1;       // the last day whose shift or lessons they have made up their mind about, out of fear
		bool fear_keeps_home = false;
		std::vector<uint32_t> friends; // people they know, who live elsewhere unless this is a house share
		std::vector<std::pair<uint32_t, double>> strained; // those of them they are less close to than they were, and how close
		uint32_t wary_until = 0;
		double cut_back = 0;            // the share of outings that cost money which they think better of
		mutable int club_cut_on = -1;   // the last day a club was counted as one of those
		int held_at = NOWHERE;          // the police station holding them
		std::vector<uint32_t> goes_to;  // the meetings they belong to
		std::vector<uint32_t> asked_to;   // meet-ups they have been asked along to and not yet answered
		std::vector<uint32_t> meeting_up; // and those they have said they will come to, and not yet set off for
	};

	const Approval* m_approval = nullptr;
	const Governance* m_governance = nullptr;
	const Routes* m_routes = nullptr;
	const Travel* m_travel = nullptr;
	bool m_leave_in_time = false;        // for clubs and meet-ups
	bool m_leave_early_for_work = false;
	std::vector<resident> m_people;
	std::vector<std::vector<size_t>> m_by_type; // which places are of each kind, for finding somewhere to go
	behaviour_model m_model = behaviour_model::RULES;
	std::set<int> m_house_shares; // houses where unrelated adults live together
	std::vector<meeting> m_meetings;
	std::vector<went_without> m_no_bed;
	std::vector<went_without> m_no_injury_bed;
	std::vector<absence> m_stayed_off;
	std::map<uint32_t, meeting> m_meet_ups;
	unsigned int m_seed = 0;
	double m_wary_trips = 1;
	mutable uint32_t m_outings_cut = 0;
	void note_off_sick(resident& who, uint32_t minute_count, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day) const;
	// Whether being wary keeps them from this one: a trip decided this minute, or a club decided once for the day.
	bool too_wary(size_t person, uint32_t minute_count, uint32_t what, uint32_t when, keyed::purpose why) const;
	// Whether being short of money keeps them from this one, which only a place that costs money can be. Ask last.
	bool cuts_back(size_t person, building_type type, uint32_t what, uint32_t when, keyed::purpose why) const;
	// The same for a club, which is asked about every minute, and counted once a day at most.
	bool cuts_club(size_t person, building_type type, uint32_t which, uint32_t day) const;
	uint32_t m_next_meet_up = 0;
	double m_asks_friends = 0; // times how sociable they are: the chance of asking anyone; 0 and nothing is ever arranged
	void arrange_meetings(const Places& places);
	int meeting_now(size_t person, uint32_t minute_count, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day,
		const Places& places, int& due) const;

	//Leaving in time. A person allows for the whole journey and a few minutes more, and once they are off they are off.
	int to_spare(const resident& who) const;
	bool time_to_go(size_t person, reckoning& way, appointment::what kind, int where, int due, uint32_t minute_count, const Agent& agent);
	bool time_to_go_to_work(size_t person, uint32_t minute_count, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day,
		const Places& places, const Agent& agent);
	int club_to_leave_for(size_t person, uint32_t minute_count, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day,
		const Places& places, const Agent& agent);
	bool can_be_there(size_t person, int where, uint32_t starts, uint32_t minute_count, CONSTANTS::DAY_OF_THE_WEEK day,
		const Places& places, const Agent& agent) const;
	uint32_t minutes_to(size_t person, int where, const Agent& agent) const; // how long they reckon it takes, all told
	void expect(resident& who, appointment::what kind, int where, int due, double reckoned = -1);
	int shift_began(const resident& who, uint32_t minute_count, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day) const;
	void make_friends(const population_plan& population);
	bool could_be_friends(size_t one, size_t other) const;

	int choose(size_t person, uint32_t minute_count, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day,
		double weather, const Places& places, const Agent& agent, bool feels_ill);
	//How well a kind of place suits someone of this age at this time, and how much a distance puts people off.
	static double how_it_suits(double wanted, building_type type, uint32_t age, int minute_of_day,
		CONSTANTS::DAY_OF_THE_WEEK day, double weather);
	static double worth_the_trip(double distance);
	static double wants_to_stay_in(const resident& who, bool feels_ill, bool night = false);
	static void set_off(resident& who, int where, double hours, uint32_t minute_count, int getting_there,
		const Places& places);

	//Friends asking friends along. All in Meetups.cpp.
	bool ask_friends_along(size_t person, int where, double hours, uint32_t minute_count, int minute_of_day,
		CONSTANTS::DAY_OF_THE_WEEK day, double weather, const Places& places, const Agent& agent, bool feels_ill);
	bool find_a_time(size_t person, meeting& plan, uint32_t minute_count, int minute_of_day,
		CONSTANTS::DAY_OF_THE_WEEK day, double weather, const Places& places, const Agent& agent) const;
	bool willing_to_meet(size_t person, bool feels_ill) const;
	bool free_then(size_t person, uint32_t starts, uint32_t lasts, uint32_t minute_count,
		CONSTANTS::DAY_OF_THE_WEEK day, const Places& places) const;
	void answer_friends(size_t person, uint32_t minute_count, CONSTANTS::DAY_OF_THE_WEEK day, double weather,
		const Places& places, const Agent& agent);
	void drop_forbidden_meet_ups(size_t person, const Places& places);
	bool off_to_meet(size_t person, uint32_t minute_count, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day,
		double weather, const Places& places, const Agent& agent);
	bool about_to_meet(const resident& who, uint32_t minute_count) const;

	// Whether fear keeps them off the shift or lessons that begin on this day, settled once and then written down.
	bool kept_home_by_fear(size_t person, int day);

	// A few places of one kind that someone could go to, and the least that each could be away, in squares.
	struct shortlist
	{
		static constexpr int TRIES = 4; // how many places of a kind a person looks at before giving up on it
		struct choice { int where; double at_least; };
		choice choices[TRIES];
		int count = 0;
		int likeliest = 0; // to be the nearest
	};
	void look_around(building_type type, uint32_t x, uint32_t y, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day, const Places& places,
		shortlist& found) const;
	int nearest_of(const shortlist& found, uint32_t x, uint32_t y, const Places& places, double& how_far) const;
	int somewhere_to_go(building_type type, uint32_t x, uint32_t y, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day, const Places& places) const;
};
