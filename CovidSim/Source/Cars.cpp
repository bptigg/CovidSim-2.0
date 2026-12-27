#include "Cars.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <tuple>

#include "Random.h"

namespace
{
	//Assumptions, like everything in car_settings.
	const uint32_t OLD_ENOUGH_TO_DRIVE = 18;
	const int TO_PARK = 1;                  //minutes, wherever a car stops: finding a space, or getting everyone in or out
	const int NO_ERRANDS_BEFORE = 7 * 60;   //nobody is got out of bed to give a lift, except to hospital
	const int NO_ERRANDS_AFTER = 23 * 60;
	const int FETCHED_HOME_AT = 4 * 60;     //a car nobody is fit to fetch is back outside its own house by the morning
	const int WAIT_AT_THE_CAR = 5;          //minutes, for whoever is walking back to it as well
	const double TOGETHER = 2;              //squares: people this near one another when one sets out for a car can both go

	bool alive(const Agent& agent) { return agent.get_infection_state() != Agent::infection_state::DEAD; }
	bool on_the_way_to_hospital(const Agent& agent) { return (agent.needs_care() && agent.ready_for_care()) || agent.hurt_needs_bed(); }
	bool fit_to_drive(const Agent& agent) { return alive(agent) && !on_the_way_to_hospital(agent); }

	bool is_at(const Agent& agent, const Places::building& place)
	{
		auto [x, y] = agent.get_location();
		return x == place.x && y == place.y;
	}
}

Cars::Cars(const scenario& town, Places& places, const population_plan& population, const Routes& routes)
	: m_routes(&routes)
{
	m_settings = town.cars;
	if (m_settings.owned <= 0) return;
	m_parking = Parking(town, places);

	m_people.resize(population.people.size());
	m_lives_at.resize(places.count());
	m_kept_at.resize(places.count());
	for (size_t i = 0; i < m_people.size(); i++)
	{
		int house = population.people[i].house;
		if (house == NOWHERE) continue;
		m_people[i].house = (int)population.houses[(size_t)house];
		if (population.people[i].staff) m_people[i].works_at = population.people[i].daily_place;
		m_lives_at[(size_t)m_people[i].house].push_back(i);
	}

	for (size_t house : population.houses)
	{
		std::vector<size_t> grown_ups;
		for (size_t person : m_lives_at[house])
		{
			if (population.people[person].age >= OLD_ENOUGH_TO_DRIVE) grown_ups.push_back(person);
		}
		if (grown_ups.empty() || !rng::Chance(m_settings.owned)) continue;

		bool anyone_drives = false;
		for (size_t person : grown_ups)
		{
			m_people[person].drives = rng::Chance(m_settings.drivers);
			anyone_drives = anyone_drives || m_people[person].drives;
		}
		if (!anyone_drives) m_people[grown_ups[0]].drives = true; //nobody keeps a car that none of them can drive

		int how_many = rng::Chance(m_settings.second_car) ? 2 : 1;
		bool has_drive = m_parking.limited() && (town.parking.drives >= 1 || rng::Chance(town.parking.drives));
		for (int i = 0; i < how_many; i++)
		{
			car one;
			one.house = house;
			one.own_x = places.at(house).x;
			one.own_y = places.at(house).y;
			if (m_parking.limited())
			{
				one.own_space = m_parking.reserve_near(house, has_drive, places, routes);
				if (one.own_space == NOWHERE)
				{
					m_troubles.no_car++;
					continue;
				}
				one.own_x = m_parking.groups()[(size_t)one.own_space].x;
				one.own_y = m_parking.groups()[(size_t)one.own_space].y;
			}
			one.place = places.add_car(m_settings.seats);
			places.move(one.place, one.own_x, one.own_y);
			park(one, one.own_space, places);
			m_kept_at[house].push_back(m_cars.size());
			m_cars.push_back(one);
		}
	}
}

uint32_t Cars::drive(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) const
{
	uint32_t minutes = m_routes->drive_minutes(x1, y1, x2, y2);
	return minutes == Routes::NO_WAY ? Routes::NO_WAY : minutes + TO_PARK;
}

//Where a car that is here stops to let out somebody who is going there, for which it needs no space.
Cars::parking_place Cars::set_down_at(uint32_t x, uint32_t y, const Places::building& there) const
{
	parking_place where{ true, there.x, there.y };
	if (m_park_at && !m_parking.limited()) std::tie(where.x, where.y) = m_park_at(there);
	where.walk_on = where.x != there.x || where.y != there.y;
	if (drive(x, y, where.x, where.y) != Routes::NO_WAY) return where;
	grid_square nearest;
	where.any = m_routes->nearest_parking(x, y, there.x, there.y, nearest);
	if (where.any) std::tie(where.x, where.y) = nearest;
	where.walk_on = where.closed_off = true;
	return where;
}

//Where its driver leaves a car that is here to go there. This is the only place that decides it. At home that is the car's
//own space. Elsewhere it is the nearest within reach that they may use and do not know to be full, which they find out when they
//get there. Failing that it is the nearest that really is free, however far, unless it would be as well to walk from home.
Cars::parking_place Cars::space_for(uint32_t x, uint32_t y, int where, const car& one, size_t driver, const Places& places) const
{
	const Places::building& there = places.at((size_t)where);
	if (!m_parking.limited()) return set_down_at(x, y, there);
	const traveller& who = m_people[driver];
	auto in = [&](int which, uint32_t to_x, uint32_t to_y) { return parking_place{ true, to_x, to_y, to_x != there.x || to_y != there.y, false, which }; };
	if (where == (int)one.house && drive(x, y, one.own_x, one.own_y) != Routes::NO_WAY) return in(one.own_space, one.own_x, one.own_y);
	if (who.not_by_car == where) return {};
	bool closed_off = drive(x, y, there.x, there.y) == Routes::NO_WAY;
	auto tried = [&](int which)
	{
		return std::find(one.full.begin(), one.full.end(), which) != one.full.end()
			|| std::find(std::begin(who.found_full), std::end(who.found_full), which) != std::end(who.found_full);
	};
	size_t tries = m_parking.settings().tries;
	if (one.full.size() < tries) for (uint32_t which : m_parking.close_to((size_t)where, places))
	{
		const Parking::group& here = m_parking.groups()[which];
		bool may = here.kind == parking_kind::KERB || here.kind == parking_kind::CAR_PARK || (here.place == where && (here.kind == parking_kind::VISITORS || who.works_at == where));
		if (!may || here.reserved >= here.spaces || tried((int)which)) continue;
		if (drive(x, y, here.x, here.y) == Routes::NO_WAY) continue;
		if (m_routes->walk_minutes(here.x, here.y, there.x, there.y) > m_parking.settings().furthest_walk) continue;
		parking_place found = in((int)which, here.x, here.y);
		found.closed_off = closed_off;
		return found;
	}
	if (one.full.size() >= 2 * tries) return {}; //however often somebody else gets there first
	const Places::building& house = places.at(one.house);
	double from_home = where == (int)one.house ? std::numeric_limits<double>::infinity() : m_routes->walk_minutes(house.x, house.y, there.x, there.y);
	int which = m_parking.nearest_free(there.x, there.y, from_home, [&](uint32_t which)
	{
		const Parking::group& here = m_parking.groups()[which];
		return !tried((int)which) && drive(x, y, here.x, here.y) != Routes::NO_WAY && m_routes->walk_minutes(here.x, here.y, there.x, there.y) < from_home;
	});
	if (which == NOWHERE) return {};
	parking_place found = in(which, m_parking.groups()[(size_t)which].x, m_parking.groups()[(size_t)which].y);
	found.closed_off = closed_off;
	return found;
}

