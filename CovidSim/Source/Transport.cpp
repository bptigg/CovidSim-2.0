#include "Transport.h"

#include <algorithm>
#include <cmath>
#include <optional>

namespace
{
	//How often one comes. An assumption; how fast they go is in Routes.cpp.
	uint32_t minutes_between_vehicles(transport_type type)
	{
		switch (type)
		{
		case transport_type::LIGHT_RAIL: return 8;
		case transport_type::RAPID_TRANSIT: return 5;
		case transport_type::TRAIN: return 30;
		default: return 10;
		}
	}

	const uint32_t DWELL = 1;                //minutes a vehicle waits at each stop
	const double FURTHEST_WALK_TO_A_STOP = 25; //minutes, at a glance; further than this and people would rather walk the whole way
	const size_t MOST_STATIONS_TO_ROUTE = 300; //beyond this, working out every route would cost more than it saves
}

Transport::Transport(const scenario& town, Places& places, const Routes& routes)
	: m_routes(&routes),
	m_reckons(town.travel.leave_in_time || town.travel.leave_early_for_work)
{
	m_record = RideRecord(town.people, town.lines.size(), town.stations.size());
	m_first_station = town.buildings.size();
	m_station_number.assign(places.count(), -1);
	for (size_t i = 0; i < places.count(); i++)
	{
		if (places.at(i).station)
		{
			m_station_number[i] = (int)m_stations.size();
			m_stations.push_back(i);
		}
	}

	//Each scenario line becomes a line of stops, with the time between them from the distance and the speed.
	for (const scenario_line& from : town.lines)
	{
		if (from.stops.size() < 2) continue;
		line along;
		along.type = from.type;
		along.number = (int)(&from - town.lines.data());
		along.loop = from.loop;
		along.headway = minutes_between_vehicles(from.type);
		along.vehicle_capacity = usual_room(from.type);
		for (uint32_t stop : from.stops)
		{
			//the scenario numbers stations among themselves, and the simulation counts buildings first
			if (stop >= town.stations.size()) continue;
			along.stops.push_back({ town.buildings.size() + stop, 0, along.stops.size() });
		}
		if (along.stops.size() < 2) continue;

		for (size_t i = 0; i < along.stops.size(); i++)
		{
			size_t next = (i + 1) % along.stops.size();
			if (next == 0 && !along.loop) break; //the last stop of a line that turns round has nothing after it
			const Places::building& here = places.at(along.stops[i].station);
			const Places::building& there = places.at(along.stops[next].station);
			along.stops[i].minutes_to_next = routes.ride_minutes(along.type, here.x, here.y, there.x, there.y);
		}
		along.as_drawn = along.stops;
		m_lines.push_back(along);
	}

	//Enough vehicles to come round as often as the line promises, spread evenly along it.
	for (size_t which = 0; which < m_lines.size(); which++)
	{
		const line& along = m_lines[which];
		if (town.travel.real_speeds)
		{
			//One vehicle runs the whole line, and each of the others starts where it would be so many minutes on.
			uint32_t round = round_trip(along), how_many = (round + along.headway - 1) / along.headway;
			vehicle first;
			first.which_line = which;
			first.waiting_at_stop = true;
			for (uint32_t minute = 0, sent_out = 0; sent_out < how_many; minute++)
			{
				if (minute == (uint32_t)((uint64_t)round * sent_out / how_many))
				{
					vehicle one = first;
					one.place = places.add_vehicle(along.type, along.vehicle_capacity);
					auto [x, y] = where_it_is(one, places);
					places.move(one.place, x, y);
					m_vehicles.push_back(one);
					m_vehicle_places.push_back(one.place);
					sent_out++;
				}
				drive_on(first);
			}
			continue;
		}

		//As it was before: all those due to start on the way back begin at the far end together, and stay together.
		uint32_t round_trip = 0;
		for (const stop_on_line& stop : along.stops) round_trip += stop.minutes_to_next + DWELL;
		if (!along.loop) round_trip *= 2; //out and back again
		uint32_t how_many = std::max(1u, round_trip / std::max(1u, along.headway));

		for (uint32_t i = 0; i < how_many; i++)
		{
			vehicle one;
			one.which_line = which;
			one.place = places.add_vehicle(along.type, along.vehicle_capacity);
			//start them spaced out along the route, so they do not all arrive together
			uint32_t start_at = (uint32_t)((uint64_t)round_trip * i / how_many);
			uint32_t gone = 0;
			size_t stop = 0;
			bool forwards = true;
			while (true)
			{
				uint32_t this_leg = along.stops[stop].minutes_to_next + DWELL;
				if (gone + this_leg > start_at || this_leg == DWELL) break;
				gone += this_leg;
				if (forwards && (stop + 1 < along.stops.size() || along.loop)) stop = (stop + 1) % along.stops.size();
				else if (!along.loop) { forwards = !forwards; }
			}
			one.leg = stop;
			one.forwards = forwards;
			one.minutes_along = start_at - gone;
			one.waiting_at_stop = one.minutes_along == 0;
			places.move(one.place, places.at(along.stops[stop].station).x, places.at(along.stops[stop].station).y);
			m_vehicles.push_back(one);
			m_vehicle_places.push_back(one.place);
		}
	}

	find_longest_waits();
	work_out_routes();
	m_journeys.resize(town.people);
}

