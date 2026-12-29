// Friends asking friends along: to the pub in half an hour, to the park on Saturday. The regular clubs are in
// Behaviour.cpp; these are the one-offs, and each lasts only until it has happened.
//
// It starts with someone who has decided to go somewhere sociable, and thinks to ask a few of the people they know.
// Those asked answer for themselves, on their own next turn, so that whether they come depends on what they alone
// know: how they feel, what else they have on, where they are. When the time comes everyone sets off for themselves,
// and from then on each is on an outing like any other and goes home when they have had enough.
//
// Every figure here is an assumption, chosen to give a plausible social life and not measured from anyone's.

#include "Behaviour.h"

#include <algorithm>
#include <cmath>

#include "Governance.h"
#include "Random.h"
#include "Routes.h"
#include "Travel.h"

namespace
{
	const uint32_t MINUTES_IN_DAY = 1440;

	const int FEWEST_ASKED = 2;                // friends, if they have as many; not all of them will come
	const int MOST_ASKED = 8;                  // and only the most sociable ask so many
	const double ASKED_BY_A_FRIEND = 6.0;      // how much more an invitation draws people out than an idle fancy does
	const double GLAD_TO_BE_ASKED = 0.5;       // and that much even of people who are not short of company

	const double ON_THE_SPUR_OF_THE_MOMENT = 0.6; // for within the hour; the rest are for later, when it suits
	const int SOONEST = 20;                    // minutes, so that people have time to get there
	const int SOON = 60;
	const int DAYS_AHEAD = 3;                  // and the furthest off anyone plans, on top of today
	const int TIMES_CONSIDERED = 8;            // before settling on one
	const int EARLIEST = 9 * 60, LATEST = 21 * 60 + 30; // nobody arranges to meet in the small hours
	const uint32_t OPEN_FOR_AT_LEAST = 60;     // there is no point meeting somewhere about to shut

	const uint32_t TOO_LATE = 30;              // minutes after it began, when people give up on getting there
	const uint32_t WAITS_IN_FOR = 60;          // someone going out this soon does not go out first
	const double LETS_FRIENDS_DOWN = 0.2;      // the least reliable person does this often, the most reliable never
	const double RAINED_OFF = 0.7;             // the chance bad weather puts someone off going to an open-air place
	const double BAD_WEATHER = 0.35;           // the same weather that sends people home from the park
	const double WHO_KNOWS_THE_WEATHER = 0.5;  // on another day: neither good nor bad

	//Where friends meet each other. Not the shops, a service, or the swings, which people go to for their own
	//reasons; and calling on a friend at home is an outing of its own already.
	bool friends_meet_at(building_type type)
	{
		switch (type)
		{
		case building_type::CAFE: case building_type::RESTAURANT: case building_type::PUB:
		case building_type::NIGHTCLUB: case building_type::ARENA: case building_type::CINEMA:
		case building_type::THEATRE: case building_type::PARK: case building_type::SPORTS_GROUND:
		case building_type::NATURE_RESERVE: return true;
		default: return false;
		}
	}

	//When it begins, counted in minutes from the start of the run, so that an evening may run past midnight.
	uint32_t start_of(const Behaviour::meeting& plan)
	{
		return (uint32_t)plan.day_arranged * MINUTES_IN_DAY + plan.starts;
	}

	CONSTANTS::DAY_OF_THE_WEEK day_of(uint32_t minute, uint32_t minute_count, CONSTANTS::DAY_OF_THE_WEEK today)
	{
		return (CONSTANTS::DAY_OF_THE_WEEK)(((uint32_t)today + minute / MINUTES_IN_DAY - minute_count / MINUTES_IN_DAY) % 7);
	}
}

//Whether someone would meet other people at all just now: not if they keep to an order against it, nor if they feel ill
//and are careful about it. Everything friends arrange asks this three times over - before asking anyone, before saying
//yes, and before setting off - so any other reason for keeping away from people belongs here.
bool Behaviour::willing_to_meet(size_t person, bool feels_ill) const
{
	return may_meet(person) && !(feels_ill && rng::Chance(m_people[person].traits.caution));
}

