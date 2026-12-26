#include "Cars.h"

#include <algorithm>
#include <cmath>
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
	bool on_the_way_to_hospital(const Agent& agent) { return agent.needs_care() && agent.ready_for_care(); }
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

	m_people.resize(population.people.size());
	m_lives_at.resize(places.count());
	m_kept_at.resize(places.count());
	for (size_t i = 0; i < m_people.size(); i++)
	{
		int house = population.people[i].house;
		if (house == NOWHERE) continue;
		m_people[i].house = (int)population.houses[(size_t)house];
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
		for (int i = 0; i < how_many; i++)
		{
			car one;
			one.house = house;
			one.place = places.add_car(m_settings.seats);
			places.move(one.place, places.at(house).x, places.at(house).y);
			m_parking.claim(places.at(house).x, places.at(house).y);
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

//Where a car that is here stops for somebody going there. This is the only place that decides it.
Cars::parking_place Cars::parking_for(uint32_t x, uint32_t y, const Places::building& there) const
{
	parking_place where{ true, there.x, there.y, false };
	if (m_park_at) std::tie(where.x, where.y) = m_park_at(there);
	where.walk_on = where.x != there.x || where.y != there.y;
	if (drive(x, y, where.x, where.y) != Routes::NO_WAY) return where;
	grid_square nearest;
	where.any = m_routes->nearest_parking(x, y, there.x, there.y, nearest);
	if (where.any) std::tie(where.x, where.y) = nearest;
	where.walk_on = true;
	return where;
}

//Minutes from where the car is to where somebody is going, with any walk at the end. Negative if it cannot get nearer, or
//not by enough to beat walking the whole way.
double Cars::door_to_door(uint32_t x, uint32_t y, const Places::building& there, parking_place* where) const
{
	parking_place stops = parking_for(x, y, there);
	if (where) *where = stops;
	if (!stops.any) return -1;
	double minutes = drive(x, y, stops.x, stops.y);
	if (!stops.walk_on) return minutes;
	minutes += m_routes->walk_minutes(stops.x, stops.y, there.x, there.y);
	return minutes < m_routes->walk_minutes(x, y, there.x, there.y) ? minutes : -1;
}

double Cars::going_back_for_it(uint32_t x, uint32_t y, const car& one, const Places::building& there, const Places& places) const
{
	const Places::building& stands = places.at(one.place);
	double minutes = door_to_door(stands.x, stands.y, there);
	return minutes < 0 ? -1 : m_routes->walk_minutes(x, y, stands.x, stands.y) + 1 + minutes;
}

//The car this person left somewhere, if going there by way of it is quicker than walking. They go a little out of their way
//to bring it home.
int Cars::worth_going_back_for(size_t person, uint32_t x, uint32_t y, int where, const Places& places) const
{
	const traveller& who = m_people[person];
	if (!who.drives || who.house == NOWHERE) return NOWHERE;
	const Places::building& there = places.at((size_t)where);
	for (size_t which : m_kept_at[(size_t)who.house])
	{
		const car& one = m_cars[which];
		if (one.taken_by != (int)person || one.moving || !one.left) continue;
		double minutes = going_back_for_it(x, y, one, there, places);
		double most = m_routes->walk_minutes(x, y, there.x, there.y) + (where == who.house ? m_settings.out_of_their_way : 0);
		return minutes >= 0 && minutes < most ? (int)which : NOWHERE;
	}
	return NOWHERE;
}

bool Cars::at_home(const car& one, const Places& places) const
{
	return places.at(one.place).x == places.at(one.house).x && places.at(one.place).y == places.at(one.house).y;
}

//Gives a car that has stopped a space where it is.
void Cars::park(car& one, const Places& places)
{
	one.route.clear();
	one.moving = false;
	m_parking.claim(places.at(one.place).x, places.at(one.place).y);
}

void Cars::count_short(car& one)
{
	m_parked_short += !one.counted_short;
	one.counted_short = true;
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
		if (m_cars[which].taken_by == NOWHERE && is_at(agent, places.at(m_cars[which].place))) return (int)which;
	}
	return NOWHERE;
}

bool Cars::would_ask_for_a_lift(uint32_t x, uint32_t y, const Places::building& there) const
{
	return !m_cars.empty() && (m_routes->walk_at_least(x, y, there.x, there.y) > m_settings.furthest_walk //which saves finding the way
		|| m_routes->walk_at_a_glance(x, y, there.x, there.y) > m_settings.furthest_walk);
}

double Cars::minutes_with_the_car(size_t person, const Places::building& from, const Places::building& to, const Places& places) const
{
	if (m_cars.empty() || m_people[person].house == NOWHERE) return -1;
	for (size_t which : m_kept_at[(size_t)m_people[person].house])
	{
		if (m_cars[which].taken_by != (int)person) continue;
		if (m_cars[which].left)
		{
			double minutes = going_back_for_it(from.x, from.y, m_cars[which], to, places);
			return minutes < m_routes->walk_minutes(from.x, from.y, to.x, to.y) ? minutes : -1;
		}
		double minutes = door_to_door(from.x, from.y, to);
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
			double from_there = door_to_door(last.x, last.y, there);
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
		return which == NOWHERE ? -1 : going_back_for_it(x, y, m_cars[(size_t)which], there, places);
	}
	if (!would_ask_for_a_lift(x, y, there) && m_cars[(size_t)which].taken_by != (int)person) return -1;
	double minutes = door_to_door(x, y, there);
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
	if (who.waiting_for != NOWHERE)
	{
		if (who.going_to == wanted) return NOWHERE;
		who.waiting_for = NOWHERE; //they have changed their minds, and the car will find nobody there
	}
	if (wanted == NOWHERE || inside == wanted || is_at(agent, places.at((size_t)wanted)))
	{
		who.asked_about = who.walking_to = NOWHERE;
		return wanted;
	}
	if (who.asked_about != wanted) who.walking_to = NOWHERE;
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
			m_walks_back++;
			return (int)m_cars[(size_t)which].place;
		}
	}
	if (which != NOWHERE && (far || m_cars[(size_t)which].taken_by == (int)person))
	{
		car& one = m_cars[(size_t)which];
		if (door_to_door(x, y, there) >= 0)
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
		m_not_driven++;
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
		who.walking_to = who.asked_about = NOWHERE;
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
	if (!fit_to_drive(agent)) return think_again();
	if (!there) return (int)one.place;
	bool someone_coming = std::any_of(one.walking_along.begin(), one.walking_along.end(),
		[&](size_t rider) { return m_people[rider].walking_to == which && !m_people[rider].at_the_car; });
	return someone_coming && who.waited++ < WAIT_AT_THE_CAR ? NOWHERE : think_again();
}