std::vector<int> Cars::knows_to_be_full(size_t person) const
{
	std::vector<int> known;
	for (int which : m_people[person].found_full) if (which != NOWHERE) known.push_back(which);
	return known;
}

//Minutes from where the car is to where somebody is going, with any walk at the end. Negative if it cannot get nearer, or
//not by enough to beat walking the whole way.
double Cars::by_way_of(uint32_t x, uint32_t y, int where, const parking_place& stops, bool come_what_may, const Places& places) const
{
	if (!stops.any) return -1;
	double minutes = drive(x, y, stops.x, stops.y);
	if (!stops.walk_on) return minutes;
	const Places::building& there = places.at((size_t)where);
	minutes += m_routes->walk_minutes(stops.x, stops.y, there.x, there.y);
	return come_what_may || minutes < m_routes->walk_minutes(x, y, there.x, there.y) ? minutes : -1;
}

//The same for its driver, who will take a little longer to bring a car home to its own space.
double Cars::door_to_door(uint32_t x, uint32_t y, int where, const car& one, size_t driver, const Places& places) const
{
	parking_place stops = space_for(x, y, where, one, driver, places);
	bool home = stops.any && where == (int)one.house && stops.space != NOWHERE && stops.space == one.own_space && !(x == stops.x && y == stops.y);
	return by_way_of(x, y, where, stops, home, places);
}

double Cars::going_back_for_it(uint32_t x, uint32_t y, const car& one, size_t driver, int where, const Places& places) const
{
	const Places::building& stands = places.at(one.place);
	double minutes = door_to_door(stands.x, stands.y, where, one, driver, places);
	return minutes < 0 ? -1 : m_routes->walk_minutes(x, y, stands.x, stands.y) + 1 + minutes;
}

//A car that is not where this person is, if going there by way of it is quicker than walking: the one they left somewhere, or
//if they are at home and it is too far to walk, one that is kept down the street. They go a little out of their way to bring
//one home.
int Cars::worth_going_back_for(size_t person, uint32_t x, uint32_t y, int where, const Places& places) const
{
	const traveller& who = m_people[person];
	if (!who.drives || who.house == NOWHERE) return NOWHERE;
	const Places::building& there = places.at((size_t)where);
	auto worth_it = [&](size_t which, double extra)
	{
		double minutes = going_back_for_it(x, y, m_cars[which], person, where, places);
		return minutes >= 0 && minutes < m_routes->walk_minutes(x, y, there.x, there.y) + extra;
	};
	for (size_t which : m_kept_at[(size_t)who.house])
	{
		const car& one = m_cars[which];
		if (one.taken_by != (int)person) continue;
		return !one.moving && (one.left || at_home(one, places)) && worth_it(which, where == who.house ? m_settings.out_of_their_way : 0) ? (int)which : NOWHERE;
	}
	const Places::building& house = places.at((size_t)who.house);
	if (!m_parking.limited() || x != house.x || y != house.y || !would_ask_for_a_lift(x, y, there)) return NOWHERE;
	for (size_t which : m_kept_at[(size_t)who.house])
	{
		if (!m_cars[which].gone && m_cars[which].taken_by == NOWHERE && worth_it(which, 0)) return (int)which;
	}
	return NOWHERE;
}

//Whether it stands in its own space, and is nobody's while it does.
bool Cars::at_home(const car& one, const Places& places) const
{
	return !one.moving && one.space == one.own_space && !one.no_space && places.at(one.place).x == one.own_x && places.at(one.place).y == one.own_y;
}

//Gives a car that has stopped a space where it is. If it has none to go to, it takes any that there is, or stands where it may
//not.
void Cars::park(car& one, int space, const Places& places)
{
	uint32_t x = places.at(one.place).x, y = places.at(one.place).y;
	bool own = one.own_x == x && one.own_y == y && (space == NOWHERE || space == one.own_space);
	if (own) space = one.own_space;
	else if (space == NOWHERE && m_parking.limited())
	{
		space = m_parking.any_free_on(x, y);
		one.no_space = space == NOWHERE;
		m_troubles.no_space += one.no_space;
	}
	m_parking.claim(x, y, space, own);
	one.space = space;
	one.route.clear();
	one.full.clear();
	one.moving = false;
}

void Cars::count_short(car& one)
{
	m_parked_short += !one.counted_short;
	one.counted_short = true;
}

void Cars::take_away(size_t place, uint32_t until, Places& places)
{
	for (size_t which = 0; which < m_cars.size(); which++)
	{
		car& one = m_cars[which];
		if (one.place != place || one.gone || one.moving) continue;
		m_parking.release(places.at(place).x, places.at(place).y, one.space, at_home(one, places));
		one.gone = true;
		one.gone_until = until;
		one.taken_by = one.space = NOWHERE;
		one.left = one.no_space = one.closed_off = false;
		one.route.clear();
		one.full.clear();
		one.walking_along.clear();
		for (traveller& who : m_people)
		{
			if (who.walking_to != (int)which && who.waiting_for != (int)which) continue;
			who.walking_to = who.waiting_for = who.going_to = who.errand_for = who.asked_about = NOWHERE;
			who.at_the_car = false;
		}
		std::erase_if(m_setting_off, [&](const trip& journey)
		{
			if (journey.which_car != which) return false;
			m_people[journey.driver].setting_off = m_people[journey.driver].asked_about = NOWHERE;
			return true;
		});
		for (size_t i = 0; i < m_setting_off.size(); i++) m_people[m_setting_off[i].driver].setting_off = (int)i;
		return;
	}
}

