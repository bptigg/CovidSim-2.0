#include "Behaviour.h"
#include "Keyed.h"

#include <algorithm>
#include <map>
#include <cmath>

#include "Approval.h"
#include "Governance.h"
#include "Random.h"
#include "Routes.h"
#include "Travel.h"

namespace
{
	const int MINUTES_IN_DAY = 1440;
	const int NIGHT_STARTS = 22 * 60;
	const int NIGHT_ENDS = 7 * 60;

	//How fast what people want builds up or is satisfied, as a share of the whole each minute. All assumptions.
	const double TIRED_PER_WAKING_MINUTE = 1.0 / (16 * 60);
	const double RESTED_PER_SLEEPING_MINUTE = 1.0 / (8 * 60);
	const double HUNGRY_PER_MINUTE = 1.0 / (5 * 60);
	const double FED_PER_MINUTE = 1.0 / 20;
	const double LONELY_PER_MINUTE = 1.0 / (24 * 60);
	const double COMPANY_PER_MINUTE = 1.0 / (2 * 60);
	const double SHOPPING_PER_MINUTE = 1.0 / (3 * 24 * 60);
	const double STOCKED_PER_MINUTE = 1.0 / 30;

	//How often someone stops and wonders whether to go somewhere. Not every minute: a person who weighed it up sixty
	//times an hour would be out of the house within two minutes of coming home, however much they wanted to stay in.
	//About once an hour and a half is what gives a day of the shape time-use surveys report.
	const uint32_t MAKES_THEIR_OWN_FRIENDS = 11; // younger children are taken about by the people they live with
	const size_t KNOWS_AT_MOST = 12;
	const double MAKES_A_NEW_FRIEND = 1.0 / (3 * 24 * 60); // while out among other people, now and then
	const double CALLING_ON_A_FRIEND = 2.5; // how much people would rather see someone they know than sit in a cafe
	const double VISITS_LAST = 2.5;         // hours, typically
	const double CLUBS_PER_PERSON = 0.06;   // how many standing arrangements a town has, for its size
	const size_t CLUB_SIZE = 9;

	//Leaving in time. The most careful leave this much more than the journey should take, and the least careful nothing.
	const int MOST_TO_SPARE = 10;          // minutes
	const int THINKS_AHEAD = 4 * 60;       // minutes before they are due that anyone starts to think of going
	const int THINKS_AGAIN_AFTER = 10;     // minutes, in case the car has gone or come back
	const int THINKS_AGAIN_ON_THE_MOVE = 5;
	const int WAITS_FOR_THE_DOORS = 30;    // minutes past the time, when nobody has come to open up

	const double WONDERS_ABOUT_GOING_OUT = 1.0 / 14;

	//Once somewhere, a person has in mind how long to stay, but they do not watch the clock: every so often they
	//think about it again and may go home early, or stay on. The spread of visit lengths matters as much as the
	//average, because a few very long visits are where most of the risk of an evening out lies.
	const int THINKS_ABOUT_LEAVING_EVERY = 10;    // minutes
	const double MIGHT_JUST_GO_HOME = 0.015;      // the chance of that each time, with nothing else amiss
	const double WHEN_WHAT_THEY_CAME_FOR_IS_DONE = 4.0;
	const double WHEN_THE_WEATHER_TURNS = 8.0;    // outdoors, and the strongest reason of all
	const double WHEN_THEY_FEEL_ILL = 6.0;
	const double WHEN_IT_IS_PACKED = 2.5;         // for those who do not care for crowds
	const double WHEN_NOBODY_IS_THERE = 2.0;      // an empty pub empties faster
	const double MIGHT_STAY_ON = 0.25;            // at a social place, when the time they meant to leave comes
	const double STAYS_ON_FOR = 0.33;             // of what they first meant to stay
	const uint8_t STAYS_ON_AT_MOST = 3;

	//How widely visits of the same kind vary in length. A cinema showing is as long as the film; an evening in a pub
	//is anyone's guess. These are the spread of a long-tailed draw, not a plain range.
	CONSTANTS::DAY_OF_THE_WEEK next_day(CONSTANTS::DAY_OF_THE_WEEK day)
	{
		return (CONSTANTS::DAY_OF_THE_WEEK)(((int)day + 1) % 7);
	}

	double how_much_visits_vary(building_type type)
	{
		switch (type)
		{
		case building_type::CINEMA: case building_type::THEATRE: case building_type::ARENA:
		case building_type::PLACE_OF_WORSHIP: return 0.2;
		case building_type::SUPERMARKET: case building_type::SHOP: case building_type::SHOPPING_CENTRE:
		case building_type::CAFE: return 0.45;
		default: return 0.7;
		}
	}

	// Someone with a garden can sit outside without going anywhere, so open spaces draw them out less often. How much
	// less is an assumption, and needs checking against real data.
	const double GARDEN_INSTEAD = 0.4;

	//What draws a person out, and for how long. The hours are rough typical visits.
	struct outing
	{
		building_type type;
		double hours;
		bool for_company;  // somewhere to be among people
		bool for_food;     // somewhere to eat
		bool for_shopping; // somewhere to buy things
		bool age_limit;    // not for children, whatever else they want
	};

	const outing OUTINGS[] = {
		{ building_type::SUPERMARKET, 0.75, false, false, true, false },
		{ building_type::SHOP, 0.5, false, false, true, false },
		{ building_type::SHOPPING_CENTRE, 1.5, true, false, true, false },
		{ building_type::CAFE, 0.75, true, true, false, false },
		{ building_type::RESTAURANT, 1.5, true, true, false, false },
		{ building_type::PUB, 2.0, true, false, false, true },
		{ building_type::NIGHTCLUB, 3.0, true, false, false, true },
		{ building_type::ARENA, 3.0, true, false, false, true },
		{ building_type::CINEMA, 2.5, true, false, false, false },
		{ building_type::THEATRE, 3.0, true, false, false, false },
		{ building_type::PARK, 1.0, true, false, false, false },
		{ building_type::PLACE_OF_WORSHIP, 1.0, true, false, false, false },
		{ building_type::PLAYGROUND, 1.0, true, false, false, false },
		{ building_type::SPORTS_GROUND, 1.5, true, false, false, false },
		{ building_type::NATURE_RESERVE, 3.0, true, false, false, false },
	};

	//The hours, days and ages each kind of place suits, kept with the rest of the model's constants.
	struct when_and_who
	{
		std::pair<double, double> hours;
		std::pair<CONSTANTS::DAY_OF_THE_WEEK, CONSTANTS::DAY_OF_THE_WEEK> days;
		std::pair<double, double> ages;
	};