//Works out the quickest way between every pair of stations, and which line to take first.
void Transport::work_out_routes()
{
	size_t count = m_stations.size();
	if (count == 0 || count > MOST_STATIONS_TO_ROUTE || m_lines.empty())
	{
		m_stations.clear();
		m_station_number.assign(m_station_number.size(), -1);
		m_ways = transit_network();
		return;
	}
	std::vector<transit_network::line> lines;
	for (const line& along : m_lines)
	{
		lines.push_back({ {}, along.loop, along.usual_wait() });
		if (!along.running || !along.any_vehicles) continue;
		for (const stop_on_line& stop : along.stops) lines.back().stops.push_back({ m_station_number[stop.station], stop.minutes_to_next, stop.minutes_back });
	}
	m_ways = transit_network(count, lines, DWELL, m_reckons);
}

void Transport::forget_journey(size_t person)
{
	m_journeys[person] = journey();
}

void Transport::goes_by_car(size_t person)
{
	m_record.by_car(person);
	forget_journey(person);
}

bool Transport::waiting_at_stop(size_t person, const Agent& agent) const
{
	return m_journeys[person].catch_it_at != NOWHERE && agent.get_inside() == m_journeys[person].catch_it_at;
}

void Transport::note_death(const Agent& agent)
{
	m_record.lost(agent.number(), waiting_at_stop(agent.number(), agent));
}

void Transport::note_infections(const std::vector<Agent*>& caught_it, uint32_t minute_count, const Places& places)
{
	for (const Agent* agent : caught_it)
	{
		if (agent->get_inside() == NOWHERE) continue;
		size_t inside = (size_t)agent->get_inside();
		const Places::building& here = places.at(inside);
		if (here.car || (!here.station && !here.vehicle)) continue;

		RideRecord::infection one;
		one.minute = minute_count;
		one.person = agent->number();
		one.staff = agent->working_here();
		if (here.station)
		{
			one.stop = stop_number(inside);
			if (!one.staff && waiting_at_stop(one.person, *agent)) one.line = m_lines[(size_t)m_journeys[one.person].on_line].number;
		}
		else
		{
			one.vehicle = (int)(std::find(m_vehicle_places.begin(), m_vehicle_places.end(), inside) - m_vehicle_places.begin());
			const vehicle& aboard = m_vehicles[(size_t)one.vehicle];
			const line& along = m_lines[aboard.which_line];
			one.line = along.number;
			one.stop = stop_number(last_called_at(aboard));
		}
		m_record.caught(one);
	}
}

//The stations to get on and off at that make the journey quickest, if any do.
Transport::route Transport::best_route(uint32_t x, uint32_t y, int wanted, const Places& places) const
{
	route best;
	if (m_stations.empty() || wanted == NOWHERE) return best;

	const Places::building& destination = places.at((size_t)wanted);
	auto walk_between = [this](uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2)
	{
		return m_reckons ? m_routes->walk_minutes(x1, y1, x2, y2) : m_routes->walk_at_a_glance(x1, y1, x2, y2);
	};
	double on_foot = walk_between(x, y, destination.x, destination.y);

	//The nearest station worth walking to
	int start_station = -1;
	double walk_to_start = FURTHEST_WALK_TO_A_STOP;
	for (size_t i = 0; i < m_stations.size(); i++)
	{
		const Places::building& stop = places.at(m_stations[i]);
		if (m_routes->walk_at_least(x, y, stop.x, stop.y) >= walk_to_start) continue;
		double walk = m_routes->walk_at_a_glance(x, y, stop.x, stop.y);
		if (walk < walk_to_start)
		{
			walk_to_start = walk;
			start_station = (int)i;
		}
	}
	if (start_station < 0) return best;

	//And the station to get off at: the one that makes the whole journey quickest
	int finish_station = -1;
	double best_total = on_foot;
	const Places::building& start = places.at(m_stations[(size_t)start_station]);
	double walk_on = walk_between(x, y, start.x, start.y);
	for (size_t i = 0; i < m_stations.size(); i++)
	{
		uint32_t ride = m_ways.minutes((size_t)start_station, i);
		if (ride >= transit_network::NEVER) continue;
		const Places::building& stop = places.at(m_stations[i]);
		double at_least = m_routes->walk_at_least(stop.x, stop.y, destination.x, destination.y);
		if (at_least > FURTHEST_WALK_TO_A_STOP || walk_on + ride + at_least >= best_total) continue;
		double walk_off = m_routes->walk_at_a_glance(stop.x, stop.y, destination.x, destination.y);
		if (walk_off > FURTHEST_WALK_TO_A_STOP) continue;
		double total = walk_on + ride + walk_between(stop.x, stop.y, destination.x, destination.y);
		if (total < best_total)
		{
			best_total = total;
			finish_station = (int)i;
		}
	}
	if (finish_station < 0 || finish_station == start_station) return best;
	if (m_ways.first_line((size_t)start_station, (size_t)finish_station) < 0) return best;
	best.from = start_station;
	best.to = finish_station;
	return best;
}