void Cars::start_the_minute(uint32_t minute_count, Places& places)
{
	m_minute = minute_count;
	for (car& one : m_cars)
	{
		if (!one.gone || minute_count < one.gone_until) continue;
		one.gone = false;
		places.move(one.place, one.own_x, one.own_y);
		park(one, one.own_space, places);
	}
}

//Somebody who was walking to a car no longer is. If it had not left its own space, anyone at home can have it.
void Cars::let_go(size_t person, const Places& places)
{
	traveller& who = m_people[person];
	if (who.walking_to != NOWHERE)
	{
		car& one = m_cars[(size_t)who.walking_to];
		if (one.taken_by == (int)person && at_home(one, places)) one.taken_by = NOWHERE;
	}
	who.walking_to = NOWHERE;
}

//The car this person could drive away from where they are now, or NOWHERE. If they have one out already it is that one,
//and otherwise it is whichever is standing outside their house.
int Cars::car_to_hand(size_t person, const Agent& agent, const Places& places) const
{
	const traveller& who = m_people[person];
	if (!who.drives || who.house == NOWHERE || !fit_to_drive(agent)) return NOWHERE;
	for (size_t which : m_kept_at[(size_t)who.house])
	{
		if (m_cars[which].taken_by == (int)person && !m_cars[which].moving && is_at(agent, places.at(m_cars[which].place))) return (int)which;
	}
	for (size_t which : m_kept_at[(size_t)who.house])
	{
		//with one car left somewhere they do not take the other as well
		if (m_cars[which].taken_by == (int)person) return NOWHERE;
	}
	for (size_t which : m_kept_at[(size_t)who.house])
	{
		if (!m_cars[which].gone && m_cars[which].taken_by == NOWHERE && is_at(agent, places.at(m_cars[which].place))) return (int)which;
	}
	return NOWHERE;
}

bool Cars::would_ask_for_a_lift(uint32_t x, uint32_t y, const Places::building& there) const
{
	return !m_cars.empty() && (m_routes->walk_at_least(x, y, there.x, there.y) > m_settings.furthest_walk //which saves finding the way
		|| m_routes->walk_at_a_glance(x, y, there.x, there.y) > m_settings.furthest_walk);
}

double Cars::minutes_with_the_car(size_t person, int from, int to, const Places& places) const
{
	if (m_cars.empty() || m_people[person].house == NOWHERE) return -1;
	for (size_t which : m_kept_at[(size_t)m_people[person].house])
	{
		if (m_cars[which].taken_by != (int)person) continue;
		const Places::building& here = places.at((size_t)from);
		if (m_cars[which].left)
		{
			double minutes = going_back_for_it(here.x, here.y, m_cars[which], person, to, places);
			return minutes < m_routes->walk_minutes(here.x, here.y, places.at((size_t)to).x, places.at((size_t)to).y) ? minutes : -1;
		}
		double minutes = door_to_door(here.x, here.y, to, m_cars[which], person, places);
		return minutes < 0 ? -1 : 1.0 + minutes;
	}
	return -1;
}

double Cars::minutes_by_car(size_t person, int where, const Agent& agent, const Places& places) const
{
	if (m_cars.empty()) return -1;
	auto [x, y] = agent.get_location();
	const Places::building& there = places.at((size_t)where);
	int inside = agent.get_inside();
	if (inside != NOWHERE && places.at((size_t)inside).car)
	{
		//Already driving somewhere else: they finish that journey, passengers and all, and go on from there.
		for (size_t which : m_people[person].house == NOWHERE ? std::vector<size_t>() : m_kept_at[(size_t)m_people[person].house])
		{
			const car& one = m_cars[which];
			if ((int)one.place != inside || one.taken_by != (int)person) continue;
			double minutes = one.leg_minutes - std::min(one.leg_minutes, one.minutes_along);
			bool closed_off = one.cut_short;
			auto and_then = [&](uint32_t from_x, uint32_t from_y, uint32_t to_x, uint32_t to_y)
			{
				uint32_t next = drive(from_x, from_y, to_x, to_y);
				if (next == Routes::NO_WAY) closed_off = true;
				else minutes += next;
			};
			for (size_t i = 1; i < one.route.size(); i++) and_then(one.route[i - 1].x, one.route[i - 1].y, one.route[i].x, one.route[i].y);
			const car::stop& last = one.route.back();
			double from_there = door_to_door(last.x, last.y, where, one, person, places);
			if (from_there < 0) from_there = m_routes->walk_minutes(last.x, last.y, there.x, there.y); //leaving it there
			return closed_off ? -1 : minutes + from_there + 1;
		}
	}
	int which = car_to_hand(person, agent, places);
	if (which == NOWHERE)
	{
		//someone who has set out for there without going back for their car does not think of it again on the way
		const traveller& who = m_people[person];
		if (!fit_to_drive(agent) || (who.asked_about == where && who.walking_to == NOWHERE)) return -1;
		which = worth_going_back_for(person, x, y, where, places);
		return which == NOWHERE ? -1 : going_back_for_it(x, y, m_cars[(size_t)which], person, where, places);
	}
	if (!would_ask_for_a_lift(x, y, there) && m_cars[(size_t)which].taken_by != (int)person) return -1;
	double minutes = door_to_door(x, y, where, m_cars[(size_t)which], person, places);
	return minutes < 0 ? -1 : 1.0 + minutes; //and a minute to get to the car
}

