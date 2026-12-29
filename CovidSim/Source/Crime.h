#pragma once

// Offences: who means to commit one, whether it happens, who sees it, and how far it gets towards the police's books.
// Nothing here changes anything in the town: it gets only const views of it, and takes all its luck from Keyed.h, so a
// run with crime counted is the same run as one without. See "Crime" in CovidSim/MODEL.md.

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "Agent.h"
#include "Approval.h"
#include "Behaviour.h"
#include "Cars.h"
#include "Constants.h"
#include "Enviroment.h"
#include "Governance.h"
#include "Keyed.h"
#include "Money.h"
#include "Places.h"
#include "Population.h"
#include "Scenario.h"

// What someone means to do today, and from what time of day.
struct intention
{
	offence what = offence::RULE_BREAKING;
	bool pressed = false; // it took a push: otherwise they would have meant to anyway
	uint32_t minute_of_day = 0;
};

// At most one a day, from one draw. The chances of what people would do anyway come first, so a push only adds.
std::optional<intention> crime_today(const double (&baseline)[crime_settings::DRAWN], const double (&pressed)[crime_settings::DRAWN],
	uint32_t seed, uint32_t person, uint32_t day);

// The rule that is broken, of those in force that they otherwise keep to and would not keep to unasked out of fear. Each
// has one bit for masks, mixing and staying at home, as choice numbers them.
std::optional<choice> rule_to_break(uint32_t seed, uint32_t person, uint32_t day, uint8_t in_force, uint8_t keeps, uint8_t afraid);

struct crime_target
{
	uint32_t id = 0; // a place number, or a person's number
	double pull = 1; // how much more it draws than others
	double go = 1;   // the chance of going ahead once it is chosen: less if someone is in, or people are about
};

// Each target waits a time of its own and the first wins, so neither their order nor the loss of another changes the
// choice. mine is the seed and the offender together.
std::optional<crime_target> choose_target(const std::vector<crime_target>& there, uint32_t mine, uint32_t day);

// Asked after the choice and never as part of it: folded in, a town with everyone at home would have as many burglaries.
bool goes_ahead(uint32_t seed, uint32_t offender, uint32_t day, double go);

// The chance of going ahead when this many would put someone off, and half as many halve it. Nothing does with half 0.
double put_off_by(double many, double half);

enum class crime_stage : uint8_t { HIDDEN, DISCOVERED, REPORTED, RECORDED };

// One draw to report it and one to write it down, on the day it was committed, so lowering a chance only takes away.
crime_stage how_far(bool discovered, uint32_t seed, uint32_t offender, uint32_t day, double reports, double writes_down, bool anyone_to_tell);

// What an adult is like, from the seed and their number alone: never from their age or their home.
struct crime_traits
{
	double baseline = 0;    // times the usual rate; averages 1, with a long tail
	double willingness = 0; // to be pushed into it
	double minds_approval = 0, minds_hardship = 0;
};
crime_traits traits_of(uint32_t seed, uint32_t person, double uneven);

// The chances today that this adult means to commit each offence: what they would do anyway, and what they are pushed
// to besides, by low approval, by the lack of money (from 0 to 1) and by having seen a friend at it.
void chances_today(const crime_settings& crime, const crime_traits& traits, double approval, double short_of_money,
	const std::array<bool, crime_settings::DRAWN>& seen_friend, double (&baseline)[crime_settings::DRAWN], double (&pressed)[crime_settings::DRAWN]);

struct crime_moment
{
	uint32_t count = 0; // minutes since the run started
	int of_day = 0;
	CONSTANTS::DAY_OF_THE_WEEK today = CONSTANTS::DAY_OF_THE_WEEK::MONDAY;
};

// The town, to be looked at and never changed.
struct crime_view
{
	const Places& places;
	const Enviroment& world;
	const Cars& cars;
	const Behaviour& behaviour;
	const Governance* governance;
	const Approval* approval;
	const Money* money;
	const std::vector<std::shared_ptr<Agent>>& agents;
};