double Transport::minutes_by(uint32_t x, uint32_t y, int where, const Places& places) const
{
	route going = best_route(x, y, where, places);
	if (going.from < 0) return -1;
	const Places::building& on = places.at(m_stations[(size_t)going.from]);
	const Places::building& off = places.at(m_stations[(size_t)going.to]);
	const Places::building& there = places.at((size_t)where);
	double minutes = m_routes->walk_minutes(x, y, on.x, on.y) + m_routes->walk_minutes(off.x, off.y, there.x, there.y);
	minutes += m_ways.minutes((size_t)going.from, (size_t)going.to);
	int aboard = -1;
	for (size_t step = (size_t)going.from; step != (size_t)going.to;)
	{
		int next = m_ways.first_stop(step, (size_t)going.to);
		int by = m_ways.first_line(step, (size_t)going.to);
		if (next < 0 || by < 0) return -1;
		const line& along = m_lines[(size_t)by];
		if (m_reckons) minutes += along.longest_wait - along.usual_wait(); //half of it is in the ride already
		else if (by != aboard) minutes += along.longest_wait;
		aboard = by;
		step = (size_t)next;
	}
	return minutes;
}

//Works out whether this person is better off catching something, and if so from where to where.
void Transport::plan(size_t person, int wanted, const Agent& agent, const Places& places)
{
	journey& going = m_journeys[person];
	going = journey();
	going.final_place = wanted;
	going.plan_again = false;

	auto [x, y] = agent.get_location();
	route best = best_route(x, y, wanted, places);
	if (best.from < 0)
	{
		m_record.finished(person); //any trip they were on ends here, and they walk the rest
		return;
	}
	size_t start_station = (size_t)best.from, finish_station = (size_t)best.to;

	//Which line to catch first, and where to change or get off
	int line_to_catch = m_ways.first_line(start_station, finish_station);
	size_t step = start_station;
	while (step != finish_station)
	{
		int next = m_ways.first_stop(step, finish_station);
		if (next < 0 || m_ways.first_line(step, finish_station) != line_to_catch) break;
		step = (size_t)next;
	}

	going.catch_it_at = (int)m_stations[start_station];
	going.on_line = line_to_catch;
	going.get_off_at = (int)m_stations[step];
	m_record.rides(person, wanted, m_lines[(size_t)line_to_catch].number, stop_number(m_stations[start_station]),
		stop_number(m_stations[finish_station]));
}

int Transport::where_next(size_t person, int wanted, const Agent& agent, const Places& places)
{
	journey& going = m_journeys[person];
	if (going.aboard)
	{
		return NOWHERE; //being carried; they get off when the vehicle reaches their stop
	}
	if (m_record.going_to(person) != NOWHERE && m_record.going_to(person) != wanted)
	{
		m_record.lost(person, waiting_at_stop(person, agent));
	}
	if (wanted == NOWHERE)
	{
		if (going.final_place != NOWHERE) forget_journey(person);
		return wanted;
	}
	if (going.final_place != wanted || going.plan_again)
	{
		plan(person, wanted, agent, places);
	}
	if (going.catch_it_at == NOWHERE)
	{
		return wanted; //walking all the way
	}
	return going.catch_it_at;
}