int Cars::where_next(size_t person, int wanted, const Agent& agent, const Places& places)
{
	if (m_cars.empty()) return wanted;
	traveller& who = m_people[person];
	who.wants = wanted;
	int inside = agent.get_inside();
	if (inside != NOWHERE && places.at((size_t)inside).vehicle)
	{
		//in a car, or on a bus, which is none of our business
		return places.at((size_t)inside).car ? NOWHERE : wanted;
	}
	if (who.errand_for != NOWHERE)
	{
		if (wanted == who.house)
		{
			int next = on_an_errand(person, agent, places);
			if (who.errand_for != NOWHERE || who.setting_off != NOWHERE) return next;
		}
		else drop_errand(person, places);
	}
	if (who.waiting_for != NOWHERE)
	{
		if (who.going_to == wanted) return NOWHERE;
		who.waiting_for = NOWHERE; //they have changed their minds, and the car will find nobody there
	}
	if (who.on_the_way_without && wanted != who.not_by_car && wanted != who.house)
	{
		who.on_the_way_without = false;
		m_troubles.dropped++;
	}
	if (wanted == NOWHERE || inside == wanted || is_at(agent, places.at((size_t)wanted)))
	{
		if (wanted == who.not_by_car) who.on_the_way_without = false;
		who.asked_about = NOWHERE;
		let_go(person, places);
		return wanted;
	}
	if (who.asked_about != wanted) let_go(person, places);
	if (who.walking_to != NOWHERE)
	{
		int next = back_at_the_car(person, agent, places);
		if (who.walking_to != NOWHERE) return next;
	}
	if (who.asked_about == wanted) return wanted; //there was no car for this journey, so they are on their way without
	who.asked_about = wanted;

	auto [x, y] = agent.get_location();
	const Places::building& there = places.at((size_t)wanted);
	bool far = would_ask_for_a_lift(x, y, there);
	int which = car_to_hand(person, agent, places);
	if (which == NOWHERE && fit_to_drive(agent))
	{
		which = worth_going_back_for(person, x, y, wanted, places);
		if (which != NOWHERE)
		{
			who.walking_to = which;
			who.waited = 0;
			m_cars[(size_t)which].walking_along.clear();
			m_cars[(size_t)which].taken_by = (int)person;
			m_walks_back += m_cars[(size_t)which].left;
			return (int)m_cars[(size_t)which].place;
		}
	}
	if (which != NOWHERE && (far || m_cars[(size_t)which].taken_by == (int)person))
	{
		car& one = m_cars[(size_t)which];
		if (door_to_door(x, y, wanted, one, person, places) >= 0)
		{
			one.taken_by = (int)person;
			about_to_go({ (size_t)which, person, wanted, {} });
			for (size_t rider : one.walking_along)
			{
				if (m_people[rider].walking_to != which || !m_people[rider].at_the_car) continue;
				if (!fit_in(m_setting_off.back(), { rider, m_people[rider].asked_about }, x, y, places)) m_people[rider].walking_to = NOWHERE;
			}
			return NOWHERE;
		}
		//it is shut in, or gets them there no sooner than walking does
		m_not_driven += drive(x, y, there.x, there.y) == Routes::NO_WAY;
		if (at_home(one, places)) one.taken_by = NOWHERE;
		one.left = one.taken_by == (int)person;
	}
	if (!far) return wanted;
	m_asking.push_back({ person, wanted });
	return NOWHERE; //for a minute, while they see whether anyone is going their way
}

//What someone who is walking back to a car does next. Clears walking_to if they should think again from where they are,
//which is also how a driver sets off once they are there.
int Cars::back_at_the_car(size_t person, const Agent& agent, const Places& places)
{
	traveller& who = m_people[person];
	const int which = who.walking_to;
	const car& one = m_cars[(size_t)which];
	bool there = is_at(agent, places.at(one.place));
	auto think_again = [&]
	{
		who.walking_to = who.asked_about = NOWHERE; //a car of their own that they are beside is still theirs until they have
		return NOWHERE;
	};
	if (one.taken_by != (int)person)
	{
		//somebody else is to drive, and may have changed their mind, or gone
		if (one.moving || one.taken_by == NOWHERE) return think_again();
		const traveller& driver = m_people[(size_t)one.taken_by];
		if (driver.walking_to != which && driver.setting_off == NOWHERE) return think_again();
		who.at_the_car = there;
		return there ? NOWHERE : (int)one.place;
	}
	if (!fit_to_drive(agent))
	{
		let_go(person, places);
		return think_again();
	}
	if (!there) return (int)one.place;
	bool someone_coming = std::any_of(one.walking_along.begin(), one.walking_along.end(),
		[&](size_t rider) { return m_people[rider].walking_to == which && !m_people[rider].at_the_car; });
	return someone_coming && who.waited++ < WAIT_AT_THE_CAR ? NOWHERE : think_again();
}

//The next thing to do for someone at home who is giving a lift in a car that is kept down the street: walk to it, wait for the
//rider if they are coming too, and set off. Clears errand_for when that is done with.
int Cars::on_an_errand(size_t person, const Agent& agent, const Places& places)
{
	traveller& who = m_people[person];
	const int which = who.walking_to;
	const size_t rider = (size_t)who.errand_for;
	const traveller& asked = m_people[rider];
	const car& one = m_cars[(size_t)which];
	bool walking_too = asked.walking_to == which;
	if (!fit_to_drive(agent) || !(walking_too || asked.waiting_for == which))
	{
		drop_errand(person, places);
		return NOWHERE;
	}
	if (!is_at(agent, places.at(one.place))) return (int)one.place;
	if (walking_too && !asked.at_the_car && who.waited++ < WAIT_AT_THE_CAR) return NOWHERE;
	trip errand{ (size_t)which, person, who.house, {} };
	uint32_t x = walking_too ? one.own_x : who.errand_x, y = walking_too ? one.own_y : who.errand_y;
	if ((walking_too && !asked.at_the_car) || !fit_in(errand, { rider, asked.asked_about }, x, y, places))
	{
		drop_errand(person, places);
		return NOWHERE;
	}
	who.walking_to = who.errand_for = NOWHERE;
	about_to_go(errand);
	return NOWHERE;
}

void Cars::drop_errand(size_t person, const Places& places)
{
	traveller& asked = m_people[(size_t)m_people[person].errand_for];
	int which = m_people[person].walking_to;
	if (asked.waiting_for == which) asked.waiting_for = NOWHERE; //and they go on without
	if (asked.walking_to == which) asked.walking_to = NOWHERE;
	m_people[person].errand_for = NOWHERE;
	let_go(person, places);
}

//The stops a journey would make: everyone picked up, then everyone set down, then the driver's own destination.
std::vector<Cars::car::stop> Cars::stops_for(const trip& journey, const Places& places) const
{
	const Places::building& start = places.at(m_cars[journey.which_car].place);
	std::vector<car::stop> stops;
	auto then_to = [&](int place, bool last)
	{
		uint32_t x = stops.empty() ? start.x : stops.back().x, y = stops.empty() ? start.y : stops.back().y;
		parking_place where = last ? space_for(x, y, place, m_cars[journey.which_car], journey.driver, places) : set_down_at(x, y, places.at((size_t)place));
		if (!where.any) where = { false, places.at((size_t)place).x, places.at((size_t)place).y }; //they will think again when they get that far
		stops.push_back({ where.x, where.y, place, {}, where.walk_on, where.closed_off, where.space });
	};
	for (const trip::lift& lift : journey.lifts)
	{
		if (lift.x == start.x && lift.y == start.y) continue; //they get in before it sets off
		auto same = std::find_if(stops.begin(), stops.end(), [&](const car::stop& stop) { return stop.x == lift.x && stop.y == lift.y; });
		if (same == stops.end()) same = stops.insert(stops.end(), car::stop{ lift.x, lift.y, NOWHERE, {} });
		same->gets_in.push_back(lift.rider);
	}
	for (const trip::lift& lift : journey.lifts)
	{
		if (lift.to == journey.to) continue;
		if (std::any_of(stops.begin(), stops.end(), [&](const car::stop& stop) { return stop.place == lift.to; })) continue;
		then_to(lift.to, false);
	}
	then_to(journey.to, true);
	return stops;
}

