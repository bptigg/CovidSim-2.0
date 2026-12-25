#include "Behaviour.h"

#include <algorithm>
#include <cmath>

#include "Random.h"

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

	double distance_fit(double distance)
	{
		return 1.0 / (1.0 + distance / 15.0); // somewhere twice as far is roughly half as appealing
	}

	double distance_between(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2)
	{
		double across = (double)x1 - x2, up = (double)y1 - y2;
		return std::sqrt(across * across + up * up);
	}

	const int TRIES_FOR_SOMEWHERE = 4; //how many places of a kind a person looks at before giving up on it
}

Behaviour::Behaviour(const scenario& town, const Places& places, const population_plan& population)
{
	m_model = town.behaviour;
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
}

void Behaviour::set_caution_for_everyone(double caution)
{
	for (resident& who : m_people) who.traits.caution = caution;
}

bool Behaviour::working_now(size_t person, int place, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day) const
{
	const resident& who = m_people[person];
	return who.plan.staff && place == who.plan.daily_place && !who.plan.rests_on(day)
		&& between_times(minute_of_day, who.plan.shift_starts, who.plan.shift_ends);
}

void Behaviour::give_up(size_t person)
{
	m_people[person].going_to = NOWHERE;
	m_people[person].outing_ends = -1;
}

int Behaviour::where_to_be(size_t person, uint32_t minute_count, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day,
	double weather, const Places& places, const Agent& agent)
{
	resident& who = m_people[person];
	bool feels_ill = agent.get_infection_state() == Agent::infection_state::INFECTED;

	//Anyone ill enough to need a bed goes looking for one, and stays until they are over it
	if (agent.needs_care() && agent.ready_for_care())
	{
		if (agent.in_hospital())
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
		give_up(person);
		return who.plan.house;
	}

	//School and work come first, unless feeling ill keeps them in
	bool due_at_work = who.plan.daily_place != NOWHERE && !who.plan.rests_on(day)
		&& between_times(minute_of_day, who.plan.shift_starts, who.plan.shift_ends);
	if (due_at_work)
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
			return who.plan.daily_place;
		}
	}

	if (m_model == behaviour_model::TIMETABLE)
	{
		return who.plan.house;
	}

	//Carry on with the outing, as long as the place will still have them
	if (who.outing_ends > (int)minute_count && who.going_to != NOWHERE
		&& places.serving((size_t)who.going_to, minute_of_day, day))
	{
		return who.going_to;
	}
	give_up(person);
	return choose(person, minute_count, minute_of_day, day, weather, places, feels_ill);
}

//Picks a place of this kind that is open and has room, looking at a few at random rather than all of them.
int Behaviour::somewhere_to_go(building_type type, uint32_t x, uint32_t y, int minute_of_day,
	CONSTANTS::DAY_OF_THE_WEEK day, const Places& places) const
{
	const std::vector<size_t>& of_this_kind = m_by_type[(size_t)type];
	if (of_this_kind.empty()) return NOWHERE;

	int best = NOWHERE;
	double best_distance = 0;
	for (int i = 0; i < TRIES_FOR_SOMEWHERE; i++)
	{
		size_t where = of_this_kind[rng::Random_number(0, (int)of_this_kind.size())];
		const Places::building& place = places.at(where);
		if (place.inside.size() >= place.capacity) continue;
		if (!places.serving(where, minute_of_day, day)) continue;
		double distance = distance_between(x, y, place.x, place.y);
		if (best == NOWHERE || distance < best_distance)
		{
			best = (int)where;
			best_distance = distance;
		}
	}
	return best;
}

int Behaviour::choose(size_t person, uint32_t minute_count, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day,
	double weather, const Places& places, bool feels_ill)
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
	double home_score = 0.4 + who.traits.routine * 0.6 + who.needs.tiredness * 2.0 + (night ? 6.0 : 0.0);
	if (feels_ill) home_score += who.traits.caution * 4.0;

	std::vector<double> scores{ home_score };
	std::vector<int> where{ who.plan.house };
	std::vector<double> hours{ 0.0 };

	for (const outing& going : OUTINGS)
	{
		if (night) break; //the small hours are for sleeping, whatever else is open
		when_and_who fits = suits(going.type);
		double wanted = 0;
		if (going.for_company) wanted += (0.1 + who.needs.company) * who.traits.sociability;
		if (going.for_food) wanted += who.needs.hunger;
		if (going.for_shopping) wanted += who.needs.supplies;
		if (wanted <= 0) continue;

		double score = wanted
			* time_fit(minute_of_day, fits.hours)
			* day_fit(day, fits.days)
			* age_fit(who.plan.age, fits.ages, going.age_limit)
			* weather_fit(going.type, weather);
		if (feels_ill) score *= 1.0 - who.traits.caution;
		//a garden of their own will do instead of the park
		if (open_to_the_sky(going.type) && who.plan.house != NOWHERE && places.at((size_t)who.plan.house).garden)
		{
			score *= GARDEN_INSTEAD;
		}
		if (score <= 0.01) continue;

		int found = somewhere_to_go(going.type, x, y, minute_of_day, day, places);
		if (found == NOWHERE) continue;

		scores.push_back(score * distance_fit(distance_between(x, y, places.at((size_t)found).x, places.at((size_t)found).y)));
		where.push_back(found);
		hours.push_back(going.hours);
	}

	size_t pick = (size_t)rng::Discrete_distribution(scores);
	if (where[pick] == who.plan.house || where[pick] == NOWHERE)
	{
		return who.plan.house;
	}

	who.going_to = where[pick];
	double length = hours[pick] * 60 * (0.5 + rng::Random_number(0, 1001) / 1000.0);
	who.outing_ends = (int)minute_count + std::max(10, (int)length);
	return who.going_to;
}

void Behaviour::pass_a_minute(size_t person, const Agent& agent, int minute_of_day, const Places& places)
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

	bool at_home = here == building_type::HOUSE;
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