void Transport::set_down(size_t which_vehicle, size_t station, Places& places, Enviroment& world)
{
	const vehicle& one = m_vehicles[which_vehicle];
	const Places::building& stop = places.at(station);
	std::vector<Agent*> aboard = places.at(one.place).inside;
	for (Agent* rider : aboard)
	{
		journey& going = m_journeys[rider->number()];
		if (going.get_off_at != (int)station) continue;
		places.leave(*rider);
		//the town keeps a list of who is standing on each square, so the move has to go through it
		world.edit_agent_location(std::make_pair(stop.x, stop.y), *rider);
		going.aboard = false;
		m_record.set_down(rider->number(), stop_number(station));
		going.catch_it_at = NOWHERE;
		going.plan_again = true; //from here they walk on, or wait for another line
	}
}

bool Transport::goes_to(const vehicle& one, size_t station) const
{
	const line& along = m_lines[one.which_line];
	if (along.loop) return true;
	for (size_t i = 0; i < along.stops.size(); i++)
	{
		if (along.stops[i].station == station && (one.forwards ? i > one.leg : i < one.leg)) return true;
	}
	return false;
}

void Transport::take_up(size_t which_vehicle, size_t station, Places& places)
{
	const vehicle& one = m_vehicles[which_vehicle];
	std::vector<Agent*> waiting = places.at(station).inside;
	bool full = false;
	for (Agent* rider : waiting)
	{
		journey& going = m_journeys[rider->number()];
		if (going.aboard || going.catch_it_at != (int)station || going.on_line != (int)one.which_line) continue;
		if (m_reckons && !goes_to(one, (size_t)going.get_off_at)) continue;
		if (full || !places.enter(one.place, *rider, false))
		{
			full = true; //so the rest wait for the next one
			m_record.left_behind(m_lines[one.which_line].number, stop_number(station));
			continue;
		}
		going.aboard = true;
	}
}

//How far along the way from one stop to the next, as the square it is on.
std::pair<uint32_t, uint32_t> Transport::between_stops(const line& along, size_t from_station, size_t to_station, double how_far, const Places& places) const
{
	const Places::building& from = places.at(from_station);
	const Places::building& to = places.at(to_station);
	return m_routes->along_the_line(along.type, from.x, from.y, to.x, to.y, how_far);
}

std::pair<uint32_t, uint32_t> Transport::where_it_is(const vehicle& one, const Places& places) const
{
	const line& along = m_lines[one.which_line];
	uint32_t leg_minutes = minutes_of_leg(along, one);
	double how_far = one.waiting_at_stop || leg_minutes == 0 ? 0.0 : std::min(1.0, (double)one.minutes_along / leg_minutes);
	return between_stops(along, along.stops[one.leg].station, along.stops[next_stop(along, one)].station, how_far, places);
}

size_t Transport::next_stop(const line& along, const vehicle& one)
{
	size_t here = one.leg;
	if (along.loop) return (here + 1) % along.stops.size();
	if (one.forwards) return here + 1 >= along.stops.size() ? here : here + 1;
	return here == 0 ? 0 : here - 1;
}

uint32_t Transport::minutes_of_leg(const line& along, const vehicle& one)
{
	const stop_on_line& from = along.stops[along.loop || one.forwards ? one.leg : next_stop(along, one)];
	return along.loop || one.forwards || from.minutes_back == 0 ? from.minutes_to_next : from.minutes_back;
}

uint32_t Transport::round_trip(const line& along)
{
	uint32_t driving = 0, back = 0, stops = (uint32_t)along.stops.size();
	for (const stop_on_line& stop : along.stops)
	{
		driving += stop.minutes_to_next;
		back += stop.minutes_back == 0 ? stop.minutes_to_next : stop.minutes_back;
	}
	//a line that turns round takes a minute over it at each end, and lets people on again before it goes
	return along.loop ? driving + stops * DWELL : driving + back + 2 * (stops * DWELL + 1);
}

//Moves a vehicle on by a minute along its line, or has it wait at a stop.
bool Transport::drive_on(vehicle& one) const
{
	const line& along = m_lines[one.which_line];
	size_t here = one.leg;
	if (one.waiting_at_stop)
	{
		one.waiting_at_stop = false;
		one.minutes_along = 0;
		return true;
	}

	size_t next = next_stop(along, one);
	if (next == here)
	{
		//the end of a line that turns round
		one.forwards = !one.forwards;
		one.waiting_at_stop = true;
		return false;
	}
	one.minutes_along++;
	if (one.minutes_along >= minutes_of_leg(along, one))
	{
		one.leg = next;
		one.waiting_at_stop = true;
	}
	return false;
}