uint32_t Cars::minutes_for(const trip& journey, const Places& places) const
{
	uint32_t minutes = 0;
	uint32_t x = places.at(m_cars[journey.which_car].place).x, y = places.at(m_cars[journey.which_car].place).y;
	for (const car::stop& stop : stops_for(journey, places))
	{
		uint32_t next = stop.x != x || stop.y != y ? drive(x, y, stop.x, stop.y) : 0;
		if (next == Routes::NO_WAY) return Routes::NO_WAY;
		minutes += next;
		x = stop.x;
		y = stop.y;
	}
	return minutes;
}

//Puts someone on a journey if there is a seat for them and it does not take the driver too far out of their way.
bool Cars::fit_in(trip& journey, const request& asked, uint32_t x, uint32_t y, const Places& places) const
{
	if (journey.lifts.size() + 1 >= m_settings.seats) return false;
	if (by_way_of(x, y, asked.to, set_down_at(x, y, places.at((size_t)asked.to)), false, places) < 0) return false; //they would do as well to walk
	trip alone = journey, with_them = journey;
	alone.lifts.clear();
	with_them.lifts.push_back({ asked.rider, asked.to, x, y });
	uint32_t together = minutes_for(with_them, places), without = minutes_for(alone, places);
	if (together == Routes::NO_WAY || without == Routes::NO_WAY || together > without + m_settings.out_of_their_way) return false;
	journey = with_them;
	return true;
}

void Cars::about_to_go(const trip& journey)
{
	m_people[journey.driver].setting_off = (int)m_setting_off.size();
	m_setting_off.push_back(journey);
}

//Someone at home with a car outside it, or not far off, awake, and with nothing better to do, who could run somebody about.
int Cars::free_to_drive(size_t person, const Agent& agent, const Places& places) const
{
	const traveller& who = m_people[person];
	if (!who.drives || who.house == NOWHERE || who.wants != who.house || agent.get_inside() != who.house) return NOWHERE;
	if (who.waiting_for != NOWHERE || who.walking_to != NOWHERE) return NOWHERE;
	int which = car_to_hand(person, agent, places);
	if (which != NOWHERE || !m_parking.limited() || !fit_to_drive(agent)) return which != NOWHERE && m_cars[(size_t)which].taken_by == NOWHERE ? which : NOWHERE;
	//or down the street, unless they have one out already
	for (size_t kept : m_kept_at[(size_t)who.house])
	{
		if (m_cars[kept].taken_by == (int)person) return NOWHERE;
		if (!m_cars[kept].gone && m_cars[kept].taken_by == NOWHERE && which == NOWHERE) which = (int)kept;
	}
	return which;
}

//Finds someone to take this person where they want to go: first whoever of their household is going out this minute,
//then a friend who is, then someone at home who will make a journey of it. If nobody will, they go some other way.
bool Cars::find_a_lift(const request& asked, const Places& places, const Behaviour& behaviour,
	const std::vector<std::shared_ptr<Agent>>& agents, int minute_of_day)
{
	const Agent& rider = *agents[asked.rider];
	auto [rider_x, rider_y] = rider.get_location();
	int home = m_people[asked.rider].house;
	const std::vector<uint32_t>& friends = behaviour.friends_of(asked.rider);

	//A ban on mixing binds everyone who keeps to it, so two households share a car only if both people are free to meet.
	auto may_sit_with = [&](size_t other)
	{
		bool same_household = home != NOWHERE && m_people[other].house == home;
		return same_household || (behaviour.may_meet(asked.rider) && behaviour.may_meet(other));
	};
	//Whether this person would have the other in their car. Everything to do with who may share one belongs here.
	//Someone keeping apart from the people they live with is not going to sit in a car with them, or with anyone else,
	//though that does not keep anyone from being driven to hospital. Nor does a ban, which has always made way for that;
	//but it is the driver's own errand, so any friends of theirs who are aboard already still have to be free to mix.
	auto would_share = [&](size_t driver)
	{
		if (agents[driver]->keeping_apart() || !(may_sit_with(driver) || on_the_way_to_hospital(rider))) return false;
		return !rider.keeping_apart() || on_the_way_to_hospital(rider);
	};

	//Only the people they could ask are looked at, not everyone setting off this minute: when the whole town starts
	//work at nine that would be everyone against everyone.
	auto join = [&](const auto& people, bool household)
	{
		std::vector<int> going;
		for (size_t person : people)
		{
			bool same_household = home != NOWHERE && m_people[person].house == home;
			if (same_household == household && m_people[person].setting_off != NOWHERE) going.push_back(m_people[person].setting_off);
		}
		std::sort(going.begin(), going.end()); //whoever set off first is asked first
		for (int which : going)
		{
			trip& journey = m_setting_off[(size_t)which];
			if (!would_share(journey.driver)) continue;
			if (!std::all_of(journey.lifts.begin(), journey.lifts.end(), [&](const trip::lift& lift) { return may_sit_with(lift.rider); })) continue;
			if (!household && !rng::Chance(m_settings.friend_lifts)) continue;
			if (fit_in(journey, asked, rider_x, rider_y, places)) return true;
		}
		//or whoever has just set out from beside them to walk back to a car: they go along
		for (size_t person : people)
		{
			int which = m_people[person].walking_to;
			bool same_household = home != NOWHERE && m_people[person].house == home;
			if (which == NOWHERE || same_household != household || m_cars[(size_t)which].taken_by != (int)person || !would_share(person)) continue;
			auto [x, y] = agents[person]->get_location();
			if (walking_pace::squares(x, y, rider_x, rider_y) > TOGETHER) continue;
			std::vector<size_t>& along = m_cars[(size_t)which].walking_along;
			if (along.size() + 1 >= m_settings.seats || !std::all_of(along.begin(), along.end(), may_sit_with)) continue;
			const Places::building& there = places.at((size_t)asked.to), & stands = places.at(m_cars[(size_t)which].place);
			double minutes = by_way_of(stands.x, stands.y, asked.to, set_down_at(stands.x, stands.y, there), false, places);
			if (minutes >= 0) minutes += 1 + m_routes->walk_minutes(rider_x, rider_y, stands.x, stands.y);
			if (minutes < 0 || minutes >= m_routes->walk_minutes(rider_x, rider_y, there.x, there.y)) continue;
			if (!household && !rng::Chance(m_settings.friend_lifts)) continue;
			along.push_back(asked.rider);
			m_people[asked.rider].walking_to = which;
			m_people[asked.rider].at_the_car = false;
			return true;
		}
		return false;
	};
	if (home != NOWHERE && join(m_lives_at[(size_t)home], true)) return true;
	//friends from other households who still feel like it
	std::vector<uint32_t> keen;
	for (uint32_t other : friends) if (behaviour.still_keen(asked.rider, other, m_minute)) keen.push_back(other);
	if (join(keen, false)) return true;

	bool sociable_hour = minute_of_day >= NO_ERRANDS_BEFORE && minute_of_day < NO_ERRANDS_AFTER;
	if (!sociable_hour && !on_the_way_to_hospital(rider)) return false;

	//A special journey, there and home again.
	auto ask = [&](size_t driver, double chance)
	{
		if (driver == asked.rider || !would_share(driver)) return false;
		int which = free_to_drive(driver, *agents[driver], places);
		if (which == NOWHERE || !rng::Chance(chance)) return false;
		trip errand{ (size_t)which, driver, m_people[driver].house, {} };
		if (!fit_in(errand, asked, rider_x, rider_y, places)) return false;
		car& one = m_cars[(size_t)which];
		one.taken_by = (int)driver;
		if (is_at(*agents[driver], places.at(one.place)))
		{
			about_to_go(errand);
			return true;
		}
		//it is down the street, so they walk to it first, with whoever they are taking if they are at home too
		traveller& at_the_wheel = m_people[driver], & passenger = m_people[asked.rider];
		at_the_wheel.walking_to = which;
		at_the_wheel.waited = 0;
		at_the_wheel.errand_for = (int)asked.rider;
		at_the_wheel.errand_x = rider_x;
		at_the_wheel.errand_y = rider_y;
		m_on_errands.push_back(driver);
		one.walking_along.clear();
		auto [x, y] = agents[driver]->get_location();
		if (x == rider_x && y == rider_y)
		{
			passenger.walking_to = which;
			passenger.at_the_car = false;
		}
		else
		{
			passenger.waiting_for = which;
			passenger.going_to = asked.to;
		}
		return true;
	};
	if (home != NOWHERE)
	{
		for (size_t person : m_lives_at[(size_t)home]) if (ask(person, m_settings.family_lifts)) return true;
	}
	if (friends.empty()) return false;
	size_t one_of_them = friends[(size_t)rng::Random_number(0, (int)friends.size())]; //people ask one friend, not all of them
	bool same_household = home != NOWHERE && m_people[one_of_them].house == home;
	return !same_household && behaviour.still_keen(asked.rider, one_of_them, m_minute) && ask(one_of_them, m_settings.friend_lifts);
}