	when_and_who suits(building_type type)
	{
		using namespace TASK_CONSTANTS;
		switch (type)
		{
		case building_type::PLACE_OF_WORSHIP: return { POW_RANGE, POW_DRANGE, POW_ARANGE };
		case building_type::PARK: return { PARK_RANGE, PARK_DRANGE, PARK_ARANGE };
		case building_type::PLAYGROUND: return { PLAYGROUND_RANGE, PLAYGROUND_DRANGE, PLAYGROUND_ARANGE };
		case building_type::SPORTS_GROUND: return { SPORTS_GROUND_RANGE, SPORTS_GROUND_DRANGE, SPORTS_GROUND_ARANGE };
		case building_type::NATURE_RESERVE: return { NATURE_RESERVE_RANGE, NATURE_RESERVE_DRANGE, NATURE_RESERVE_ARANGE };
		case building_type::CAFE: return { CAFE_RANGE, CAFE_DRANGE, CAFE_ARANGE };
		case building_type::RESTAURANT: return { RESTAURANT_RANGE, RESTAURANT_DRANGE, RESTAURANT_ARANGE };
		case building_type::CINEMA: return { CINEMA_RANGE, CINEMA_DRANGE, CINEMA_ARANGE };
		case building_type::THEATRE: return { THEATRE_RANGE, THEATRE_DRANGE, THEATRE_ARANGE };
		case building_type::SHOP: return { GENERAL_SHOP_RANGE, GENERAL_SHOP_DRANGE, GENERAL_SHOP_ARANGE };
		case building_type::SUPERMARKET: return { SUPERMARKET_RANGE, SUPERMARKET_DRANGE, SUPERMARKET_ARANGE };
		case building_type::SHOPPING_CENTRE: return { SHOPPING_CENTRE_RANGE, SHOPPING_CENTRE_DRANGE, SHOPPING_CENTRE_ARANGE };
		case building_type::PUB: return { PUB_RANGE, PUB_DRANGE, PUB_ARANGE };
		case building_type::NIGHTCLUB: return { NIGHTCLUB_RANGE, NIGHTCLUB_DRANGE, NIGHTCLUB_ARANGE };
		case building_type::ARENA: return { ARENA_RANGE, ARENA_DRANGE, ARENA_ARANGE };
		default: return { HOME_RANGE, HOME_DRANGE, HOME_ARANGE };
		}
	}

	double keep_between_nothing_and_everything(double value)
	{
		return std::min(1.0, std::max(0.0, value));
	}

	//How far a time of day is outside a stretch, counting round midnight.
	double minutes_outside(double minute, std::pair<double, double> range)
	{
		double from = range.first, to = range.second;
		bool inside = from <= to ? (minute >= from && minute <= to) : (minute >= from || minute <= to);
		if (inside) return 0;
		auto gap = [](double a, double b) { double d = std::abs(a - b); return std::min(d, MINUTES_IN_DAY - d); };
		return std::min(gap(minute, from), gap(minute, to));
	}

	//Nearly 1 at the right time of day, fading away by about an hour either side.
	double time_fit(double minute, std::pair<double, double> hours)
	{
		return 1.0 / (1.0 + minutes_outside(minute, hours) / 60.0);
	}

	double day_fit(CONSTANTS::DAY_OF_THE_WEEK day, std::pair<CONSTANTS::DAY_OF_THE_WEEK, CONSTANTS::DAY_OF_THE_WEEK> days)
	{
		int today = (int)day, from = (int)days.first, to = (int)days.second;
		bool inside = from <= to ? (today >= from && today <= to) : (today >= from || today <= to);
		return inside ? 1.0 : 0.4;
	}

	double age_fit(uint32_t age, std::pair<double, double> ages, bool age_limit)
	{
		if (age < ages.first) return age_limit ? 0.0 : 0.3;
		return age > ages.second ? 0.3 : 1.0;
	}

	//Good weather draws people to the park and keeps them from going indoors.
	double weather_fit(building_type type, double weather)
	{
		return open_to_the_sky(type) ? 0.3 + 1.4 * weather : 1.2 - 0.4 * weather;
	}

}

double Behaviour::worth_the_trip(double distance)
{
	return 1.0 / (1.0 + distance / 15.0); // somewhere twice as far is roughly half as appealing
}

//The sums here and in wants_to_stay_in are done in this order on purpose: any other can differ in the last digit, and
//then the same seed gives another run.
double Behaviour::how_it_suits(double wanted, building_type type, uint32_t age, int minute_of_day,
	CONSTANTS::DAY_OF_THE_WEEK day, double weather)
{
	when_and_who fits = suits(type);
	bool age_limit = false;
	for (const outing& going : OUTINGS) age_limit = age_limit || (going.type == type && going.age_limit);
	return wanted * time_fit(minute_of_day, fits.hours) * day_fit(day, fits.days) * age_fit(age, fits.ages, age_limit)
		* weather_fit(type, weather);
}

double Behaviour::wants_to_stay_in(const resident& who, bool feels_ill, bool night)
{
	double wants = 0.4 + who.traits.routine * 0.6 + who.needs.tiredness * 2.0 + (night ? 6.0 : 0.0);
	if (feels_ill) wants += who.traits.caution * 4.0;
	return wants;
}

Behaviour::Behaviour(const scenario& town, const Places& places, const population_plan& population, const Routes& routes)
	: m_routes(&routes)
{
	m_model = town.behaviour;
	m_asks_friends = town.meet_ups;
	m_leave_in_time = town.travel.leave_in_time;
	m_leave_early_for_work = town.travel.leave_early_for_work;
	m_by_type.resize((size_t)building_type::COUNT);
	for (size_t i = 0; i < places.count(); i++)
	{
		if (!places.at(i).station && !places.at(i).vehicle) m_by_type[(size_t)places.at(i).type].push_back(i);
	}

	m_people.resize(population.people.size());
	for (size_t i = 0; i < m_people.size(); i++)
	{
		resident& who = m_people[i];
		who.plan = population.people[i];
		if (who.plan.house != NOWHERE) who.plan.house = (int)population.houses[who.plan.house];

		//everyone is different, and evenly spread between one extreme and the other
		auto draw = [] { return rng::Random_number(0, 1001) / 1000.0; };
		who.traits.sociability = draw();
		who.traits.caution = draw();
		who.traits.conscientiousness = draw();
		who.traits.routine = draw();
		who.needs.tiredness = draw() * 0.5;
		who.needs.hunger = draw() * 0.5;
		who.needs.company = draw() * 0.5;
		who.needs.supplies = draw() * 0.5;
	}

	make_friends(population);
	arrange_meetings(places);
}