void Transport::run_vehicles(Places& places, Enviroment& world)
{
	for (size_t i = 0; i < m_vehicles.size(); i++)
	{
		vehicle& one = m_vehicles[i];
		m_minutes_aboard += places.at(one.place).inside.size();
		if (one.where != vehicle::straying::NOT)
		{
			stray(i, places, world);
			continue;
		}
		const line& along = m_lines[one.which_line];
		size_t here = one.leg, next = next_stop(along, one);
		uint32_t leg_minutes = minutes_of_leg(along, one);
		if (drive_on(one))
		{
			//at a stop: people off, then people on, then away
			set_down(i, along.stops[here].station, places, world);
			take_up(i, along.stops[here].station, places);
			continue;
		}
		if (next == here) continue;

		auto [x, y] = between_stops(along, along.stops[here].station, along.stops[next].station,
			leg_minutes == 0 ? 1.0 : std::min(1.0, (double)one.minutes_along / leg_minutes), places);
		places.move(one.place, x, y);
	}
	if (m_service_changed) work_out_service();
}

//Runs each line for long enough to see every vehicle come by, and notes the longest gap between one and the next.
void Transport::find_longest_waits()
{
	std::vector<std::vector<uint32_t>> comes_by(m_lines.size());
	for (vehicle one : m_vehicles)
	{
		const line& along = m_lines[one.which_line];
		uint32_t minutes = 0;
		if (one.where != vehicle::straying::NOT)
		{
			int back_at = one.where == vehicle::straying::ON_THE_WAY && one.makes_for != NOWHERE ? stop_called_at(along, (size_t)one.makes_for) : NOWHERE;
			if (back_at == NOWHERE) continue;
			minutes = one.way_minutes - one.minutes_along;
			one.leg = (size_t)back_at;
			one.waiting_at_stop = true;
			one.where = vehicle::straying::NOT;
		}
		while (!(one.leg == 0 && one.waiting_at_stop && (one.forwards || along.loop)))
		{
			drive_on(one);
			minutes++;
		}
		comes_by[one.which_line].push_back(minutes);
	}
	for (size_t which = 0; which < m_lines.size(); which++)
	{
		line& along = m_lines[which];
		std::vector<uint32_t>& times = comes_by[which];
		along.longest_wait = 0;
		along.any_vehicles = !times.empty();
		if (times.empty()) continue;
		std::sort(times.begin(), times.end());
		times.push_back(times.front() + round_trip(along)); //and the first of them comes round again
		for (size_t i = 1; i < times.size(); i++) along.longest_wait = std::max(along.longest_wait, times[i] - times[i - 1]);
	}
}

// What follows happens only while roads are closed, or as they reopen.

int Transport::stop_called_at(const line& along, size_t drawn) const
{
	if (!along.running) return NOWHERE;
	for (size_t i = 0; i < along.stops.size(); i++) if (along.stops[i].drawn == drawn) return (int)i;
	return NOWHERE;
}

size_t Transport::last_called_at(const vehicle& one) const
{
	const line& along = m_lines[one.which_line];
	return one.where == vehicle::straying::NOT ? along.stops[one.leg].station : along.as_drawn[one.called_at].station;
}

//Buses never cut across country to a stop because a road is closed, only where no road was ever laid.
bool Transport::can_drive(uint32_t x, uint32_t y, size_t station, const Places& places) const
{
	return m_routes->bus_road_between(x, y, places.at(station).x, places.at(station).y) != road_network::link::CLOSED;
}