//Whether someone has nothing else on: no work or school, no club, nothing arranged with anyone else, and not still
//out by then, perhaps with other friends. Someone sent home by the government, or whose club cannot meet, has that time
//to themselves; nobody knows how long an order will last, so they reckon on it lasting.
bool Behaviour::free_then(size_t person, uint32_t starts, uint32_t lasts, uint32_t minute_count,
	CONSTANTS::DAY_OF_THE_WEEK day, const Places& places) const
{
	const resident& who = m_people[person];
	uint32_t ends = starts + lasts;
	if (who.held_at != NOWHERE) return false;
	if (who.going_to != NOWHERE && (int)starts < who.outing_ends) return false;
	bool has_to_go_in = who.plan.daily_place != NOWHERE
		&& !shut_out(person, places.at((size_t)who.plan.daily_place));
	for (uint32_t minute : { starts, starts + std::min(lasts, OPEN_FOR_AT_LEAST) })
	{
		if (has_to_go_in && !who.plan.rests_on(day_of(minute, minute_count, day))
			&& between_times((int)(minute % MINUTES_IN_DAY), who.plan.shift_starts, who.plan.shift_ends)) return false;
	}
	for (uint32_t which : who.goes_to)
	{
		const meeting& club = m_meetings[which];
		if (places.at((size_t)club.where).shut()) continue;
		if ((club.on_days & (1 << (int)day_of(starts, minute_count, day))) == 0) continue;
		uint32_t club_starts = starts - starts % MINUTES_IN_DAY + club.starts;
		if (starts < club_starts + club.lasts && club_starts < ends) return false;
	}
	for (uint32_t which : who.meeting_up)
	{
		auto other = m_meet_ups.find(which);
		if (other == m_meet_ups.end()) continue;
		uint32_t other_starts = start_of(other->second);
		if (starts < other_starts + other->second.lasts && other_starts < ends) return false;
	}
	return true;
}

//Whether someone could be there when it begins, for those who think of that before they say yes: setting off now, or
//as soon as their shift, their club or whatever they have promised before it is over.
bool Behaviour::can_be_there(size_t person, int where, uint32_t starts, uint32_t minute_count, CONSTANTS::DAY_OF_THE_WEEK day,
	const Places& places, const Agent& agent) const
{
	if (!m_leave_in_time) return true;
	const resident& who = m_people[person];
	if (minute_count + m_travel->minutes_to(person, where, agent) > starts) return false;

	auto in_time_from = [&](int from, uint32_t ends)
	{
		return ends > starts || ends <= minute_count || ends + m_travel->minutes_between(person, from, where) <= starts;
	};
	if (who.plan.daily_place != NOWHERE && !shut_out(person, places.at((size_t)who.plan.daily_place)))
	{
		uint32_t since = (starts % MINUTES_IN_DAY + MINUTES_IN_DAY - who.plan.shift_ends % MINUTES_IN_DAY) % MINUTES_IN_DAY;
		if (since < starts && !who.plan.rests_on(day_of(starts - since - 1, minute_count, day))
			&& !in_time_from(who.plan.daily_place, starts - since)) return false;
	}
	for (uint32_t which : who.goes_to)
	{
		const meeting& club = m_meetings[which];
		if ((club.on_days & (1 << (int)day_of(starts, minute_count, day))) == 0) continue;
		if (!in_time_from(club.where, starts - starts % MINUTES_IN_DAY + club.starts + club.lasts)) return false;
	}
	for (uint32_t which : who.meeting_up)
	{
		auto other = m_meet_ups.find(which);
		if (other != m_meet_ups.end() && !in_time_from(other->second.where, start_of(other->second) + other->second.lasts)) return false;
	}
	return true;
}

//Settles when to meet: soon, or at whichever of a few times over the next days best suits the place. False if there
//is no such time.
bool Behaviour::find_a_time(size_t person, meeting& plan, uint32_t minute_count, int minute_of_day,
	CONSTANTS::DAY_OF_THE_WEEK day, double weather, const Places& places, const Agent& agent) const
{
	const resident& who = m_people[person];
	building_type type = places.at((size_t)plan.where).type;
	std::vector<uint32_t> times;
	std::vector<double> how_good;
	bool soon = rng::Chance(ON_THE_SPUR_OF_THE_MOMENT);
	for (int i = 0; i < (soon ? 1 : TIMES_CONSIDERED); i++)
	{
		uint32_t starts = soon
			? minute_count + rng::Random_number(SOONEST, SOON + 1)
			: minute_count - (uint32_t)minute_of_day + rng::Random_number(0, DAYS_AHEAD + 1) * MINUTES_IN_DAY
				+ rng::Random_number(EARLIEST / 15, LATEST / 15 + 1) * 15; //people meet on the quarter hour
		int minute = (int)(starts % MINUTES_IN_DAY);
		if (starts < minute_count + SOONEST || minute < EARLIEST || minute > LATEST) continue;
		CONSTANTS::DAY_OF_THE_WEEK that_day = day_of(starts, minute_count, day);
		uint32_t later = starts + OPEN_FOR_AT_LEAST;
		if (!places.within_hours((size_t)plan.where, minute, that_day)) continue;
		if (!places.within_hours((size_t)plan.where, (int)(later % MINUTES_IN_DAY), day_of(later, minute_count, day))) continue;
		if (!free_then(person, starts, plan.lasts, minute_count, day, places)) continue;
		if (!can_be_there(person, plan.where, starts, minute_count, day, places, agent)) continue;
		bool today = starts / MINUTES_IN_DAY == minute_count / MINUTES_IN_DAY;
		times.push_back(starts);
		how_good.push_back(how_it_suits(1, type, who.plan.age, minute, that_day, today ? weather : WHO_KNOWS_THE_WEATHER));
	}
	if (times.empty()) return false;
	uint32_t starts = times[(size_t)rng::Discrete_distribution(how_good)];
	plan.day_arranged = (int)(starts / MINUTES_IN_DAY);
	plan.starts = (uint16_t)(starts % MINUTES_IN_DAY);
	return true;
}