enum class came_to : uint8_t { DONE, NO_SETTING, NO_TARGET, PUT_OFF, NOT_FOLLOWING };

// What really happened: nobody in the town knows all of this.
struct true_offence
{
	offence what = offence::RULE_BREAKING;
	came_to result = came_to::DONE;
	uint32_t minute = 0, offender = 0;
	bool pressed = false; // or one they would have committed anyway
	int place = NOWHERE;
	uint32_t x = 0, y = 0;
	int victim = NOWHERE, household = NOWHERE; // a person; the home that lost by it
	uint32_t about = 0;                        // how many grown-ups were there to see
	bool arson = false;
	int rule = -1;                             // the choice that was not kept to
	bool victim_saw = false, known = false, stranger_saw = false;
	int discovered = -1, reported = -1, recorded = -1; // minute counts
	bool never_found = false;
	uint32_t hurt = 0;                         // how many it hurt
};

// Something that happened or came to light this minute, for whoever makes it count. It is the only thing about crime that
// anything changing the town goes by.
struct crime_news
{
	size_t listed = 0;          // where on the true list
	bool committed = false;     // done just now
	bool discovered = false;    // or found out just now
	std::vector<uint32_t> hurt; // by what was done just now
};

// What the police have written down. No offender in it, and no number from the true list, so nobody can peek.
struct police_record
{
	uint32_t number = 0, reported = 0;
	offence what = offence::RULE_BREAKING;
	bool arson = false;
	int place = NOWHERE;
	uint32_t x = 0, y = 0;
	int victim = NOWHERE;
	bool description = false; // somebody saw who did it
	int suspect = -1;         // only if the one who saw them knows them
	bool injury = false;      // somebody was hurt by it, which only a town where crime has effects knows

	bool operator==(const police_record&) const = default;
};
police_record record_of(const true_offence& offence, uint32_t number);

// What happened on one day, for each offence.
struct crime_day
{
	double usual[crime_settings::DRAWN] = {}, pushed[crime_settings::DRAWN] = {}; // chances of meaning to, added up
	uint32_t tried[crime_settings::DRAWN] = {}, committed[crime_settings::DRAWN] = {}, discovered[crime_settings::DRAWN] = {};
	uint32_t reported[crime_settings::DRAWN] = {}, recorded[crime_settings::DRAWN] = {};
};

// What would be expected to happen, added up while pretending.
struct crime_expected
{
	double committed[crime_settings::DRAWN] = {}, discovered[crime_settings::DRAWN] = {};
	double reported[crime_settings::DRAWN] = {}, recorded[crime_settings::DRAWN] = {};
};

class Crime
{
public:
	Crime(const scenario& town, const Places& places, const population_plan& population, unsigned int seed);

	// Call once a minute, after anyone has moved and the government has spoken.
	void pass_a_minute(const crime_moment& moment, const crime_view& view);

	// This person tries this now. Nothing if they are not in the setting for it, or are in no state to: otherwise what
	// came of it, which goes on the true list too.
	std::optional<true_offence> attempt(size_t person, offence what, const crime_moment& moment, const crime_view& view);

	const std::vector<true_offence>& all() const { return m_all; }
	// Since the start of the last minute passed, and never anything while pretending.
	const std::vector<crime_news>& news() const { return m_news; }
	const std::vector<police_record>& records() const { return m_records; }
	const std::vector<crime_day>& days() const { return m_days; }
	uint32_t recorded_in_week_ending(int day, offence what) const;

	// Whether there is anyone to report an offence to: the police station, where there are police, and the government where
	// there are none to have one.
	bool anyone_to_tell(const Governance* governance) const { return m_settings.police ? m_has_station : governance != nullptr; }

	// What the police may ask about a record, by its place in records(). They learn no more than the answer, and it is the
	// same however often they ask: the luck goes by where it was, who the victim was and when it was reported.
	bool withdraws(size_t record) const;                       // whether the victim drops it
	std::optional<uint32_t> identify(size_t record) const;     // who did it, if they can be found