//Who knows whom. Friends live in other households, because two people in the same house are already sharing their
//air and a friendship there would add nothing. The exception is a house share: adults who live with people they are
//not related to, which is a household and a circle of friends at once.
void Behaviour::make_friends(const population_plan& population)
{
	//a house of three or more grown-ups and no children is taken to be a house share
	std::map<int, std::pair<size_t, size_t>> who_lives_where; //house: grown-ups, children
	for (size_t i = 0; i < m_people.size(); i++)
	{
		int house = m_people[i].plan.house;
		if (house == NOWHERE) continue;
		auto& counts = who_lives_where[house];
		(m_people[i].plan.age >= 18 ? counts.first : counts.second)++;
	}
	for (auto& [house, counts] : who_lives_where)
	{
		if (counts.first >= 3 && counts.second == 0) m_house_shares.insert(house);
	}

	for (size_t i = 0; i < m_people.size(); i++)
	{
		resident& who = m_people[i];
		if (who.plan.age < MAKES_THEIR_OWN_FRIENDS) continue;
		//the sociable know more people than the retiring
		size_t wanted = (size_t)(1 + rng::Random_number(0, (int)(2 + 8 * who.traits.sociability)));
		for (size_t tries = 0; tries < wanted * 4 && who.friends.size() < wanted; tries++)
		{
			size_t them = (size_t)rng::Random_number(0, (int)m_people.size());
			if (them == i || m_people[them].plan.age < MAKES_THEIR_OWN_FRIENDS) continue;
			if (!could_be_friends(i, them)) continue;
			if (std::find(who.friends.begin(), who.friends.end(), (uint32_t)them) != who.friends.end()) continue;
			who.friends.push_back((uint32_t)them);
			m_people[them].friends.push_back((uint32_t)i); //friendship goes both ways
		}
	}
}

//Clubs: standing arrangements for a few people who know one another to be somewhere together every week. A choir,
//a five-a-side game, a quiz night, a reading group. They matter out of all proportion to the hours they take up,
//because the same people meet again and again, and they come from households that otherwise never touch.
void Behaviour::arrange_meetings(const Places& places)
{
	//The kinds of club a town has, where each meets and how long for. What each is worth for spreading the disease
	//follows from that: a choir sings indoors for two hours and is the most dangerous thing in the town, a running
	//club meets in the open air and is close to harmless, a book club sits quietly in a cafe.
	struct kind_of_club
	{
		building_type meets_at;
		uint16_t lasts;
		double how_many_towns_have_one; // against the town's size
		uint32_t old_enough;            // some clubs meet where children cannot go
	};
	const kind_of_club KINDS[] = {
		{ building_type::PLACE_OF_WORSHIP, 120, 0.010, 0 },  // a choir, or a congregation that sings
		{ building_type::PUB, 150, 0.014, 18 },              // a quiz night, a darts team
		{ building_type::SPORTS_GROUND, 90, 0.012, 0 },      // five-a-side, a running club
		{ building_type::PARK, 75, 0.008, 0 },               // a running club with no clubhouse
		{ building_type::CAFE, 90, 0.008, 0 },               // a book club
		{ building_type::RESTAURANT, 120, 0.006, 16 },
	};

	for (const kind_of_club& kind : KINDS)
	{
		const std::vector<size_t>& somewhere = m_by_type[(size_t)kind.meets_at];
		if (somewhere.empty()) continue;
		size_t how_many = (size_t)(m_people.size() * kind.how_many_towns_have_one);
		for (size_t club = 0; club < how_many; club++)
		{
			//somebody sociable starts it, and brings the people they know
			size_t starter = (size_t)rng::Random_number(0, (int)m_people.size());
			if (m_people[starter].plan.age < std::max(kind.old_enough, MAKES_THEIR_OWN_FRIENDS)) continue;
			if (!rng::Chance(m_people[starter].traits.sociability)) continue;

			meeting club_night;
			club_night.where = (int)somewhere[(size_t)rng::Random_number(0, (int)somewhere.size())];
			club_night.on_days = (uint8_t)(1 << rng::Random_number(0, 7));
			club_night.starts = (uint16_t)(rng::Random_number(10, 21) * 60);
			club_night.lasts = kind.lasts;
			club_night.regular = true;
			club_night.who.push_back((uint32_t)starter);
			for (uint32_t friend_of : m_people[starter].friends)
			{
				if (club_night.who.size() >= CLUB_SIZE) break;
				if (m_people[friend_of].plan.age < kind.old_enough) continue;
				if (rng::Chance(0.5)) club_night.who.push_back(friend_of);
			}
			if (club_night.who.size() < 3) continue;
			for (uint32_t member : club_night.who) m_people[member].goes_to.push_back((uint32_t)m_meetings.size());
			m_meetings.push_back(club_night);
		}
	}
}

//Whether someone is due at a meeting this minute, and where, and when it began.
int Behaviour::meeting_now(size_t person, uint32_t minute_count, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day,
	const Places& places, int& due) const
{
	const resident& who = m_people[person];
	if (!may_meet(person)) return NOWHERE;
	int today = (int)(minute_count / MINUTES_IN_DAY);
	for (uint32_t which : who.goes_to)
	{
		const meeting& arranged = m_meetings[which];
		if (arranged.regular ? ((arranged.on_days & (1 << (int)day)) == 0) : arranged.day_arranged != today) continue;
		if (minute_of_day < arranged.starts || minute_of_day >= arranged.starts + arranged.lasts) continue;
		if (arranged.where == NOWHERE) continue;
		//those who came in time wait a while for whoever has the keys
		bool may_open_yet = m_leave_in_time && minute_of_day < arranged.starts + WAITS_FOR_THE_DOORS
			&& !places.at((size_t)arranged.where).shut() && places.within_hours((size_t)arranged.where, minute_of_day, day);
		if (!may_open_yet && !places.serving((size_t)arranged.where, minute_of_day, day)) continue;
		if (too_wary(person, minute_count, which, (uint32_t)today, keyed::purpose::WARY_CLUB)) continue;
		if (cuts_club(person, places.at((size_t)arranged.where).type, which, (uint32_t)today)) continue;
		due = (int)minute_count - minute_of_day + arranged.starts;
		return arranged.where;
	}
	return NOWHERE;
}

int Behaviour::to_spare(const resident& who) const
{
	return (int)std::lround(MOST_TO_SPARE * who.traits.conscientiousness);
}

//Whether someone should be on their way by now. Says yes from then on, so that nobody turns back because the journey
//looks shorter from the corner of the street.
bool Behaviour::time_to_go(size_t person, reckoning& way, appointment::what kind, int where, int due, uint32_t minute_count,
	const Agent& agent)
{
	resident& who = m_people[person];
	int now = (int)minute_count;
	if (now < due - THINKS_AHEAD) return false;
	appointment this_one{ kind, where, due, 0, false };
	bool already_off = who.setting_off_for.same_as(this_one);
	if (already_off || now >= due) return true;

	auto [x, y] = agent.get_location();
	bool moved = x != way.x || y != way.y;
	if (way.where != where || way.due != due || now >= way.worked_out_at + (moved ? THINKS_AGAIN_ON_THE_MOVE : THINKS_AGAIN_AFTER))
	{
		way = { where, due, x, y, now, (int)std::ceil(m_travel->minutes_to(person, where, agent)) };
	}
	if (now + way.minutes + to_spare(who) < due) return false;
	who.setting_off_for = this_one;
	return true;
}