//Someone about to go out thinks to ask a few friends. False if they do not, or there is nobody to ask, and then they
//go by themselves. If everyone they ask says no they still go when they said, since they were going anyway.
bool Behaviour::ask_friends_along(size_t person, int where, double hours, uint32_t minute_count, int minute_of_day,
	CONSTANTS::DAY_OF_THE_WEEK day, double weather, const Places& places, const Agent& agent, bool feels_ill)
{
	//Everything else here follows from somebody asking, so a town without meet-ups stops at this and draws nothing.
	if (m_asks_friends <= 0) return false;
	resident& who = m_people[person];
	building_type type = places.at((size_t)where).type;
	if (!friends_meet_at(type) || !who.meeting_up.empty()) return false; //one thing on the go at a time
	if (!rng::Chance(m_asks_friends * who.traits.sociability) || !willing_to_meet(person, feels_ill)) return false;

	//They ask only those who could be let in, whatever the friends themselves might think. They may well ask someone who
	//is in hospital, or worse, who will not answer.
	std::vector<uint32_t> to_ask;
	for (uint32_t them : who.friends)
	{
		if (how_it_suits(1, type, m_people[them].plan.age, minute_of_day, day, weather) > 0 && still_keen(person, them, minute_count)) to_ask.push_back(them);
	}
	if (to_ask.empty()) return false;
	rng::shuffle(to_ask);
	size_t how_many = FEWEST_ASKED
		+ rng::Random_number(0, 1 + (int)((MOST_ASKED - FEWEST_ASKED) * who.traits.sociability));
	if (to_ask.size() > how_many) to_ask.resize(how_many);

	meeting plan;
	plan.where = where;
	plan.lasts = (uint16_t)(hours * 60);
	plan.regular = false;
	if (!find_a_time(person, plan, minute_count, minute_of_day, day, weather, places, agent)) return false;
	plan.who.push_back((uint32_t)person);

	uint32_t which = m_next_meet_up++;
	for (uint32_t them : to_ask)
	{
		//someone who never answers must not gather invitations for ever
		std::vector<uint32_t>& asked_to = m_people[them].asked_to;
		std::erase_if(asked_to, [this](uint32_t old) { return m_meet_ups.count(old) == 0; });
		asked_to.push_back(which);
	}
	who.meeting_up.push_back(which);
	m_meet_ups.emplace(which, std::move(plan));
	return true;
}

//Says yes or no to everything someone has been asked along to. People answer from work too, but not from hospital.
void Behaviour::answer_friends(size_t person, uint32_t minute_count, CONSTANTS::DAY_OF_THE_WEEK day, double weather,
	const Places& places, const Agent& agent)
{
	resident& who = m_people[person];
	if (who.asked_to.empty()) return;
	bool feels_ill = agent.get_infection_state() == Agent::infection_state::INFECTED;
	if (!willing_to_meet(person, feels_ill)) who.asked_to.clear();
	for (uint32_t which : who.asked_to)
	{
		auto found = m_meet_ups.find(which);
		if (found == m_meet_ups.end()) continue; //over, or called off, before they saw it
		meeting& plan = found->second;
		const Places::building& place = places.at((size_t)plan.where);
		uint32_t starts = start_of(plan);
		if (minute_count + minutes_to(person, plan.where, agent) > starts + TOO_LATE) continue; //they would never get there
		if (!free_then(person, starts, plan.lasts, minute_count, day, places)) continue;
		if (!can_be_there(person, plan.where, starts, minute_count, day, places, agent)) continue;

		double from_home = 0;
		if (who.plan.house != NOWHERE)
		{
			const Places::building& home = places.at((size_t)who.plan.house);
			from_home = m_routes->how_far_to_meet(home.x, home.y, place.x, place.y);
		}
		bool today = starts / MINUTES_IN_DAY == minute_count / MINUTES_IN_DAY;
		double wanted = (GLAD_TO_BE_ASKED + who.needs.company) * who.traits.sociability * ASKED_BY_A_FRIEND * worth_the_trip(from_home)
			* how_it_suits(1, place.type, who.plan.age, plan.starts, day_of(starts, minute_count, day),
				today ? weather : WHO_KNOWS_THE_WEATHER);
		if (!rng::Chance(wanted / (wanted + wants_to_stay_in(who, feels_ill)))) continue;
		plan.who.push_back((uint32_t)person);
		who.meeting_up.push_back(which);
	}
	who.asked_to.clear();
}