//Where some stops are closed off from the others, the line keeps to the side that has the most of them.
void Transport::call_where_it_can(line& along, const Routes* laid, const Places& places)
{
	size_t count = along.as_drawn.size();
	std::vector<size_t> area(count), side(count), stops_on(count, 0); //each named after the first stop in it
	for (size_t i = 0; i < count; i++)
	{
		area[i] = side[i] = i;
		const Places::building& here = places.at(along.as_drawn[i].station);
		for (size_t j = 0; j < i; j++)
		{
			const Places::building& there = places.at(along.as_drawn[j].station);
			road_network::link link = m_routes->bus_road_between(here.x, here.y, there.x, there.y);
			if (link == road_network::link::NEVER_LAID) continue;
			area[i] = area[j];
			if (link != road_network::link::OPEN) continue;
			side[i] = side[j];
			break;
		}
		stops_on[side[i]]++;
	}
	std::vector<stop_on_line> calls_at;
	for (size_t i = 0; i < count; i++)
	{
		size_t best = side[i];
		for (size_t j = 0; j < count; j++) if (area[j] == area[i] && (stops_on[side[j]] > stops_on[best] || (stops_on[side[j]] == stops_on[best] && side[j] < best))) best = side[j];
		if (side[i] == best) calls_at.push_back(along.as_drawn[i]);
	}

	along.running = calls_at.size() == count || std::any_of(calls_at.begin(), calls_at.end(), [&](auto& stop) { return stop.station != calls_at[0].station; });
	along.stops = along.running ? calls_at : along.as_drawn;
	along.diverted = false;
	bool same_both_ways = m_routes->roads_for(road_user::BUS)->same_both_ways();
	for (size_t i = 0; along.running && i < along.stops.size(); i++)
	{
		size_t next = (i + 1) % along.stops.size();
		along.stops[i].minutes_to_next = along.stops[i].minutes_back = 0;
		if (next == 0 && !along.loop) break;
		const Places::building& here = places.at(along.stops[i].station);
		const Places::building& there = places.at(along.stops[next].station);
		along.stops[i].minutes_to_next = m_routes->ride_minutes(along.type, here.x, here.y, there.x, there.y);
		if (!same_both_ways && !along.loop) along.stops[i].minutes_back = m_routes->ride_minutes(along.type, there.x, there.y, here.x, here.y);
		if (along.stops[i].minutes_back == along.stops[i].minutes_to_next) along.stops[i].minutes_back = 0;
		bool neighbours = along.stops[next].drawn == (along.stops[i].drawn + 1) % count;
		if (!neighbours || along.diverted) continue;
		auto goes_round = [&](const Places::building& from, const Places::building& to)
		{
			return !m_routes->way_by_bus(from.x, from.y, to.x, to.y).same_streets(laid->way_by_bus(from.x, from.y, to.x, to.y));
		};
		if (!laid) along.diverted = along.stops[i].minutes_to_next != along.as_drawn[along.stops[i].drawn].minutes_to_next;
		else along.diverted = goes_round(here, there) || (!along.loop && goes_round(there, here));
	}
}

//The next stop in the direction it is going, or on the way back, that a bus could get to from here.
int Transport::next_that_it_can_reach(vehicle& one, uint32_t x, uint32_t y, bool only_if_called_at, const Places& places) const
{
	const line& along = m_lines[one.which_line];
	size_t count = along.as_drawn.size(), at = one.called_at;
	bool forwards = one.forwards;
	for (size_t tries = 0; tries < 2 * count + 2; tries++)
	{
		if (along.loop) at = (at + 1) % count;
		else if (forwards && at + 1 < count) at++;
		else if (!forwards && at > 0) at--;
		else { forwards = !forwards; continue; }
		if ((only_if_called_at && stop_called_at(along, at) == NOWHERE) || !can_drive(x, y, along.as_drawn[at].station, places)) continue;
		one.forwards = forwards;
		return (int)at;
	}
	return NOWHERE;
}

void Transport::follow(vehicle& one, vehicle_way way, int to) const
{
	way.legs.push_back({ way.at(1), 0 }); //so that there is always at least one piece
	one.where = vehicle::straying::ON_THE_WAY;
	one.waiting_at_stop = false;
	one.minutes_along = 0;
	one.way_minutes = std::max(1u, (uint32_t)std::ceil(way.minutes()));
	one.way = way;
	one.makes_for = to;
}

//Goes this way as far as the first junction with an open road, and from there to the next stop. If the line calls at none
//that can be reached, any other of its stops will do, so that people can get off. If it meets no such junction it was on a
//closed road all the way, and comes out at the far end.
void Transport::go_by_way_of(vehicle& one, vehicle_way way, int otherwise_to, const Places& places) const
{
	bool goes_on = m_routes->cut_at_open_junction(way, road_user::BUS);
	if (m_slower) m_routes->keep_pace(way, road_user::BUS); //from here, and not only from the next junction
	if (goes_on)
	{
		auto [x, y] = way.at(1);
		otherwise_to = next_that_it_can_reach(one, x, y, true, places);
		if (otherwise_to == NOWHERE) otherwise_to = next_that_it_can_reach(one, x, y, false, places);
		if (otherwise_to != NOWHERE)
		{
			const Places::building& stop = places.at(m_lines[one.which_line].as_drawn[(size_t)otherwise_to].station);
			way.then(m_routes->way_by_bus(x, y, stop.x, stop.y));
		}
	}
	follow(one, way, otherwise_to);
}