void Cars::get_in(car& one, size_t person, Agent& agent, Places& places)
{
	if (!places.enter(one.place, agent, false)) return;
	if (one.taken_by == (int)person) return;
	bool family = m_people[person].house != NOWHERE && m_people[person].house == (int)one.house;
	(family ? m_family_lifts : m_friend_lifts)++;
}

void Cars::get_out(Agent& agent, uint32_t x, uint32_t y, Places& places, Enviroment& world)
{
	places.leave(agent);
	//the town keeps a list of who is standing on each square, so the move has to go through it
	world.edit_agent_location(std::make_pair(x, y), agent);
	traveller& who = m_people[agent.number()];
	who.going_to = NOWHERE;
	who.asked_about = NOWHERE; //whatever they do next is a new journey
}

void Cars::set_off(const trip& journey, Places& places, Enviroment& world, const std::vector<std::shared_ptr<Agent>>& agents)
{
	car& one = m_cars[journey.which_car];
	uint32_t start_x = places.at(one.place).x, start_y = places.at(one.place).y;
	bool at_home_before = at_home(one, places);
	one.full.clear();
	one.route = stops_for(journey, places);
	one.moving = true;
	m_parking.release(start_x, start_y, one.space, at_home_before);
	one.space = NOWHERE;
	one.left = one.counted_short = one.closed_off = one.no_space = false;
	m_journeys++;
	m_people[journey.driver].going_to = journey.to;
	get_in(one, journey.driver, *agents[journey.driver], places);
	for (const trip::lift& lift : journey.lifts)
	{
		m_people[lift.rider].going_to = lift.to;
		m_people[lift.rider].walking_to = NOWHERE;
		if (lift.x == start_x && lift.y == start_y) get_in(one, lift.rider, *agents[lift.rider], places);
		else m_people[lift.rider].waiting_for = (int)journey.which_car;
	}
	next_leg(journey.which_car, places, world);
}

//Points a stop at where the car would now have to stop for it. False if it is no use going on there from here.
bool Cars::aim(const car& one, car::stop& stop, bool last, uint32_t x, uint32_t y, const Places& places) const
{
	if (stop.place == NOWHERE) return drive(x, y, stop.x, stop.y) != Routes::NO_WAY; //somebody to pick up
	parking_place where = last ? space_for(x, y, stop.place, one, (size_t)one.taken_by, places) : set_down_at(x, y, places.at((size_t)stop.place));
	//where spaces are limited the car has to be put somewhere, even if it is out of the way
	if (by_way_of(x, y, stop.place, where, last && m_parking.limited(), places) < 0) return false;
	stop.x = where.x;
	stop.y = where.y;
	stop.walk_on = where.walk_on;
	stop.closed_off = where.closed_off;
	stop.space = where.space;
	return true;
}

//Heads for the next stop that there is still a reason to make, and that it can get nearer to.
void Cars::next_leg(size_t which, Places& places, Enviroment& world)
{
	car& one = m_cars[which];
	const Places::building& here = places.at(one.place);
	while (one.route.size() > 1)
	{
		car::stop& stop = one.route.front();
		bool picking_up = std::any_of(stop.gets_in.begin(), stop.gets_in.end(),
			[&](size_t rider) { return m_people[rider].waiting_for == (int)which; });
		bool setting_down = stop.place != NOWHERE && std::any_of(here.inside.begin(), here.inside.end(),
			[&](Agent* rider) { return (int)rider->number() != one.taken_by && m_people[rider->number()].going_to == stop.place; });
		if (picking_up || setting_down)
		{
			if (aim(one, stop, false, here.x, here.y, places)) break;
			//closed since they were told of it: nobody waits for the car any longer, and whoever is going there walks from here
			for (size_t rider : stop.gets_in) if (m_people[rider].waiting_for == (int)which) m_people[rider].waiting_for = NOWHERE;
			std::vector<Agent*> aboard = here.inside;
			for (Agent* rider : aboard)
			{
				if (stop.place != NOWHERE && (int)rider->number() != one.taken_by && m_people[rider->number()].going_to == stop.place)
				{
					walk_on(*rider, here, places, world);
					count_short(one);
				}
			}
		}
		one.route.erase(one.route.begin());
	}
	if (one.route.size() == 1 && !aim(one, one.route.front(), true, here.x, here.y, places))
	{
		take_it_home(which, places, world);
		return;
	}
	one.from_x = here.x;
	one.from_y = here.y;
	one.minutes_along = 0;
	one.leg_minutes = drive(here.x, here.y, one.route.front().x, one.route.front().y);
	one.another_way = {};
	one.cut_short = false;
}

