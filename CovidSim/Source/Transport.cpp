#include "Transport.h"

#include <algorithm>
#include <cmath>
#include <queue>

namespace
{
	//How fast each kind of transport travels, in squares a minute, and how often one comes. Assumptions.
	double squares_a_minute(transport_type type)
	{
		switch (type)
		{
		case transport_type::LIGHT_RAIL: return 2.5;
		case transport_type::RAPID_TRANSIT: return 3.5;
		case transport_type::TRAIN: return 5.0;
		default: return 1.5; //a bus, stopping and starting through the streets
		}
	}

	//The same as they really go, in kilometres an hour between one stop and the next, for a town with real_speeds on. The
	//time spent standing at stops is not in these: it is DWELL, and the figures above count it twice. With it, over the usual
	//distance between stops, a bus comes to about 14 kilometres an hour, light rail 24, rapid transit 22 to 34 and a
	//train nearly 60. Written from memory of published timetables, and to be checked against them. A car does 25.
	double kilometres_an_hour(transport_type type)
	{
		switch (type)
		{
		case transport_type::LIGHT_RAIL: return 35;
		case transport_type::RAPID_TRANSIT: return 45;
		case transport_type::TRAIN: return 80;
		default: return 20;
		}
	}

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

	const uint32_t NEVER = 1000000;          //as good as no route at all
	const uint32_t DWELL = 1;                //minutes a vehicle waits at each stop
	const double FURTHEST_WALK_TO_A_STOP = 25; //squares; further than this and people would rather walk the whole way
	const double WALKING_SQUARES_A_MINUTE = 1.0;
	const size_t MOST_STATIONS_TO_ROUTE = 300; //beyond this, working out every route would cost more than it saves

	double distance_between(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2)
	{
		double across = (double)x1 - x2, up = (double)y1 - y2;
		return std::sqrt(across * across + up * up);
	}
}

Transport::Transport(const scenario& town, Places& places)
	: m_pace{ town.travel.walk_with_purpose, town.travel.pause_every },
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
			along.stops.push_back({ town.buildings.size() + stop, 0 });
		}
		if (along.stops.size() < 2) continue;

		for (size_t i = 0; i < along.stops.size(); i++)
		{
			size_t next = (i + 1) % along.stops.size();
			if (next == 0 && !along.loop) break; //the last stop of a line that turns round has nothing after it
			const Places::building& here = places.at(along.stops[i].station);
			const Places::building& there = places.at(along.stops[next].station);
			double squares = distance_between(here.x, here.y, there.x, there.y);
			double driving = town.travel.real_speeds
				? std::round(squares * std::max(1u, town.metres_per_square) * 60 / 1000 / kilometres_an_hour(along.type))
				: std::ceil(squares / squares_a_minute(along.type));
			along.stops[i].minutes_to_next = std::max(1u, (uint32_t)driving);
		}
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

uint32_t Transport::minutes_from(size_t from, size_t to) const
{
	return m_minutes_between[from * m_stations.size() + to];
}

int Transport::line_for_hop(size_t from, size_t to) const
{
	return m_next_line[from * m_stations.size() + to];
}