//The stops a journey would make: everyone picked up, then everyone set down, then the driver's own destination.
std::vector<Cars::car::stop> Cars::stops_for(const trip& journey, const Places& places) const
{
	const Places::building& start = places.at(m_cars[journey.which_car].place);
	std::vector<car::stop> stops;
	auto then_to = [&](int place)
	{
		const Places::building& there = places.at((size_t)place);
		parking_place where = stops.empty() ? parking_for(start.x, start.y, there) : parking_for(stops.back().x, stops.back().y, there);
		stops.push_back({ where.x, where.y, place, {}, where.walk_on });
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
		then_to(lift.to);
	}
	then_to(journey.to);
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
	if (door_to_door(x, y, places.at((size_t)asked.to)) < 0) return false; //they would do as well to walk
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

//Someone at home with a car outside it, awake, and with nothing better to do, who could run somebody about.
int Cars::free_to_drive(size_t person, const Agent& agent, const Places& places) const
{
	const traveller& who = m_people[person];
	if (!who.drives || who.house == NOWHERE || who.wants != who.house || agent.get_inside() != who.house) return NOWHERE;
	if (who.waiting_for != NOWHERE) return NOWHERE;
	int which = car_to_hand(person, agent, places);
	return which != NOWHERE && m_cars[(size_t)which].taken_by == NOWHERE ? which : NOWHERE;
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
			const Places::building& there = places.at((size_t)asked.to);
			double minutes = going_back_for_it(rider_x, rider_y, m_cars[(size_t)which], there, places);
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
	if (join(friends, false)) return true;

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
		m_cars[(size_t)which].taken_by = (int)driver;
		about_to_go(errand);
		return true;
	};
	if (home != NOWHERE)
	{
		for (size_t person : m_lives_at[(size_t)home]) if (ask(person, m_settings.family_lifts)) return true;
	}
	if (friends.empty()) return false;
	size_t one_of_them = friends[(size_t)rng::Random_number(0, (int)friends.size())]; //people ask one friend, not all of them
	bool same_household = home != NOWHERE && m_people[one_of_them].house == home;
	return !same_household && ask(one_of_them, m_settings.friend_lifts);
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
	one.route = stops_for(journey, places);
	one.moving = true;
	one.left = one.counted_short = false;
	m_parking.release(start_x, start_y);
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
bool Cars::aim(car::stop& stop, uint32_t x, uint32_t y, const Places& places) const
{
	if (stop.place == NOWHERE) return drive(x, y, stop.x, stop.y) != Routes::NO_WAY; //somebody to pick up
	parking_place where;
	if (door_to_door(x, y, places.at((size_t)stop.place), &where) < 0) return false;
	stop.x = where.x;
	stop.y = where.y;
	stop.walk_on = where.walk_on;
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
			if (aim(stop, here.x, here.y, places)) break;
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
	if (one.route.size() == 1 && !aim(one.route.front(), here.x, here.y, places))
	{
		go_no_further(which, places, world);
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
	for (traveller& who : m_people)
	{
		if (who.walking_to != NOWHERE) who.walking_to = who.asked_about = NOWHERE; //it may no longer be worth it
	}
	for (car& one : m_cars)
	{
		if (!one.moving) continue;
		car::stop& stop = one.route.front();
		vehicle_way as_it_was = one.another_way;
		if (as_it_was.legs.empty())
		{
			as_it_was = before.way_by_car(one.from_x, one.from_y, stop.x, stop.y);
			car::stop now = stop;
			bool same = !stop.walk_on || (aim(now, one.from_x, one.from_y, places) && now.x == stop.x && now.y == stop.y);
			if (same && m_routes->way_by_car(one.from_x, one.from_y, stop.x, stop.y).legs == as_it_was.legs) continue;
		}
		vehicle_way way = as_it_was.after((double)one.minutes_along / one.leg_minutes);
		one.cut_short = false;
		if (m_routes->cut_at_open_junction(way, road_user::CAR))
		{
			grid_square junction = way.at(1);
			one.cut_short = !aim(stop, junction.first, junction.second, places);
			if (!one.cut_short)
			{
				way.then(m_routes->way_by_car(junction.first, junction.second, stop.x, stop.y));
				m_sent_round++;
			}
		}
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
	park(one, places);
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

//Parks where the car is, because closed roads let it get no nearer to where its driver is going.
void Cars::go_no_further(size_t which, Places& places, Enviroment& world)
{
	car& one = m_cars[which];
	const Places::building& here = places.at(one.place);
	std::vector<Agent*> aboard = here.inside;
	for (Agent* agent : aboard) walk_on(*agent, here, places, world);
	nobody_waits_for(which);
	count_short(one);
	park(one, places);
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
		count_short(one);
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
	park(one, places);
	one.left = stop.walk_on;
	if (stop.place == (int)one.house && !one.left) one.taken_by = NOWHERE; //home, and anyone can have it
}

void Cars::run_cars(Places& places, Enviroment& world, const Behaviour& behaviour,
	const std::vector<std::shared_ptr<Agent>>& agents, int minute_of_day)
{
	if (m_cars.empty()) return;
	for (size_t i = 0; i < m_cars.size(); i++)
	{
		if (m_cars[i].moving) drive_on(i, places, world, agents);
	}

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

	//A car whose driver was taken to hospital from it, or died, does not stand there for ever. Fetching it is not
	//modelled: it is simply home the next morning, or the first that the roads are open. A driver who left it somewhere and is
	//fit to walk back to it does that instead, when they next want it.
	if (minute_of_day != FETCHED_HOME_AT) return;
	for (car& one : m_cars)
	{
		if (one.moving || one.taken_by == NOWHERE) continue;
		const Agent& keeper = *agents[(size_t)one.taken_by];
		if (alive(keeper) && is_at(keeper, places.at(one.place))) continue; //at work on the night shift, say
		if (one.left && fit_to_drive(keeper)) continue;
		const Places::building& stands = places.at(one.place), & home = places.at(one.house);
		if (drive(stands.x, stands.y, home.x, home.y) == Routes::NO_WAY) continue;
		m_parking.release(stands.x, stands.y);
		m_parking.claim(home.x, home.y);
		one.left = false;
		places.move(one.place, places.at(one.house).x, places.at(one.house).y);
		one.taken_by = NOWHERE;
	}
}