//Whether it is time to leave for a day at work or school that has not begun yet.
bool Behaviour::time_to_go_to_work(size_t person, uint32_t minute_count, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day,
	const Places& places, const Agent& agent)
{
	resident& who = m_people[person];
	if (!m_leave_early_for_work || who.plan.daily_place == NOWHERE) return false;
	int starts = (int)who.plan.shift_starts, ends = (int)who.plan.shift_ends;
	int until = (starts - minute_of_day + MINUTES_IN_DAY) % MINUTES_IN_DAY;
	bool tomorrow = starts <= minute_of_day;
	//a night shift that runs on into a working day from a day off begins at midnight
	bool from_midnight = starts > ends && ends > 0 && who.plan.rests_on(day) && !who.plan.rests_on(next_day(day));
	if (from_midnight)
	{
		until = MINUTES_IN_DAY - minute_of_day;
		tomorrow = true;
	}
	if (until == 0 || until > THINKS_AHEAD || who.plan.rests_on(tomorrow ? next_day(day) : day)) return false;
	if (shut_out(person, places.at((size_t)who.plan.daily_place))) return false;
	return time_to_go(person, who.way_to_work, who.plan.staff ? appointment::what::WORK : appointment::what::SCHOOL,
		who.plan.daily_place, (int)minute_count + until, minute_count, agent);
}

//The club someone should be leaving for that has not begun yet, by its number, or -1.
int Behaviour::club_to_leave_for(size_t person, uint32_t minute_count, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day,
	const Places& places, const Agent& agent)
{
	resident& who = m_people[person];
	if (!m_leave_in_time || who.goes_to.empty() || !may_meet(person)) return -1;
	int next = -1;
	for (uint32_t which : who.goes_to)
	{
		const meeting& club = m_meetings[which];
		if ((club.on_days & (1 << (int)day)) == 0 || minute_of_day >= club.starts || club.starts - minute_of_day > THINKS_AHEAD) continue;
		if (places.at((size_t)club.where).shut() || !places.within_hours((size_t)club.where, club.starts, day)) continue;
		if (too_wary(person, minute_count, which, minute_count / MINUTES_IN_DAY, keyed::purpose::WARY_CLUB)) continue;
		if (cuts_club(person, places.at((size_t)club.where).type, which, minute_count / MINUTES_IN_DAY)) continue;
		if (next < 0 || club.starts < m_meetings[(size_t)next].starts) next = (int)which;
	}
	if (next < 0) return -1;
	const meeting& club = m_meetings[(size_t)next];
	int due = (int)minute_count - minute_of_day + club.starts;
	return time_to_go(person, who.way_to_club, appointment::what::CLUB, club.where, due, minute_count, agent) ? next : -1;
}

void Behaviour::turned_away(size_t person, uint32_t minute_count, bool not_open)
{
	const appointment& friends = m_people[person].meeting;
	int now = (int)minute_count;
	if (m_leave_in_time && friends.kind != appointment::what::NOTHING
		&& (now < friends.due || (not_open && now < friends.due + WAITS_FOR_THE_DOORS))) return;
	give_up(person);
}

bool Behaviour::too_wary(size_t person, uint32_t minute_count, uint32_t what, uint32_t when, keyed::purpose why) const
{
	return wary(person, minute_count) && keyed::luck(keyed::pair(m_seed, (uint32_t)person), what, when, (uint32_t)why) >= m_wary_trips;
}

bool Behaviour::cuts_back(size_t person, building_type type, uint32_t what, uint32_t when, keyed::purpose why) const
{
	switch (type)
	{
	case building_type::SHOPPING_CENTRE: case building_type::CAFE: case building_type::RESTAURANT: case building_type::PUB:
	case building_type::NIGHTCLUB: case building_type::ARENA: case building_type::CINEMA: case building_type::THEATRE:
		break;
	default:
		return false;
	}
	double chance = m_people[person].cut_back;
	if (chance <= 0 || keyed::luck(keyed::pair(m_seed, (uint32_t)person), what, when, (uint32_t)why) >= chance) return false;
	if (why != keyed::purpose::CUT_BACK_CLUB) m_outings_cut++;
	return true;
}

bool Behaviour::cuts_club(size_t person, building_type type, uint32_t which, uint32_t day) const
{
	if (!cuts_back(person, type, which, day, keyed::purpose::CUT_BACK_CLUB)) return false;
	const resident& who = m_people[person];
	if (who.club_cut_on != (int)day) m_outings_cut++;
	who.club_cut_on = (int)day;
	return true;
}

double Behaviour::strength(size_t one, size_t other) const
{
	for (const auto& [who, left] : m_people[one].strained) if (who == other) return left;
	return 1;
}

void Behaviour::strain(size_t one, size_t other, double lost)
{
	const std::vector<uint32_t>& friends = m_people[one].friends;
	if (lost <= 0 || std::find(friends.begin(), friends.end(), (uint32_t)other) == friends.end()) return;
	double left = strength(one, other) - lost;
	if (left < 1e-9) left = 0;
	for (auto [from, to] : { std::pair{ one, other }, std::pair{ other, one } })
	{
		auto& strained = m_people[from].strained;
		auto found = std::find_if(strained.begin(), strained.end(), [&](const auto& entry) { return entry.first == to; });
		if (found == strained.end()) strained.push_back({ (uint32_t)to, left });
		else found->second = left;
	}
}

void Behaviour::mend_friendships(double a_day)
{
	for (resident& who : m_people)
	{
		std::erase_if(who.strained, [&](std::pair<uint32_t, double>& entry)
		{
			if (entry.second > 0) entry.second += a_day;
			return entry.second >= 1 - 1e-9;
		});
	}
}

bool Behaviour::still_keen(size_t one, size_t other, uint32_t minute_count) const
{
	double left = strength(one, other);
	return left >= 1 || keyed::luck(keyed::pair(m_seed, (uint32_t)one), (uint32_t)other, minute_count, (uint32_t)keyed::purpose::FRIENDSHIP) < left;
}

size_t Behaviour::strained_friendships() const
{
	size_t many = 0;
	for (const resident& who : m_people) for (const auto& entry : who.strained) many += entry.second > 0;
	return many / 2; //each is noted at both ends
}

size_t Behaviour::fallen_friendships() const
{
	size_t many = 0;
	for (const resident& who : m_people) for (const auto& entry : who.strained) many += entry.second <= 0;
	return many / 2;
}

bool Behaviour::could_be_friends(size_t one, size_t other) const
{
	int here = m_people[one].plan.house, there = m_people[other].plan.house;
	if (here == NOWHERE || there == NOWHERE) return false;
	//people who live together are friends only where they are sharing a house rather than a family home
	return here != there || house_shared(here);
}

void Behaviour::set_caution_for_everyone(double caution)
{
	for (resident& who : m_people) who.traits.caution = caution;
}

void Behaviour::give_job(size_t person, const job& one)
{
	resident& who = m_people[person];
	who.plan.staff = true;
	who.plan.daily_place = one.place;
	set_shift(person, one.shift_starts, one.shift_ends, one.rest_days);
	who.way_to_work = reckoning();
	who.setting_off_for = appointment();
}