//An order that rules out something arranged rules it out at once, however far off it is, so that nobody stays in for it
//and it does not come back if the order is lifted. Whoever suggested it calls it off; anyone else just drops out.
void Behaviour::drop_forbidden_meet_ups(size_t person, const Places& places)
{
	resident& who = m_people[person];
	std::erase_if(who.meeting_up, [&](uint32_t which)
	{
		auto found = m_meet_ups.find(which);
		if (found == m_meet_ups.end()) return true; //called off by someone else
		meeting& plan = found->second;
		if (may_meet(person) && !places.at((size_t)plan.where).shut()) return false;
		if (plan.who.front() == person) m_meet_ups.erase(found);
		else std::erase(plan.who, (uint32_t)person);
		return true;
	});
}

//Sets someone off to meet their friends when it is time to go, unless they think better of it. True if they went.
bool Behaviour::off_to_meet(size_t person, uint32_t minute_count, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day,
	double weather, const Places& places, const Agent& agent)
{
	resident& who = m_people[person];
	for (size_t i = 0; i < who.meeting_up.size();)
	{
		auto found = m_meet_ups.find(who.meeting_up[i]);
		if (found == m_meet_ups.end() || minute_count > start_of(found->second) + TOO_LATE)
		{
			who.meeting_up.erase(who.meeting_up.begin() + (long)i); //called off, or they never got away in time
			continue;
		}
		meeting& plan = found->second;
		const Places::building& place = places.at((size_t)plan.where);
		uint32_t starts = start_of(plan);
		bool off_already = false; //for those who leave in time: whether that time has come
		uint32_t getting_there = 0;
		if (!m_leave_in_time) getting_there = minutes_to(person, plan.where, agent);
		else
		{
			off_already = time_to_go(person, who.way_to_friends, appointment::what::MEET_UP, plan.where, (int)starts, minute_count, agent);
			getting_there = (uint32_t)who.way_to_friends.minutes;
		}
		//too early yet, or the doors are not open, in which case they give it a few minutes
		bool wait_a_little = m_leave_in_time ? !off_already
			: minute_count + getting_there < starts || !places.serving((size_t)plan.where, minute_of_day, day);
		if (wait_a_little)
		{
			i++;
			continue;
		}

		//They decide this once, now, rather than wondering every minute until they talk themselves out of it.
		who.meeting_up.erase(who.meeting_up.begin() + (long)i);
		bool feels_ill = agent.get_infection_state() == Agent::infection_state::INFECTED;
		bool stays_away = !willing_to_meet(person, feels_ill)
			|| (open_to_the_sky(place.type) && weather < BAD_WEATHER && rng::Chance(RAINED_OFF))
			|| rng::Chance(LETS_FRIENDS_DOWN * (1.0 - who.traits.conscientiousness))
			|| too_wary(person, minute_count, (uint32_t)plan.where, minute_count, keyed::purpose::WARY_TRIP)
			|| cuts_back(person, place.type, (uint32_t)plan.where, minute_count, keyed::purpose::CUT_BACK_TRIP);
		if (!stays_away)
		{
			//whoever has time to spare spends it with their friends, or waiting for them, and not in place of the evening
			int until_it_starts = m_leave_in_time ? std::max(0, (int)starts - (int)minute_count) : 0;
			set_off(who, plan.where, plan.lasts / 60.0, minute_count, std::max((int)getting_there, until_it_starts), places);
			expect(who, appointment::what::MEET_UP, plan.where, (int)starts, getting_there);
			who.meeting = who.expected;
			return true;
		}
		//Whoever suggested it calls the whole thing off for those not yet on their way; anyone else is just missed.
		if (plan.who.front() == person) m_meet_ups.erase(found);
		else std::erase(plan.who, (uint32_t)person);
	}
	return false;
}

bool Behaviour::about_to_meet(const resident& who, uint32_t minute_count) const
{
	for (uint32_t which : who.meeting_up)
	{
		auto found = m_meet_ups.find(which);
		if (found != m_meet_ups.end() && start_of(found->second) <= minute_count + WAITS_IN_FOR
			+ (m_leave_in_time && who.way_to_friends.due == (int)start_of(found->second) ? (uint32_t)who.way_to_friends.minutes : 0)) return true;
	}
	return false;
}

void Behaviour::clear_away_meet_ups(uint32_t minute_count)
{
	if (minute_count % 60 != 0) return;
	std::erase_if(m_meet_ups, [minute_count](const auto& one)
	{
		return minute_count > start_of(one.second) + one.second.lasts;
	});
}