void Cars::roads_changed(const Routes& before, const Places& places)
{
	for (size_t i = 0; i < m_people.size(); i++)
	{
		traveller& who = m_people[i];
		if (who.walking_to == NOWHERE || who.errand_for != NOWHERE) continue;
		int driver = m_cars[(size_t)who.walking_to].taken_by;
		if (driver != NOWHERE && m_people[(size_t)driver].errand_for != NOWHERE) continue;
		let_go(i, places); //it may no longer be worth it
		who.asked_about = NOWHERE;
	}
	bool slower = before.any_slower() || m_routes->any_slower();
	for (car& one : m_cars)
	{
		if (!one.moving) continue;
		car::stop& stop = one.route.front();
		vehicle_way as_it_was = one.another_way;
		if (as_it_was.legs.empty())
		{
			as_it_was = before.way_by_car(one.from_x, one.from_y, stop.x, stop.y);
			car::stop now = stop;
			bool last = one.route.size() == 1;
			bool same = !stop.walk_on || (aim(one, now, last, one.from_x, one.from_y, places) && now.x == stop.x && now.y == stop.y);
			if (same && m_routes->way_by_car(one.from_x, one.from_y, stop.x, stop.y).legs == as_it_was.legs) continue;
		}
		const vehicle_way rest = as_it_was.after((double)one.minutes_along / one.leg_minutes);
		vehicle_way way = rest;
		bool was_cut_short = one.cut_short, sent_round = false;
		one.cut_short = false;
		bool goes_on = m_routes->cut_at_open_junction(way, road_user::CAR);
		if (slower) m_routes->keep_pace(way, road_user::CAR); //from here, and not only from the next junction
		if (goes_on)
		{
			grid_square junction = way.at(1);
			one.cut_short = !aim(one, stop, one.route.size() == 1, junction.first, junction.second, places);
			if (!one.cut_short)
			{
				way.then(m_routes->way_by_car(junction.first, junction.second, stop.x, stop.y));
				sent_round = !slower || !way.same_streets(rest);
			}
		}
		//The change may be somewhere else. A car that is not yet following a way of its own still needs one, as where it is
		//is worked out from the whole of its way, and it may be the part behind it that has changed.
		if (slower && !one.another_way.legs.empty() && !was_cut_short && !one.cut_short && way.same_and_as_quick(rest)) continue;
		m_sent_round += sent_round;
		way.legs.push_back({ way.at(1), 0 }); //so that there is always at least one piece
		one.another_way = way;
		one.minutes_along = 0;
		one.leg_minutes = std::max(1u, (uint32_t)std::ceil(way.minutes()) + (one.cut_short ? 0 : TO_PARK));
	}
}

//Everybody out where they are, because there is nobody to drive. They go on some other way, and the car stays there
//until it is fetched.
void Cars::pull_over(size_t which, Places& places, Enviroment& world)
{
	car& one = m_cars[which];
	const Places::building& here = places.at(one.place);
	std::vector<Agent*> aboard = here.inside;
	for (Agent* agent : aboard) get_out(*agent, here.x, here.y, places, world);
	nobody_waits_for(which);
	park(one, NOWHERE, places);
}

void Cars::nobody_waits_for(size_t which)
{
	for (const car::stop& stop : m_cars[which].route)
	{
		for (size_t rider : stop.gets_in)
		{
			if (m_people[rider].waiting_for == (int)which) m_people[rider].waiting_for = NOWHERE;
		}
	}
}

//Gets someone out who has to walk the rest of the way, and does not look for another car to do it in.
void Cars::walk_on(Agent& agent, const Places::building& from, Places& places, Enviroment& world)
{
	int to = m_people[agent.number()].going_to;
	get_out(agent, from.x, from.y, places, world);
	m_people[agent.number()].asked_about = to;
}

//The space they were making for is taken. Whoever else was going there gets out here, and the driver tries the next.
void Cars::found_it_full(size_t which, Places& places, Enviroment& world)
{
	car& one = m_cars[which];
	const Places::building& here = places.at(one.place);
	const car::stop& stop = one.route.front();
	m_parking.turn_away(stop.space);
	one.full.push_back(stop.space);
	int (&known)[3] = m_people[(size_t)one.taken_by].found_full; //the newest first, and the oldest is forgotten
	std::copy_backward(std::begin(known), std::end(known) - 1, std::end(known));
	known[0] = stop.space;
	std::vector<Agent*> aboard = here.inside;
	for (Agent* agent : aboard)
	{
		if ((int)agent->number() == one.taken_by) continue;
		if (stop.walk_on) walk_on(*agent, here, places, world);
		else get_out(*agent, here.x, here.y, places, world);
	}
	next_leg(which, places, world);
}

//There is nowhere to park for where the driver is going, so they take the car home and go some other way. If they cannot do
//that either, it stays here.
void Cars::take_it_home(size_t which, Places& places, Enviroment& world)
{
	car& one = m_cars[which];
	const Places::building& here = places.at(one.place);
	traveller& driver = m_people[(size_t)one.taken_by];
	int to = one.route.front().place;
	if (!m_parking.limited() || to == (int)one.house || drive(here.x, here.y, one.own_x, one.own_y) == Routes::NO_WAY)
	{
		go_no_further(which, places, world);
		return;
	}
	std::vector<Agent*> aboard = here.inside;
	for (Agent* agent : aboard) if ((int)agent->number() != one.taken_by) walk_on(*agent, here, places, world);
	driver.not_by_car = to;
	driver.on_the_way_without = true;
	driver.going_to = (int)one.house;
	m_troubles.gone_home++;
	one.route = { { one.own_x, one.own_y, (int)one.house } };
	next_leg(which, places, world);
}

//Parks where the car is, because closed roads let it get no nearer to where its driver is going.
void Cars::go_no_further(size_t which, Places& places, Enviroment& world)
{
	car& one = m_cars[which];
	const Places::building& here = places.at(one.place);
	std::vector<Agent*> aboard = here.inside;
	for (Agent* agent : aboard) walk_on(*agent, here, places, world);
	nobody_waits_for(which);
	count_short(one);
	one.closed_off = true;
	park(one, NOWHERE, places);
	one.left = !at_home(one, places);
	if (!one.left) one.taken_by = NOWHERE;
}