void Behaviour::set_shift(size_t person, uint32_t starts, uint32_t ends, uint8_t rest_days)
{
	person_plan& plan = m_people[person].plan;
	plan.shift_starts = starts;
	plan.shift_ends = ends;
	plan.rest_days = rest_days;
}

bool Behaviour::working_now(size_t person, int place, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day) const
{
	const resident& who = m_people[person];
	if (who.held_at != NOWHERE) return false; //even an officer held in their own station
	//staff who are early let themselves in
	if (m_leave_early_for_work && who.expected.kind == appointment::what::WORK && who.expected.where == place) return true;
	return who.plan.staff && place == who.plan.daily_place && !who.plan.rests_on(day)
		&& between_times(minute_of_day, who.plan.shift_starts, who.plan.shift_ends);
}

bool Behaviour::shut_out(size_t person, const Places::building& daily_place) const
{
	return daily_place.damaged || (m_governance != nullptr && m_governance->sent_home(person, daily_place));
}

bool Behaviour::may_meet(size_t person) const
{
	if (held(person)) return false;
	if (m_approval != nullptr && m_approval->keeps_apart_unasked(person)) return false; //too frightened, whatever the orders are
	return m_governance == nullptr || m_governance->may_mix(person);
}

bool Behaviour::may_go_to(size_t person, building_type type, bool been_out_today) const
{
	if (m_approval != nullptr && m_approval->stays_in_unasked(person) && !allowed_while_staying_in(type, been_out_today)) return false;
	return m_governance == nullptr || m_governance->may_go_to(person, type, been_out_today);
}

bool Behaviour::kept_home_by_fear(size_t person, int day)
{
	resident& who = m_people[person];
	if (who.fear_decided_for < day)
	{
		who.fear_decided_for = day;
		who.fear_keeps_home = m_approval->stays_off(person, day);
		if (who.fear_keeps_home) m_stayed_off.push_back({ day, (uint32_t)person });
	}
	return who.fear_keeps_home;
}

void Behaviour::give_up(size_t person)
{
	m_people[person].going_to = NOWHERE;
	m_people[person].outing_ends = -1;
	m_people[person].meeting = appointment();
}

void Behaviour::hold(size_t person, size_t police_station)
{
	resident& who = m_people[person];
	who.held_at = (int)police_station;
	give_up(person);
	who.setting_off_for = appointment();
	who.asked_to.clear();
	who.meeting_up.clear();
}

uint32_t Behaviour::minutes_to(size_t person, int where, const Agent& agent) const
{
	return (uint32_t)std::lround(m_travel->minutes_to(person, where, agent));
}

void Behaviour::expect(resident& who, appointment::what kind, int where, int due, double reckoned)
{
	const int GETTING_OVER_IT = 3 * 60; //minutes; someone ill until just before they were due could not have set off
	who.expected = { kind, where, due, reckoned, who.kept_away_at + GETTING_OVER_IT >= due };
}

//When the shift this person is in the middle of began. A night shift that runs on into a working day from a day off
//begins at midnight, as that is when they are first due.
int Behaviour::shift_began(const resident& who, uint32_t minute_count, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day) const
{
	int ago = (minute_of_day - (int)who.plan.shift_starts + MINUTES_IN_DAY) % MINUTES_IN_DAY;
	auto yesterday = (CONSTANTS::DAY_OF_THE_WEEK)(((int)day + 6) % 7);
	if (ago > minute_of_day && who.plan.rests_on(yesterday)) ago = minute_of_day;
	return (int)minute_count - ago;
}

//Only asked of those whom illness keeps in: it notes the one minute at which their shift begins.
void Behaviour::note_off_sick(resident& who, uint32_t minute_count, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day) const
{
	if (!who.plan.staff || who.plan.daily_place == NOWHERE || who.plan.rests_on(day) || minute_of_day != (int)who.plan.shift_starts) return;
	int today = (int)(minute_count / MINUTES_IN_DAY);
	who.off_sick_on[today & 1] = today;
}

void Behaviour::note_no_bed(size_t person, uint32_t minute_count, bool hurt)
{
	resident& who = m_people[person];
	if (!hurt) who.no_bed_at = (int)minute_count;
	bool& counted = hurt ? who.no_injury_bed_counted : who.no_bed_counted;
	if (!counted) (hurt ? m_no_injury_bed : m_no_bed).push_back({ minute_count, (uint32_t)person });
	counted = true;
}