	double willingness(size_t person) const { return m_people[person].traits.willingness; } // 0 for children
	double baseline_of(size_t person) const { return m_people[person].traits.baseline; }

	// Alive, and not asleep, which is being at home at night.
	bool awake(const Agent& agent, int of_day) const;

	// What police leave of the push to offend: times this, from the next day that begins. Never what people do unpushed.
	void set_deterrence(double times) { m_deterrence = times; }

	// For finding base rates: every adult tries every offence every day, and each try counts by the chance they had of
	// meaning to. Nothing goes on any list.
	void pretend(bool on) { m_pretending = on; }
	const crime_expected& expected() const { return m_expected; }

private:
	static const size_t DRAWN = crime_settings::DRAWN;

	struct suspect_to_be
	{
		crime_traits traits;
		bool adult = false;
		int house = NOWHERE; // the place they live
		std::optional<intention> means_to;
		std::array<int, DRAWN> saw_a_friend{}; // the day, or -1
		std::array<double, DRAWN> chance{};    // while pretending: of each, today
		uint8_t still_to_try = 0;              // and one bit for each not yet tried
		uint32_t tries_from = 0;
	};

	// One that nobody knows of yet, but somebody may.
	struct unfound
	{
		true_offence what;
		size_t where_listed = 0;
		bool in_own_space = false; // the car was
		double weight = 1;         // while pretending
	};

	crime_settings m_settings;
	uint32_t m_seed;
	uint32_t m_metres_per_square;
	std::vector<suspect_to_be> m_people;
	std::vector<size_t> m_homes;                  // place numbers
	std::vector<std::vector<uint32_t>> m_living_in; // who lives at each place
	std::vector<true_offence> m_all;
	std::vector<police_record> m_records;
	std::vector<size_t> m_listed_of; // where on the true list each record is from
	bool m_has_station = false;
	std::vector<crime_day> m_days;
	std::vector<unfound> m_unfound;
	std::vector<crime_news> m_news;
	std::vector<int> m_burgled; // at each place, the day of the last burglary there, or -1
	crime_expected m_expected;
	bool m_pretending = false;
	double m_weight = 1; // of the try being made while pretending
	double m_deterrence = 1;
	double m_town_mood = 0.5; // the average approval of the town's adults, worked out once a day when wanted
	int m_town_mood_day = -1;

	// What approval leaves of the chance of reporting this.
	double how_ready_to_report(const true_offence& offence, const crime_moment& moment, const crime_view& view);
	double police_luck(const police_record& record, keyed::purpose why) const;
	void start_the_day(const crime_moment& moment, const crime_view& view);
	crime_day& on(uint32_t minute_count);
	bool may_offend(size_t person, const crime_moment& moment, const crime_view& view) const;
	std::pair<uint32_t, uint32_t> where(const Agent& agent, const Places& places) const;
	double metres(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) const;
	std::vector<uint32_t> company(uint32_t person, const crime_moment& moment, const crime_view& view) const;
	std::vector<uint32_t> outdoors_on(uint32_t x, uint32_t y, const crime_view& view) const;
	std::vector<uint32_t> about(uint32_t x, uint32_t y, uint32_t offender, const crime_moment& moment, const crime_view& view) const;
	std::vector<uint32_t> whom_it_hurts(const true_offence& offence, const crime_moment& moment, const crime_view& view) const;
	void see(true_offence& offence, const std::vector<uint32_t>& present, bool in_the_home, const crime_moment& moment, const crime_view& view);
	bool found_out(const unfound& one, const crime_moment& moment, const crime_view& view) const;
	bool can_ever_be_found(const unfound& one, const crime_view& view) const;
	void follow_up(unfound one, const crime_moment& moment, const crime_view& view, bool seen);
	void discovered(unfound& one, const crime_moment& moment, const crime_view& view);
};