//Fits a vehicle to its line as it is now, from wherever the change found it.
void Transport::adapt(vehicle& one, const line& as_it_was, const Routes& before, const Places& places) const
{
	const line& along = m_lines[one.which_line];
	auto back_in_service_at = [&](size_t drawn)
	{
		int position = stop_called_at(along, drawn);
		if (position == NOWHERE) return false;
		one.leg = (size_t)position;
		one.where = vehicle::straying::NOT;
		return true;
	};
	auto place_of = [&](size_t drawn) -> const Places::building& { return places.at(along.as_drawn[drawn].station); };

	switch (one.where)
	{
	case vehicle::straying::STANDING:
	{
		uint32_t x = places.at(one.place).x, y = places.at(one.place).y;
		const Places::building& stop = place_of(one.called_at);
		if (stop.x == x && stop.y == y && back_in_service_at(one.called_at)) { one.waiting_at_stop = true; return; }
		int to = next_that_it_can_reach(one, x, y, true, places);
		if (to != NOWHERE) follow(one, m_routes->way_by_bus(x, y, place_of((size_t)to).x, place_of((size_t)to).y), to);
		return;
	}
	case vehicle::straying::AT_A_LOST_STOP:
		if (back_in_service_at(one.called_at)) one.waiting_at_stop = true;
		return;
	case vehicle::straying::ON_THE_WAY:
	{
		const vehicle was = one;
		const vehicle_way rest = one.way.after((double)one.minutes_along / one.way_minutes);
		go_by_way_of(one, rest, one.makes_for, places);
		if (m_slower && one.makes_for == was.makes_for && one.way.same_and_as_quick(rest)) one = was; //it was slowed down, or not, somewhere else
		return;
	}
	case vehicle::straying::NOT:
		break;
	}

	size_t from = as_it_was.stops[one.leg].drawn, to = as_it_was.stops[next_stop(as_it_was, one)].drawn;
	one.called_at = from;
	if (one.waiting_at_stop || to == from)
	{
		if (!back_in_service_at(from)) one.where = vehicle::straying::AT_A_LOST_STOP;
		return;
	}
	const Places::building& here = place_of(from), & there = place_of(to);
	vehicle_way way = before.way_by_bus(here.x, here.y, there.x, there.y);
	double share = (double)one.minutes_along / std::max(1u, minutes_of_leg(as_it_was, one));
	if (way.legs == m_routes->way_by_bus(here.x, here.y, there.x, there.y).legs && back_in_service_at(from))
	{
		if (along.stops[next_stop(along, one)].drawn == to) return; //nothing has changed for it
	}
	go_by_way_of(one, way.after(share), (int)to, places);
}

void Transport::roads_changed(const Routes& before, Places& places, Enviroment& world)
{
	if (!m_routes->roads_for(road_user::BUS)) return;
	m_slower = before.any_slower() || m_routes->any_slower();
	std::optional<Routes> laid;
	if (m_routes->any_slower()) laid = m_routes->as_laid();
	bool anything = false;
	for (size_t which = 0; which < m_lines.size(); which++)
	{
		line& along = m_lines[which];
		if (along.type != transport_type::BUS) continue;
		line as_it_was = along;
		call_where_it_can(along, laid ? &*laid : nullptr, places);

		m_disrupted.lines_diverted += along.diverted && !as_it_was.diverted;
		m_disrupted.lines_suspended += !along.running && as_it_was.running;
		if (along.running && as_it_was.running)
		{
			for (const stop_on_line& stop : as_it_was.stops) m_disrupted.stops_missed += stop_called_at(along, stop.drawn) == NOWHERE;
		}
		bool same = along.running == as_it_was.running && along.stops.size() == as_it_was.stops.size();
		for (size_t i = 0; same && i < along.stops.size(); i++)
		{
			same = along.stops[i].drawn == as_it_was.stops[i].drawn && along.stops[i].minutes_to_next == as_it_was.stops[i].minutes_to_next
				&& along.stops[i].minutes_back == as_it_was.stops[i].minutes_back;
		}
		anything = anything || !same;
		for (size_t i = 0; i < m_vehicles.size(); i++)
		{
			if (m_vehicles[i].which_line != which) continue;
			adapt(m_vehicles[i], as_it_was, before, places);
			anything = anything || m_vehicles[i].where != vehicle::straying::NOT;
			tell_riders(i, places);
		}
	}
	if (anything) work_out_service();
}

//How long people wait for each line, the ways to get about by them, and so everyone who has not caught theirs yet thinks again.
void Transport::work_out_service()
{
	m_service_changed = false;
	find_longest_waits();
	work_out_routes();
	for (journey& going : m_journeys) if (!going.aboard && going.catch_it_at != NOWHERE) going.plan_again = true;
}