int Behaviour::where_to_be(size_t person, uint32_t minute_count, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day,
	double weather, const Places& places, const Agent& agent)
{
	resident& who = m_people[person];
	bool feels_ill = agent.get_infection_state() == Agent::infection_state::INFECTED;
	who.expected = appointment();
	if (!agent.needs_care()) over_illness(person); //over that illness, so another would be counted again

	//Anyone ill enough to need a bed goes looking for one, and stays until they are over it
	if (agent.needs_care() && agent.ready_for_care())
	{
		who.kept_away_at = (int)minute_count;
		note_off_sick(who, minute_count, minute_of_day, day);
		if (agent.in_a_bed())
		{
			return agent.get_inside();
		}
		uint32_t from_x = 0, from_y = 0;
		if (who.plan.house != NOWHERE)
		{
			from_x = places.at((size_t)who.plan.house).x;
			from_y = places.at((size_t)who.plan.house).y;
		}
		int bed = somewhere_to_go(building_type::HOSPITAL, from_x, from_y, minute_of_day, day, places);
		if (bed != NOWHERE)
		{
			give_up(person);
			return bed;
		}
		//no bed to be had, so they stay at home and hope
		//They looked at only a few hospitals, so make sure that it was not the wrong few before saying there was no bed.
		const std::vector<size_t>& hospitals = m_by_type[(size_t)building_type::HOSPITAL];
		if (std::none_of(hospitals.begin(), hospitals.end(), [&](size_t which) { return places.at(which).has_room(false); }))
		{
			note_no_bed(person, minute_count);
		}
		give_up(person);
		return who.plan.house;
	}

	//Whoever the police hold stays where they are held. Only needing a bed comes before it.
	if (who.held_at != NOWHERE) [[unlikely]]
	{
		who.kept_away_at = (int)minute_count;
		give_up(person);
		return who.held_at;
	}

	//Anyone hurt goes home, or to hospital if they need a bed, until they are better
	if (!agent.hurt()) over_injury(person);
	else
	{
		who.kept_away_at = (int)minute_count;
		give_up(person);
		if (!agent.hurt_needs_bed()) return who.plan.house;
		if (agent.in_a_bed()) return agent.get_inside();
		const Places::building* home = who.plan.house == NOWHERE ? nullptr : &places.at((size_t)who.plan.house);
		int bed = somewhere_to_go(building_type::HOSPITAL, home ? home->x : 0, home ? home->y : 0, minute_of_day, day, places);
		if (bed != NOWHERE) return bed;
		const std::vector<size_t>& hospitals = m_by_type[(size_t)building_type::HOSPITAL];
		if (std::none_of(hospitals.begin(), hospitals.end(), [&](size_t which) { return places.at(which).has_room(false); }))
		{
			note_no_bed(person, minute_count, true);
		}
		return who.plan.house;
	}

	if (m_model == behaviour_model::RULES)
	{
		//before work, a club or a sick bed can take up the minute, so that an order reaches what they have arranged at once
		drop_forbidden_meet_ups(person, places);
		answer_friends(person, minute_count, day, weather, places, agent);
	}

	//School and work come first, unless feeling ill keeps them in
	bool due_at_work = who.plan.daily_place != NOWHERE && !who.plan.rests_on(day)
		&& between_times(minute_of_day, who.plan.shift_starts, who.plan.shift_ends)
		&& !shut_out(person, places.at((size_t)who.plan.daily_place));
	bool early_for_work = !due_at_work && time_to_go_to_work(person, minute_count, minute_of_day, day, places, agent);
	if (due_at_work || early_for_work)
	{
		int today = (int)(minute_count / MINUTES_IN_DAY);
		if (who.illness_decided_on_day != today)
		{
			who.illness_decided_on_day = today;
			who.staying_in = feels_ill && rng::Chance(who.traits.caution);
		}
		if (!who.staying_in)
		{
			give_up(person);
			int due = early_for_work ? who.setting_off_for.due : shift_began(who, minute_count, minute_of_day, day);
			if (m_approval != nullptr && kept_home_by_fear(person, due / MINUTES_IN_DAY))
			{
				who.kept_away_at = (int)minute_count; //so that nobody counts them late
				return who.plan.house;
			}
			expect(who, who.plan.staff ? appointment::what::WORK : appointment::what::SCHOOL, who.plan.daily_place, due,
				early_for_work ? who.way_to_work.minutes : -1);
			return who.plan.daily_place;
		}
		who.kept_away_at = (int)minute_count;
		note_off_sick(who, minute_count, minute_of_day, day);
	}

	//People turn up to what they have arranged: the club, the game, the choir. Only illness and a careful nature
	//keep them away.
	if (m_model == behaviour_model::RULES && !(feels_ill && who.staying_in))
	{
		int due = 0;
		int due_at = meeting_now(person, minute_count, minute_of_day, day, places, due);
		int soon = due_at == NOWHERE ? club_to_leave_for(person, minute_count, minute_of_day, day, places, agent) : -1;
		if (soon >= 0)
		{
			due_at = m_meetings[(size_t)soon].where;
			due = who.setting_off_for.due;
		}
		if (due_at != NOWHERE)
		{
			give_up(person);
			expect(who, appointment::what::CLUB, due_at, due, soon >= 0 ? who.way_to_club.minutes : -1);
			return due_at;
		}
	}
	else if (feels_ill && who.staying_in) who.kept_away_at = (int)minute_count;

	if (m_model == behaviour_model::TIMETABLE)
	{
		return who.plan.house;
	}

	//Then whatever they have arranged with friends, which breaks off anything else they were doing
	if (off_to_meet(person, minute_count, minute_of_day, day, weather, places, agent))
	{
		return who.going_to;
	}

	//Carry on with the outing, as long as the place will still have them
	bool will_have_them = who.going_to != NOWHERE && places.serving((size_t)who.going_to, minute_of_day, day);
	if (m_leave_in_time && !will_have_them && who.going_to != NOWHERE && who.meeting.kind != appointment::what::NOTHING)
	{
		//on the way to meet friends at a place that has yet to open
		will_have_them = (int)minute_count < who.meeting.due + WAITS_FOR_THE_DOORS && !places.at((size_t)who.going_to).shut()
			&& ((int)minute_count < who.meeting.due || places.within_hours((size_t)who.going_to, minute_of_day, day));
	}
	if (will_have_them)
	{
		if (staying_on(person, minute_count, minute_of_day, day, weather, places, feels_ill))
		{
			who.expected = who.meeting;
			return who.going_to;
		}
	}
	give_up(person);
	if (about_to_meet(who, minute_count)) return who.plan.house; //not worth going out again before then
	return choose(person, minute_count, minute_of_day, day, weather, places, agent, feels_ill);
}

//Looks at a few places of this kind at random rather than all of them, and lists those that are open and have room.
void Behaviour::look_around(building_type type, uint32_t x, uint32_t y, int minute_of_day,
	CONSTANTS::DAY_OF_THE_WEEK day, const Places& places, shortlist& found) const
{
	found.count = found.likeliest = 0;
	const std::vector<size_t>& of_this_kind = m_by_type[(size_t)type];
	if (of_this_kind.empty()) return;
	for (int i = 0; i < shortlist::TRIES; i++)
	{
		size_t where = of_this_kind[rng::Random_number(0, (int)of_this_kind.size())];
		const Places::building& place = places.at(where);
		if (!place.has_room(false)) continue;
		if (!places.serving(where, minute_of_day, day)) continue;
		double at_least = m_routes->at_least(x, y, place.x, place.y);
		if (found.count == 0 || at_least < found.choices[found.likeliest].at_least) found.likeliest = found.count;
		found.choices[found.count++] = { (int)where, at_least };
	}
}

//The nearest of them, and the first if several are as near. Finding the way takes far longer than guessing at it, so this
//begins with the likeliest and leaves out any that could not be nearer.
int Behaviour::nearest_of(const shortlist& found, uint32_t x, uint32_t y, const Places& places, double& how_far) const
{
	int best = NOWHERE, best_order = 0;
	how_far = 0;
	for (int i = 0; i < found.count; i++)
	{
		int order = i == 0 ? found.likeliest : i <= found.likeliest ? i - 1 : i;
		const shortlist::choice& next = found.choices[order];
		if (next.where == best) best_order = std::min(best_order, order); //the same place, drawn twice
		if (best != NOWHERE && (next.at_least > how_far || next.where == best)) continue;
		const Places::building& place = places.at((size_t)next.where);
		double distance = m_routes->how_far(x, y, place.x, place.y);
		if (best == NOWHERE || distance < how_far || (distance == how_far && order < best_order))
		{
			best = next.where;
			how_far = distance;
			best_order = order;
		}
	}
	return best;
}

int Behaviour::somewhere_to_go(building_type type, uint32_t x, uint32_t y, int minute_of_day,
	CONSTANTS::DAY_OF_THE_WEEK day, const Places& places) const
{
	double how_far = 0;
	shortlist found;
	look_around(type, x, y, minute_of_day, day, places, found);
	return nearest_of(found, x, y, places, how_far);
}