//Works out the quickest way between every pair of stations, and which line to take first.
void Transport::work_out_routes()
{
	size_t count = m_stations.size();
	if (count == 0 || count > MOST_STATIONS_TO_ROUTE || m_lines.empty())
	{
		m_stations.clear();
		m_station_number.assign(m_station_number.size(), -1);
		return;
	}

	//Which lines stop where, and how long each hop takes
	struct hop { size_t to; uint32_t minutes; size_t which_line; };
	std::vector<std::vector<hop>> hops(count);
	for (size_t which = 0; which < m_lines.size(); which++)
	{
		const line& along = m_lines[which];
		if (m_reckons)
		{
			//Each ride is one hop, however many stops it passes, and costs the usual wait for it as well.
			auto ride = [&](size_t start, size_t step)
			{
				uint32_t minutes = along.usual_wait();
				size_t count_of = along.stops.size(), here = start;
				int from = m_station_number[along.stops[start].station];
				while (true)
				{
					size_t next = (here + step) % count_of;
					if (next == start || (!along.loop && (step == 1 ? here + 1 == count_of : here == 0))) return;
					minutes += along.stops[step == 1 ? here : next].minutes_to_next + DWELL;
					int to = m_station_number[along.stops[next].station];
					if (from >= 0 && to >= 0) hops[from].push_back({ (size_t)to, minutes, which });
					here = next;
				}
			};
			for (size_t i = 0; i < along.stops.size(); i++)
			{
				ride(i, 1);
				if (!along.loop) ride(i, along.stops.size() - 1);
			}
			continue;
		}
		for (size_t i = 0; i < along.stops.size(); i++)
		{
			size_t next = (i + 1) % along.stops.size();
			if (next == 0 && !along.loop) break;
			int from = m_station_number[along.stops[i].station];
			int to = m_station_number[along.stops[next].station];
			if (from < 0 || to < 0) continue;
			uint32_t minutes = along.stops[i].minutes_to_next + DWELL;
			hops[from].push_back({ (size_t)to, minutes, which });
			//a line that does not loop runs back the other way as well
			if (!along.loop) hops[to].push_back({ (size_t)from, minutes, which });
		}
	}

	m_minutes_between.assign(count * count, NEVER);
	m_next_line.assign(count * count, -1);
	m_next_station.assign(count * count, -1);

	//One shortest-path search from each station, which is quick enough for a town's worth of stops
	for (size_t start = 0; start < count; start++)
	{
		std::vector<uint32_t> best(count, NEVER);
		std::vector<int> came_from(count, -1);
		std::vector<int> came_by(count, -1);
		std::priority_queue<std::pair<uint32_t, size_t>, std::vector<std::pair<uint32_t, size_t>>, std::greater<>> waiting;
		best[start] = 0;
		waiting.push({ 0, start });
		while (!waiting.empty())
		{
			auto [minutes, here] = waiting.top();
			waiting.pop();
			if (minutes > best[here]) continue;
			for (const hop& step : hops[here])
			{
				uint32_t through = minutes + step.minutes;
				if (through >= best[step.to]) continue;
				best[step.to] = through;
				came_from[step.to] = (int)here;
				came_by[step.to] = (int)step.which_line;
				waiting.push({ through, step.to });
			}
		}

		//Walk each route back to the start, so that we know the first hop to take
		for (size_t finish = 0; finish < count; finish++)
		{
			m_minutes_between[start * count + finish] = best[finish];
			if (finish == start || best[finish] >= NEVER) continue;
			size_t step = finish;
			while (came_from[step] != (int)start) step = (size_t)came_from[step];
			m_next_station[start * count + finish] = (int)step;
			m_next_line[start * count + finish] = came_by[step];
		}
	}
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
			one.stop = stop_number(along.stops[aboard.leg].station);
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
		return m_reckons ? m_pace.minutes(x1, y1, x2, y2) : distance_between(x1, y1, x2, y2) / WALKING_SQUARES_A_MINUTE;
	};
	double on_foot = walk_between(x, y, destination.x, destination.y);

	//The nearest station worth walking to
	int start_station = -1;
	double walk_to_start = FURTHEST_WALK_TO_A_STOP;
	for (size_t i = 0; i < m_stations.size(); i++)
	{
		const Places::building& stop = places.at(m_stations[i]);
		double walk = distance_between(x, y, stop.x, stop.y);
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
		uint32_t ride = minutes_from((size_t)start_station, i);
		if (ride >= NEVER) continue;
		const Places::building& stop = places.at(m_stations[i]);
		double walk_off = distance_between(stop.x, stop.y, destination.x, destination.y);
		if (walk_off > FURTHEST_WALK_TO_A_STOP) continue;
		double total = walk_on + ride + walk_between(stop.x, stop.y, destination.x, destination.y);
		if (total < best_total)
		{
			best_total = total;
			finish_station = (int)i;
		}
	}
	if (finish_station < 0 || finish_station == start_station) return best;
	if (line_for_hop((size_t)start_station, (size_t)finish_station) < 0) return best;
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
	double minutes = m_pace.minutes(x, y, on.x, on.y) + m_pace.minutes(off.x, off.y, there.x, there.y);
	minutes += minutes_from((size_t)going.from, (size_t)going.to);
	int aboard = -1;
	for (size_t step = (size_t)going.from; step != (size_t)going.to;)
	{
		int next = m_next_station[step * m_stations.size() + (size_t)going.to];
		int by = line_for_hop(step, (size_t)going.to);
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
	int line_to_catch = line_for_hop(start_station, finish_station);
	size_t step = start_station;
	while (step != finish_station)
	{
		int next = m_next_station[step * m_stations.size() + finish_station];
		if (next < 0 || line_for_hop(step, finish_station) != line_to_catch) break;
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

//How far along the straight line from one stop to the next, as the square it is on.
std::pair<uint32_t, uint32_t> Transport::between_stops(size_t from_station, size_t to_station, double how_far, const Places& places)
{
	const Places::building& from = places.at(from_station);
	const Places::building& to = places.at(to_station);
	return { (uint32_t)std::lround(from.x + (double)((int)to.x - (int)from.x) * how_far),
		(uint32_t)std::lround(from.y + (double)((int)to.y - (int)from.y) * how_far) };
}

std::pair<uint32_t, uint32_t> Transport::where_it_is(const vehicle& one, const Places& places) const
{
	const line& along = m_lines[one.which_line];
	uint32_t leg_minutes = minutes_of_leg(along, one);
	double how_far = one.waiting_at_stop || leg_minutes == 0 ? 0.0 : std::min(1.0, (double)one.minutes_along / leg_minutes);
	return between_stops(along.stops[one.leg].station, along.stops[next_stop(along, one)].station, how_far, places);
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
	bool forwards = along.loop || one.forwards;
	return along.stops[forwards ? one.leg : next_stop(along, one)].minutes_to_next;
}

uint32_t Transport::round_trip(const line& along)
{
	uint32_t driving = 0, stops = (uint32_t)along.stops.size();
	for (const stop_on_line& stop : along.stops) driving += stop.minutes_to_next;
	//a line that turns round takes a minute over it at each end, and lets people on again before it goes
	return along.loop ? driving + stops * DWELL : 2 * (driving + stops * DWELL + 1);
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

		auto [x, y] = between_stops(along.stops[here].station, along.stops[next].station,
			leg_minutes == 0 ? 1.0 : std::min(1.0, (double)one.minutes_along / leg_minutes), places);
		places.move(one.place, x, y);
	}
}

//Runs each line for long enough to see every vehicle come by, and notes the longest gap between one and the next.
void Transport::find_longest_waits()
{
	std::vector<std::vector<uint32_t>> comes_by(m_lines.size());
	for (vehicle one : m_vehicles)
	{
		const line& along = m_lines[one.which_line];
		uint32_t minutes = 0;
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
		std::sort(times.begin(), times.end());
		times.push_back(times.front() + round_trip(along)); //and the first of them comes round again
		for (size_t i = 1; i < times.size(); i++) along.longest_wait = std::max(along.longest_wait, times[i] - times[i - 1]);
	}
}