void Cars::drive_on(size_t which, Places& places, Enviroment& world, const std::vector<std::shared_ptr<Agent>>& agents)
{
	car& one = m_cars[which];
	Agent& driver = *agents[(size_t)one.taken_by];
	if (driver.get_inside() != (int)one.place || !fit_to_drive(driver))
	{
		pull_over(which, places, world);
		return;
	}

	car::stop stop = one.route.front();
	one.minutes_along++;
	m_troubles.searching += !one.full.empty();
	double how_far = std::min(1.0, (double)one.minutes_along / one.leg_minutes);
	auto [x, y] = one.another_way.legs.empty() ? m_routes->along_the_drive(one.from_x, one.from_y, stop.x, stop.y, how_far) : one.another_way.at(how_far);
	places.move(one.place, x, y);
	if (one.minutes_along < one.leg_minutes) return;
	if (one.cut_short)
	{
		next_leg(which, places, world);
		return;
	}

	bool last = one.route.size() == 1;
	if (last && stop.space != NOWHERE && stop.space != one.own_space && m_parking.groups()[(size_t)stop.space].full())
	{
		found_it_full(which, places, world);
		return;
	}
	std::vector<Agent*> aboard = places.at(one.place).inside;
	for (Agent* agent : aboard)
	{
		if (!last && (agent == &driver || m_people[agent->number()].going_to != stop.place)) continue;
		if (!stop.walk_on)
		{
			get_out(*agent, stop.x, stop.y, places, world);
			continue;
		}
		walk_on(*agent, places.at(one.place), places, world);
		if (stop.closed_off) count_short(one);
		if (last) m_troubles.walking += (size_t)m_routes->walk_minutes(stop.x, stop.y, places.at((size_t)stop.place).x, places.at((size_t)stop.place).y);
	}
	for (size_t rider : stop.gets_in)
	{
		if (m_people[rider].waiting_for != (int)which) continue;
		m_people[rider].waiting_for = NOWHERE;
		if (alive(*agents[rider]) && is_at(*agents[rider], places.at(one.place))) get_in(one, rider, *agents[rider], places);
	}
	if (!last)
	{
		one.route.erase(one.route.begin());
		next_leg(which, places, world);
		return;
	}
	one.closed_off = stop.closed_off;
	park(one, stop.space, places);
	one.left = stop.walk_on;
	if (stop.place == (int)one.house && at_home(one, places)) //and anyone at home can have it
	{
		one.taken_by = NOWHERE;
		one.left = false;
	}
}

void Cars::run_cars(Places& places, Enviroment& world, const Behaviour& behaviour,
	const std::vector<std::shared_ptr<Agent>>& agents, int minute_of_day)
{
	if (m_cars.empty()) return;
	for (size_t i = 0; i < m_cars.size(); i++)
	{
		if (!m_cars[i].moving) continue;
		drive_on(i, places, world, agents);
		size_t aboard = places.at(m_cars[i].place).inside.size();
		if (aboard > 1) m_troubles.sharing_a_car += aboard;
	}
	std::erase_if(m_on_errands, [&](size_t driver)
	{
		if (m_people[driver].errand_for != NOWHERE && !fit_to_drive(*agents[driver])) drop_errand(driver, places);
		return m_people[driver].errand_for == NOWHERE;
	});

	//Someone may have died, or fallen ill, since they picked up the keys.
	for (const trip& journey : m_setting_off) m_people[journey.driver].setting_off = NOWHERE;
	std::erase_if(m_setting_off, [&](const trip& journey)
	{
		if (fit_to_drive(*agents[journey.driver])) return false;
		car& one = m_cars[journey.which_car];
		if (at_home(one, places)) one.taken_by = NOWHERE;
		return true;
	});
	for (size_t i = 0; i < m_setting_off.size(); i++) m_people[m_setting_off[i].driver].setting_off = (int)i;
	for (const request& asked : m_asking)
	{
		if (alive(*agents[asked.rider])) find_a_lift(asked, places, behaviour, agents, minute_of_day);
	}
	for (const trip& journey : m_setting_off)
	{
		m_people[journey.driver].setting_off = NOWHERE;
		set_off(journey, places, world, agents);
	}
	m_setting_off.clear();
	m_asking.clear();

	if (minute_of_day == FETCHED_HOME_AT) clear_the_streets(places, agents);
}

//A car whose driver was taken to hospital from it, or died, does not stand there for ever. Fetching it is not modelled: it is
//simply home the next morning, or the first that the roads are open. So is one that stands where it may not, or if it
//cannot be got home it is in the nearest space it can be got to. A driver who left theirs somewhere and is fit to walk back to it
//does that instead, when they next want it.
void Cars::clear_the_streets(Places& places, const std::vector<std::shared_ptr<Agent>>& agents)
{
	for (traveller& who : m_people)
	{
		who.not_by_car = NOWHERE;
		who.on_the_way_without = false;
		std::fill(std::begin(who.found_full), std::end(who.found_full), NOWHERE);
	}
	for (car& one : m_cars)
	{
		if (one.moving || one.taken_by == NOWHERE) continue;
		const Agent& keeper = *agents[(size_t)one.taken_by];
		if (at_home(one, places)) //they were on their way to it, and may still be
		{
			if (!fit_to_drive(keeper)) one.taken_by = NOWHERE;
			continue;
		}
		if (alive(keeper) && is_at(keeper, places.at(one.place))) continue; //at work on the night shift, say
		if (one.left && fit_to_drive(keeper) && !one.no_space) continue;
		const Places::building& stands = places.at(one.place);
		if (drive(stands.x, stands.y, one.own_x, one.own_y) == Routes::NO_WAY)
		{
			if (!one.no_space) continue;
			int which = m_parking.nearest_free(stands.x, stands.y, std::numeric_limits<double>::infinity(), [&](uint32_t which)
			{
				return drive(stands.x, stands.y, m_parking.groups()[which].x, m_parking.groups()[which].y) != Routes::NO_WAY;
			});
			if (which == NOWHERE) continue; //until tomorrow night
			m_parking.release(stands.x, stands.y, NOWHERE, false);
			places.move(one.place, m_parking.groups()[(size_t)which].x, m_parking.groups()[(size_t)which].y);
			one.no_space = false;
			one.left = true;
			park(one, which, places);
			continue;
		}
		m_parking.release(stands.x, stands.y, one.space, false);
		one.no_space = one.left = one.closed_off = false;
		places.move(one.place, one.own_x, one.own_y);
		park(one, one.own_space, places);
		one.taken_by = NOWHERE;
	}
}