bool Behaviour::staying_on(size_t person, uint32_t minute_count, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day,
	double weather, const Places& places, bool feels_ill)
{
	resident& who = m_people[person];
	const Places::building& place = places.at((size_t)who.going_to);

	//Every so often, not every minute, they wonder whether they have had enough.
	if ((int)minute_count >= who.think_again_at)
	{
		who.think_again_at = (int)minute_count + THINKS_ABOUT_LEAVING_EVERY;
		double go_home = MIGHT_JUST_GO_HOME;
		//whatever drew them out has been seen to
		bool came_for_company = who.needs.company < 0.2, came_to_eat = who.needs.hunger < 0.2;
		if (came_for_company || came_to_eat) go_home *= WHEN_WHAT_THEY_CAME_FOR_IS_DONE;
		if (open_to_the_sky(place.type) && weather < 0.35) go_home *= WHEN_THE_WEATHER_TURNS;
		if (feels_ill) go_home *= WHEN_THEY_FEEL_ILL * (0.5 + who.traits.caution);
		if (place.capacity > 0 && place.inside.size() > place.capacity * 9 / 10)
		{
			go_home *= 1.0 + (WHEN_IT_IS_PACKED - 1.0) * (1.0 - who.traits.sociability);
		}
		bool somewhere_social = place.type == building_type::PUB || place.type == building_type::NIGHTCLUB
			|| place.type == building_type::CAFE || place.type == building_type::RESTAURANT;
		if (somewhere_social && place.capacity > 0 && place.inside.size() * 20 < place.capacity * 3)
		{
			go_home *= WHEN_NOBODY_IS_THERE;
		}
		//with work in the morning, a late night is less inviting
		if (minute_of_day >= NIGHT_STARTS && who.plan.daily_place != NOWHERE && !who.plan.rests_on(next_day(day)))
		{
			go_home *= 1.0 + 1.5 * who.traits.conscientiousness;
		}
		if (rng::Chance(go_home)) return false;
	}

	//The time they meant to leave: they may put it off, but not for ever.
	if ((int)minute_count >= who.outing_ends)
	{
		bool worth_staying_for = place.type == building_type::PUB || place.type == building_type::NIGHTCLUB
			|| place.type == building_type::RESTAURANT || place.type == building_type::PARK
			|| place.type == building_type::NATURE_RESERVE || place.type == building_type::SPORTS_GROUND;
		double stay_on = worth_staying_for ? MIGHT_STAY_ON : MIGHT_STAY_ON / 2.5;
		stay_on *= 1.0 + who.traits.sociability * (who.needs.company > 0.5 ? 1.0 : 0.0);
		if (feels_ill) stay_on *= 0.3;
		if (who.stayed_on >= STAYS_ON_AT_MOST || !rng::Chance(stay_on)) return false;
		who.stayed_on++;
		who.outing_ends = (int)minute_count + std::max(5, (int)(who.meant_to_stay * STAYS_ON_FOR));
	}
	return true;
}

int Behaviour::choose(size_t person, uint32_t minute_count, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day,
	double weather, const Places& places, const Agent& agent, bool feels_ill)
{
	resident& who = m_people[person];
	uint32_t x = 0, y = 0;
	if (who.plan.house != NOWHERE)
	{
		x = places.at((size_t)who.plan.house).x;
		y = places.at((size_t)who.plan.house).y;
	}

	//Staying in is always an option, and a strong one at night or when tired
	bool night = minute_of_day >= NIGHT_STARTS || minute_of_day < NIGHT_ENDS;
	double home_score = wants_to_stay_in(who, feels_ill, night);

	int today = (int)(minute_count / MINUTES_IN_DAY);
	std::vector<double> scores{ home_score };
	std::vector<int> where{ who.plan.house };
	std::vector<double> hours{ 0.0 };

	//Outings are judged by the most appeal they could have until it matters exactly how far away they are, which it seldom
	//does, as most people who think about going out stay in.
	struct idea { size_t which; double appeal; shortlist places; };
	idea ideas[std::size(OUTINGS) + 1]; //and a visit to a friend
	size_t undecided = 0;
	int friends_house = NOWHERE;
	const double HARDLY_WORTH_IT = 0.01; //a visit less appealing than this is not thought of

	for (const outing& going : OUTINGS)
	{
		if (night) break; //the small hours are for sleeping, whatever else is open
		double wanted = 0;
		if (going.for_company) wanted += (0.1 + who.needs.company) * who.traits.sociability;
		if (going.for_food) wanted += who.needs.hunger;
		if (going.for_shopping) wanted += who.needs.supplies;
		if (wanted <= 0) continue;

		double score = how_it_suits(wanted, going.type, who.plan.age, minute_of_day, day, weather);
		if (feels_ill) score *= 1.0 - who.traits.caution;
		//a garden of their own will do instead of the park
		if (open_to_the_sky(going.type) && who.plan.house != NOWHERE && places.at((size_t)who.plan.house).garden)
		{
			score *= GARDEN_INSTEAD;
		}
		if (score <= 0.01) continue;
		if (!may_go_to(person, going.type, who.went_out_on_day == today)) continue;

		shortlist& found = ideas[undecided].places;
		look_around(going.type, x, y, minute_of_day, day, places, found);
		if (found.count == 0) continue;

		ideas[undecided].which = scores.size();
		ideas[undecided++].appeal = score;
		scores.push_back(score * worth_the_trip(found.choices[found.likeliest].at_least));
		where.push_back(NOWHERE);
		hours.push_back(going.hours);
	}

	//Calling on a friend. This is the one thing in the model that brings two households together, and it is how a
	//disease gets out of the house it started in and into another one.
	if (!who.friends.empty() && !night && m_model == behaviour_model::RULES && may_meet(person))
	{
		size_t pick = who.friends[(size_t)rng::Random_number(0, (int)who.friends.size())];
		int their_house = m_people[pick].plan.house;
		if (their_house != NOWHERE && their_house != who.plan.house && may_meet(pick) && still_keen(person, pick, minute_count)) //a visit takes two
		{
			double score = (0.1 + who.needs.company) * who.traits.sociability * CALLING_ON_A_FRIEND;
			if (feels_ill) score *= 1.0 - who.traits.caution;
			const Places::building& theirs = places.at((size_t)their_house);
			double at_least = m_routes->at_least(x, y, theirs.x, theirs.y);
			if (score * worth_the_trip(at_least) > HARDLY_WORTH_IT)
			{
				idea& visit = ideas[undecided++];
				visit.which = scores.size();
				visit.appeal = score;
				visit.places.choices[0] = { their_house, at_least };
				visit.places.count = 1;
				visit.places.likeliest = 0;
				scores.push_back(score * worth_the_trip(at_least));
				where.push_back(their_house);
				friends_house = their_house;
				hours.push_back(VISITS_LAST);
			}
		}
	}

	//Whether to go out at all is decided against the best thing on offer, not against all of them at once. Weighing
	//home against every kind of place in the town separately would mean that the more a town had to offer, the less
	//of their lives its people spent at home, which is not how people live.
	auto decide = [&](size_t i) //which place it would be, and how appealing now that they know the way
	{
		double distance = 0;
		where[ideas[i].which] = nearest_of(ideas[i].places, x, y, places, distance);
		double score = ideas[i].appeal * worth_the_trip(distance);
		bool a_friend = where[ideas[i].which] == friends_house;
		scores[ideas[i].which] = a_friend && score <= HARDLY_WORTH_IT ? 0 : score;
		ideas[i] = ideas[--undecided];
	};
	//Whether they go out is settled by one number, drawn here because it is usually too high for even the best of the
	//ideas as they stand, and then there is no need to find out how far away anything is. Nothing is drawn if nothing
	//appeals, which can only be so if there is no idea but the friend, whose house may prove too far to think of.
	bool drawn = undecided > (friends_house == NOWHERE ? 0u : 1u);
	double luck = 0;
	if (drawn)
	{
		const double ROUNDING = 1.0 + 1e-9; //so that the last digit cannot decide it
		double most = *std::max_element(scores.begin() + 1, scores.end());
		luck = rng::Luck();
		if (luck >= WONDERS_ABOUT_GOING_OUT * most / (most + home_score) * ROUNDING) return who.plan.house;
	}
	double best = 0;
	while (true)
	{
		size_t top = 1;
		for (size_t i = 2; i < scores.size(); i++) if (scores[i] > scores[top]) top = i;
		if (top >= scores.size()) break;
		best = std::max(0.0, scores[top]);
		size_t i = 0;
		while (i < undecided && ideas[i].which != top) i++;
		if (i == undecided) break; //certain of this one, and no other could be better
		decide(i);
	}
	if (best > 0 && !drawn) luck = rng::Luck();
	if (best <= 0 || luck >= WONDERS_ABOUT_GOING_OUT * best / (best + home_score))
	{
		return who.plan.house;
	}
	while (undecided > 0) decide(0);
	scores[0] = 0; //staying in has had its say
	int went_out_before = who.went_out_on_day;
	who.went_out_on_day = today;
	size_t pick = (size_t)rng::Discrete_distribution(scores);
	if (where[pick] == who.plan.house || where[pick] == NOWHERE)
	{
		return who.plan.house;
	}

	//Going with friends beats going alone, if there is anyone to ask; then they go when everyone has said they can
	if (ask_friends_along(person, where[pick], hours[pick], minute_count, minute_of_day, day, weather, places, agent, feels_ill))
	{
		return who.plan.house;
	}
	building_type going = places.at((size_t)where[pick]).type;
	if ((going != building_type::SUPERMARKET && going != building_type::SHOP
			&& too_wary(person, minute_count, (uint32_t)where[pick], minute_count, keyed::purpose::WARY_TRIP))
		|| cuts_back(person, going, (uint32_t)where[pick], minute_count, keyed::purpose::CUT_BACK_TRIP))
	{
		who.went_out_on_day = went_out_before;
		return who.plan.house;
	}
	set_off(who, where[pick], hours[pick], minute_count, 0, places);
	return who.going_to;
}