//Whoever can no longer get where they meant to by staying aboard leaves at the next stop.
void Transport::tell_riders(size_t which, Places& places)
{
	const vehicle& one = m_vehicles[which];
	const line& along = m_lines[one.which_line];
	int next = NOWHERE;
	switch (one.where)
	{
	case vehicle::straying::NOT: next = (int)along.stops[one.waiting_at_stop ? one.leg : next_stop(along, one)].station; break;
	case vehicle::straying::ON_THE_WAY: next = one.makes_for == NOWHERE ? NOWHERE : (int)along.as_drawn[(size_t)one.makes_for].station; break;
	default: next = (int)along.as_drawn[one.called_at].station;
	}
	if (next == NOWHERE) return; //they all get out where it ends up
	for (Agent* rider : places.at(one.place).inside)
	{
		journey& going = m_journeys[rider->number()];
		if (going.get_off_at == next) continue;
		if (along.running && std::any_of(along.stops.begin(), along.stops.end(), [&](auto& stop) { return (int)stop.station == going.get_off_at; })) continue;
		going.get_off_at = next;
		m_disrupted.put_down_early++;
	}
}

void Transport::put_everyone_down(size_t which, Places& places, Enviroment& world)
{
	const Places::building& here = places.at(m_vehicles[which].place);
	std::vector<Agent*> aboard = here.inside;
	for (Agent* rider : aboard)
	{
		journey& going = m_journeys[rider->number()];
		places.leave(*rider);
		world.edit_agent_location(std::make_pair(here.x, here.y), *rider);
		going.aboard = false;
		going.catch_it_at = NOWHERE;
		going.plan_again = true;
		m_disrupted.put_down_early++;
	}
}

//From a stop that its line cannot call at, which may be part of the way along a closed road. It leaves by the way it would
//have gone if every road were open, as far as the end of the closed one. If that is no help it stays, empty.
void Transport::leave_lost_stop(size_t which, Places& places, Enviroment& world)
{
	vehicle& one = m_vehicles[which];
	const line& along = m_lines[one.which_line];
	size_t station = along.as_drawn[one.called_at].station;
	uint32_t x = places.at(station).x, y = places.at(station).y;
	set_down(which, station, places, world);

	int to = along.running ? next_that_it_can_reach(one, x, y, true, places) : NOWHERE;
	if (to != NOWHERE) follow(one, m_routes->way_by_bus(x, y, places.at(along.as_drawn[(size_t)to].station).x, places.at(along.as_drawn[(size_t)to].station).y), to);
	else if (along.running)
	{
		size_t next = along.loop ? (one.called_at + 1) % along.as_drawn.size() : one.forwards && one.called_at + 1 < along.as_drawn.size() ? one.called_at + 1
			: one.called_at > 0 ? one.called_at - 1 : 1;
		const Places::building& there = places.at(along.as_drawn[next].station);
		vehicle_way way = m_routes->with_all_open().way_by_bus(x, y, there.x, there.y);
		if (m_routes->cut_at_open_junction(way, road_user::BUS))
		{
			auto [from_x, from_y] = way.at(1);
			to = next_that_it_can_reach(one, from_x, from_y, true, places);
			if (to != NOWHERE)
			{
				const Places::building& stop = places.at(along.as_drawn[(size_t)to].station);
				way.then(m_routes->way_by_bus(from_x, from_y, stop.x, stop.y));
				follow(one, way, to);
			}
		}
	}
	if (to == NOWHERE)
	{
		put_everyone_down(which, places, world);
		one.where = vehicle::straying::STANDING;
	}
	else tell_riders(which, places);
	m_service_changed = true;
}

void Transport::stray(size_t which, Places& places, Enviroment& world)
{
	vehicle& one = m_vehicles[which];
	if (one.where == vehicle::straying::AT_A_LOST_STOP)
	{
		leave_lost_stop(which, places, world); //which takes the minute
		return;
	}
	if (one.where != vehicle::straying::ON_THE_WAY) return;
	one.minutes_along++;
	auto [x, y] = one.way.at(std::min(1.0, (double)one.minutes_along / one.way_minutes));
	places.move(one.place, x, y);
	if (one.minutes_along < one.way_minutes) return;

	if (one.makes_for == NOWHERE)
	{
		put_everyone_down(which, places, world);
		one.where = vehicle::straying::STANDING;
		return;
	}
	one.called_at = (size_t)one.makes_for;
	int position = stop_called_at(m_lines[one.which_line], one.called_at);
	one.where = position == NOWHERE ? vehicle::straying::AT_A_LOST_STOP : vehicle::straying::NOT;
	one.waiting_at_stop = position != NOWHERE;
	one.minutes_along = 0;
	if (position != NOWHERE) one.leg = (size_t)position;
}