//Begins an outing. Someone going to meet friends allows for the time it takes to get there; anyone else counts it as
//part of the outing.
void Behaviour::set_off(resident& who, int where, double hours, uint32_t minute_count, int getting_there,
	const Places& places)
{
	who.going_to = where;
	//How long they mean to stay. Visits of the same kind vary a great deal, and lopsidedly: most are around the
	//usual length and a few run on all evening. People of settled habits vary less than others.
	double spread = how_much_visits_vary(places.at((size_t)where).type) * (1.4 - 0.8 * who.traits.routine);
	double length = rng::Around(hours * 60, spread);
	who.meant_to_stay = std::max(10, (int)length);
	who.outing_ends = (int)minute_count + getting_there + who.meant_to_stay;
	who.think_again_at = (int)minute_count + getting_there + THINKS_ABOUT_LEAVING_EVERY;
	who.stayed_on = 0;
}

void Behaviour::pass_a_minute(size_t person, Agent& agent, uint32_t minute_count, int minute_of_day, const Places& places)
{
	resident& who = m_people[person];
	person_needs& wants = who.needs;

	int inside = agent.get_inside();
	building_type here = building_type::COUNT;
	bool with_others = false;
	if (inside != NOWHERE)
	{
		const Places::building& place = places.at((size_t)inside);
		here = place.station || place.vehicle ? building_type::COUNT : place.type;
		with_others = place.inside.size() > 1;
	}

	//Someone who feels ill and is careful about it keeps out of the way of the people they live with. They make up
	//their mind once a day, as they do about going in to work.
	bool feels_ill = agent.get_infection_state() == Agent::infection_state::INFECTED;
	int today = (int)(minute_count / MINUTES_IN_DAY);
	if (who.apart_decided_on_day != today)
	{
		who.apart_decided_on_day = today;
		who.keeps_apart = feels_ill
			&& rng::Chance(0.5 * (who.traits.caution + who.traits.conscientiousness));
	}
	agent.set_keeping_apart(feels_ill && who.keeps_apart);

	//People meet people. Somewhere other than home, among others, now and then two of them come to know each other.
	bool at_their_own_home = inside == who.plan.house;
	//nor do the held, either way round; whoever looks is asked first, before the dice are thrown
	if (who.held_at == NOWHERE && inside != NOWHERE && !at_their_own_home && who.plan.age >= MAKES_THEIR_OWN_FRIENDS
		&& who.friends.size() < KNOWS_AT_MOST && with_others && rng::Chance(MAKES_A_NEW_FRIEND))
	{
		const Places::building& place = places.at((size_t)inside);
		Agent* met = place.inside[(size_t)rng::Random_number(0, (int)place.inside.size())];
		size_t them = (size_t)met->number();
		if (them < m_people.size() && them != person && m_people[them].plan.age >= MAKES_THEIR_OWN_FRIENDS
			&& m_people[them].held_at == NOWHERE
			&& m_people[them].friends.size() < KNOWS_AT_MOST && could_be_friends(person, them)
			&& std::find(who.friends.begin(), who.friends.end(), (uint32_t)them) == who.friends.end())
		{
			who.friends.push_back((uint32_t)them);
			m_people[them].friends.push_back((uint32_t)person);
		}
	}

	bool at_home = here == building_type::HOUSE || who.held_at != NOWHERE; //who sleep and eat where they are held
	bool asleep = at_home && (minute_of_day >= NIGHT_STARTS || minute_of_day < NIGHT_ENDS);
	wants.tiredness += asleep ? -RESTED_PER_SLEEPING_MINUTE : TIRED_PER_WAKING_MINUTE;

	bool eating = at_home || here == building_type::CAFE || here == building_type::RESTAURANT;
	wants.hunger += eating ? -FED_PER_MINUTE : HUNGRY_PER_MINUTE;

	wants.company += with_others ? -COMPANY_PER_MINUTE : LONELY_PER_MINUTE;

	bool shopping = here == building_type::SHOP || here == building_type::SUPERMARKET || here == building_type::SHOPPING_CENTRE;
	wants.supplies += shopping ? -STOCKED_PER_MINUTE : SHOPPING_PER_MINUTE;

	wants.tiredness = keep_between_nothing_and_everything(wants.tiredness);
	wants.hunger = keep_between_nothing_and_everything(wants.hunger);
	wants.company = keep_between_nothing_and_everything(wants.company);
	wants.supplies = keep_between_nothing_and_everything(wants.supplies);
}
