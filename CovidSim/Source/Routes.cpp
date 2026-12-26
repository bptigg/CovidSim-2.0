#include "Routes.h"

#include <algorithm>
#include <functional>
#include <limits>
#include <queue>
#include <vector>

#include "Roads.h"

namespace
{
	const double TOO_SMALL_TO_MATTER = 0.001; //minutes: what adding up a long way in small pieces can put it out by

	//How fast each kind of transport travels, in squares a minute. Assumptions.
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
	//time spent standing at stops is not in these: Transport adds it, and the figures above count it twice. With it, over
	//the usual distance between stops, a bus comes to about 14 kilometres an hour, light rail 24, rapid transit 22 to 34
	//and a train nearly 60. Written from memory of published timetables, and to be checked against them. A car does 25.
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
}

// The quickest ways along the roads that one kind of user may go along.
//
// The first time anyone goes to or from a junction, the time from it to every other is worked out and kept, so that every
// later journey is a few sums. A place part of the way along a street is reached from one end of it or the other.
//
// The latest drives are kept too, because a vehicle is looked for every minute that it is on the move. Each has one place
// where it can be kept, and takes that of whatever was there.
class road_ways
{
public:
	using square = Routes::square;

	// On foot the pace is one, so that costs are in squares. In a vehicle it is squares a minute, and costs are in minutes.
	road_ways(const scenario& town, road_user who, double pace)
		: m_roads(town, who), m_pace(pace)
	{
		double squares_an_hour = 1000.0 / std::max(1u, town.metres_per_square);
		for (const road_map::stretch& one : m_roads.stretches())
		{
			//people on foot are never slowed down by a speed limit
			double limit = who == road_user::FOOT || one.speed == 0 ? pace : one.speed * squares_an_hour / 60;
			m_per_square.push_back(1 / std::min(pace, limit));
		}
		m_from.resize(m_roads.junctions());
		for (uint32_t i = 0; i < m_roads.spots(); i++)
		{
			uint32_t ends[2];
			const road_map::spot& spot = m_roads.at(i);
			if (ends_of(spot, ends) == 1) ends[1] = ends[0];
			m_ends.push_back({ { ends[0], ends[1] }, { (float)to_end(spot, ends[0]), (float)to_end(spot, ends[1]) }, spot.x, spot.y, m_roads.network(i) });
		}
		m_most_kept = std::max<size_t>(2, MOST_NUMBERS_KEPT / std::max<size_t>(1, m_roads.junctions()));
		m_drives.resize(size_t(1) << DRIVES_KEPT);
	}

	bool empty() const { return m_roads.empty(); }

	double walk(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) const
	{
		uint32_t door = m_roads.door(x2, y2), network = m_ends[door].network, near = m_roads.way_onto(network, x1, y1);
		if (straight_there(x1, y1, x2, y2, near, door)) return apart(x1, y1, x2, y2);
		return apart(x1, y1, near) + cost_between(near, door) + apart(x2, y2, door);
	}

	square next_step(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, Routes::heading& remembered) const
	{
		uint32_t door = m_roads.door(x2, y2), network = m_ends[door].network, near = m_roads.way_onto(network, x1, y1);
		if (straight_there(x1, y1, x2, y2, near, door)) return { x2, y2 };
		const road_map::spot& here = m_roads.at(near);
		if (here.x != x1 || here.y != y1)
		{
			//Off the road. Going by way of a square with the same nearest road means they never dither between two.
			if (x1 != here.x)
			{
				uint32_t x = x1 < here.x ? x1 + 1 : x1 - 1;
				if (m_roads.way_onto(network, x, y1) == near) return { x, y1 };
			}
			if (y1 != here.y)
			{
				uint32_t y = y1 < here.y ? y1 + 1 : y1 - 1;
				if (m_roads.way_onto(network, x1, y) == near) return { x1, y };
			}
			return { here.x, here.y };
		}
		way along = between(near, door);
		uint32_t next = along.first;
		if (next != road_map::NONE && next == here.junction) next = next == along.last ? road_map::NONE : onwards(next, along.last).to;
		const road_map::spot& to = next == road_map::NONE ? m_roads.at(door) : m_roads.junction(next);
		//Each step from here to there makes this way shorter by one, and no other can get shorter by more, so it stays the best
		remembered.m_from_x = x1;
		remembered.m_from_y = y1;
		remembered.m_to_x = to.x;
		remembered.m_to_y = to.y;
		remembered.m_end_x = x2;
		remembered.m_end_y = y2;
		remembered.m_door_x = m_ends[door].x;
		remembered.m_door_y = m_ends[door].y;
		return { to.x, to.y };
	}

	// In minutes, or negative if no road leads there or it is too near to need one.
	double drive(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) const
	{
		uint32_t near = m_roads.door(x1, y1), door = m_roads.door(x2, y2);
		if (no_use(x1, y1, x2, y2, near, door)) return -1;
		return off_road(x1, y1, near) + cost_between(near, door) + off_road(x2, y2, door);
	}

	// Where a vehicle is after this share of the time that takes. False if it does not go by road.
	bool part_way(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, double share, square& where) const
	{
		uint64_t journey = number_of(x1, y1, x2, y2);
		known_drive& known = m_drives[place_for(journey, DRIVES_KEPT)];
		if (known.journey != journey)
		{
			known.journey = journey;
			find_drive(x1, y1, x2, y2, known);
		}
		if (known.legs.empty()) return false;
		double left = std::clamp(share, 0.0, 1.0) * known.minutes;
		square from{ x1, y1 };
		for (const leg& next : known.legs)
		{
			if (left < next.minutes)
			{
				double along_it = left / next.minutes;
				where = { (uint32_t)std::lround(from.first + ((double)next.to.first - from.first) * along_it),
					(uint32_t)std::lround(from.second + ((double)next.to.second - from.second) * along_it) };
				return true;
			}
			left -= next.minutes;
			from = next.to;
		}
		where = { x2, y2 };
		return true;
	}

private:
	static constexpr size_t MOST_NUMBERS_KEPT = 64'000'000; // a quarter of a gigabyte, for each kind of user

	// From one square of road to another: the first junction on the way and the last, or NONE for both if it passes none.
	struct way
	{
		double cost = std::numeric_limits<double>::infinity();
		uint32_t first = road_map::NONE, last = road_map::NONE;
	};

	road_map m_roads;
	double m_pace;
	std::vector<double> m_per_square; // cost of each square, for each stretch
	// All there is to know about a square of road to say how far it is, kept together because it is asked for so often:
	// the ends of the stretch it is on, the cost to each, where it is, and which network it is part of.
	struct both_ends { uint32_t junction[2]; float cost[2]; uint32_t x, y, network; };
	std::vector<both_ends> m_ends;
	size_t m_most_kept = 0;
	mutable size_t m_kept = 0;
	mutable std::vector<std::vector<float>> m_from; // from each junction, the cost to every other; empty until wanted

	// The latest drives, and how many of them to keep, as a power of two: far more than are ever on the move at once.
	static constexpr int DRIVES_KEPT = 10;
	static constexpr uint64_t NO_JOURNEY = UINT64_MAX;
	struct leg { square to; double minutes; };                                                        // in a straight line
	struct known_drive { uint64_t journey = NO_JOURNEY; double minutes = 0; std::vector<leg> legs; }; // none if it does not go by road
	mutable std::vector<known_drive> m_drives;

	// A town is never more than 10,000 squares wide, so each of these fits in 16 bits.
	static uint64_t number_of(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2)
	{
		return (uint64_t)x1 << 48 | (uint64_t)y1 << 32 | (uint64_t)x2 << 16 | y2;
	}
	static size_t place_for(uint64_t journey, int bits) { return (size_t)((journey * 0x9E3779B97F4A7C15u) >> (64 - bits)); } // scattered evenly

	void find_drive(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, known_drive& found) const
	{
		found.legs.clear();
		uint32_t near = m_roads.door(x1, y1), door = m_roads.door(x2, y2);
		if (no_use(x1, y1, x2, y2, near, door)) return;
		way along = between(near, door);
		found.minutes = off_road(x1, y1, near) + along.cost + off_road(x2, y2, door);
		auto then = [&](const road_map::spot& to, double minutes) { found.legs.push_back({ { to.x, to.y }, minutes }); };
		then(m_roads.at(near), off_road(x1, y1, near));
		if (along.first != road_map::NONE)
		{
			then(m_roads.junction(along.first), to_end(m_roads.at(near), along.first));
			for (uint32_t here = along.first; here != along.last;)
			{
				road_map::way_out next = onwards(here, along.last);
				then(m_roads.junction(next.to), cost_of(next.along));
				here = next.to;
			}
			then(m_roads.at(door), to_end(m_roads.at(door), along.last));
		}
		else then(m_roads.at(door), along.cost);
		found.legs.push_back({ { x2, y2 }, off_road(x2, y2, door) });
	}

	static double apart(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) { return walking_pace::squares(x1, y1, x2, y2); }
	double apart(uint32_t x, uint32_t y, uint32_t spot) const { return apart(x, y, m_ends[spot].x, m_ends[spot].y); }
	double off_road(uint32_t x, uint32_t y, uint32_t spot) const
	{
		return std::hypot((double)x - m_ends[spot].x, (double)y - m_ends[spot].y) / m_pace;
	}

	bool no_use(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, uint32_t near, uint32_t door) const
	{
		return m_ends[near].network != m_ends[door].network || apart(x1, y1, x2, y2) <= apart(x1, y1, m_roads.nearest(x1, y1));
	}

	// The same on foot, or if they are already between the door and the road it opens onto.
	bool straight_there(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, uint32_t near, uint32_t door) const
	{
		const both_ends& gate = m_ends[door];
		auto within = [](uint32_t value, uint32_t a, uint32_t b) { return value >= std::min(a, b) && value <= std::max(a, b); };
		return (within(x1, gate.x, x2) && within(y1, gate.y, y2)) || no_use(x1, y1, x2, y2, near, door);
	}

	double cost_of(uint32_t stretch) const { return m_roads.stretches()[stretch].length * m_per_square[stretch]; }

	// From a square of road to a junction at an end of the stretch it is on.
	double to_end(const road_map::spot& spot, uint32_t junction) const
	{
		if (spot.junction != road_map::NONE) return 0;
		const road_map::stretch& along = m_roads.stretches()[spot.along];
		return (junction == along.start ? spot.from_start : along.length - spot.from_start) * m_per_square[spot.along];
	}

	// Forgets everything if there would be no room for two more. It can all be worked out again.
	void make_room() const
	{
		if (m_kept + 2 <= m_most_kept) return;
		for (auto& costs : m_from) std::vector<float>().swap(costs);
		m_kept = 0;
	}

	// The cost alone of what comes next, which is asked for far more often than the way.
	double cost_between(uint32_t from, uint32_t to) const
	{
		const both_ends& start = m_ends[from], & finish = m_ends[to];
		if (start.junction[0] == finish.junction[0] && start.junction[1] == finish.junction[1]) return between(from, to).cost;
		make_room();
		//someone choosing where to go asks about many places from the same one, so it is quicker to look from this end
		const float* one = costs_from(start.junction[0]).data(), * other = costs_from(start.junction[1]).data();
		float a = std::min(start.cost[0] + one[finish.junction[0]], start.cost[1] + other[finish.junction[0]]) + finish.cost[0];
		float b = std::min(start.cost[0] + one[finish.junction[1]], start.cost[1] + other[finish.junction[1]]) + finish.cost[1];
		return std::min(a, b);
	}

	way between(uint32_t from, uint32_t to) const
	{
		const road_map::spot& start = m_roads.at(from), & finish = m_roads.at(to);
		way best;
		if (from == to) { best.cost = 0; return best; }
		if (start.junction == road_map::NONE && start.along == finish.along)
		{
			best.cost = std::abs((double)start.from_start - finish.from_start) * m_per_square[start.along];
		}
		make_room();
		uint32_t starts[2], finishes[2];
		int start_count = ends_of(start, starts), finish_count = ends_of(finish, finishes);
		for (int f = 0; f < finish_count; f++)
		{
			const std::vector<float>& costs = costs_from(finishes[f]);
			double last_bit = to_end(finish, finishes[f]);
			for (int s = 0; s < start_count; s++)
			{
				double cost = to_end(start, starts[s]) + costs[starts[s]] + last_bit;
				if (cost < best.cost) best = { cost, starts[s], finishes[f] };
			}
		}
		return best;
	}

	int ends_of(const road_map::spot& spot, uint32_t (&ends)[2]) const
	{
		if (spot.junction != road_map::NONE) { ends[0] = spot.junction; return 1; }
		ends[0] = m_roads.stretches()[spot.along].start;
		ends[1] = m_roads.stretches()[spot.along].end;
		return 2;
	}

	// Which way to turn at one junction to get to another. They must be joined, and not be the same.
	road_map::way_out onwards(uint32_t here, uint32_t goal) const
	{
		const std::vector<float>& costs = costs_from(goal);
		road_map::way_out best{ goal, 0 };
		double least = std::numeric_limits<double>::infinity();
		for (const road_map::way_out* way = m_roads.ways_begin(here); way != m_roads.ways_end(here); way++)
		{
			double cost = cost_of(way->along) + costs[way->to];
			if (costs[way->to] < costs[here] && cost < least)
			{
				least = cost;
				best = *way;
			}
		}
		return best;
	}

	// Roads run both ways, so the cost from a junction is also the cost to it.
	const std::vector<float>& costs_from(uint32_t junction) const
	{
		std::vector<float>& costs = m_from[junction];
		if (!costs.empty()) return costs;
		m_kept++;
		costs.assign(m_roads.junctions(), std::numeric_limits<float>::infinity());
		using reached = std::pair<float, uint32_t>;
		std::priority_queue<reached, std::vector<reached>, std::greater<reached>> to_do;
		costs[junction] = 0;
		to_do.push({ 0.0f, junction });
		while (!to_do.empty())
		{
			auto [cost, here] = to_do.top();
			to_do.pop();
			if (cost > costs[here]) continue;
			for (const road_map::way_out* way = m_roads.ways_begin(here); way != m_roads.ways_end(here); way++)
			{
				float further = (float)(cost + cost_of(way->along));
				if (further >= costs[way->to]) continue;
				costs[way->to] = further;
				to_do.push({ further, way->to });
			}
		}
		return costs;
	}
};

Routes::Routes(const scenario& town)
	: m_pace{ town.travel.walk_with_purpose, town.travel.pause_every },
	m_car_squares_a_minute(town.cars.speed * 1000.0 / 60.0 / std::max(1u, town.metres_per_square)),
	m_real_speeds(town.travel.real_speeds),
	m_metres_per_square(std::max(1u, town.metres_per_square))
{
	if (town.roads.empty()) return;
	auto ways = [&](road_user who, double pace) -> std::shared_ptr<const road_ways>
	{
		auto made = std::make_shared<const road_ways>(town, who, pace);
		return made->empty() ? nullptr : made;
	};
	m_on_foot = ways(road_user::FOOT, 1);
	if (town.cars.owned > 0) m_by_car = ways(road_user::CAR, m_car_squares_a_minute);
	bool buses = std::any_of(town.lines.begin(), town.lines.end(), [](auto& line) { return line.type == transport_type::BUS; });
	double bus_pace = m_real_speeds ? kilometres_an_hour(transport_type::BUS) * 1000 / 60 / m_metres_per_square : squares_a_minute(transport_type::BUS);
	if (buses) m_by_bus = ways(road_user::BUS, bus_pace);
}

double Routes::squares_by_road(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) const { return m_on_foot->walk(x1, y1, x2, y2); }
Routes::square Routes::next_square(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, heading& remembered) const
{
	return m_on_foot->next_step(x1, y1, x2, y2, remembered);
}

uint32_t Routes::drive_minutes(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) const
{
	double by_road = m_by_car ? m_by_car->drive(x1, y1, x2, y2) : -1;
	if (by_road >= 0) return (uint32_t)std::ceil(by_road - TOO_SMALL_TO_MATTER);
	return (uint32_t)std::ceil(straight_line(x1, y1, x2, y2) / m_car_squares_a_minute);
}

Routes::square Routes::along_the_drive(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, double share) const
{
	square where;
	if (m_by_car && m_by_car->part_way(x1, y1, x2, y2, share, where)) return where;
	return part_way(x1, y1, x2, y2, share);
}

Routes::square Routes::along_the_line(transport_type type, uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, double share) const
{
	square where;
	if (type == transport_type::BUS && m_by_bus && m_by_bus->part_way(x1, y1, x2, y2, share, where)) return where;
	return part_way(x1, y1, x2, y2, share);
}

uint32_t Routes::ride_minutes(transport_type type, uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) const
{
	double by_road = type == transport_type::BUS && m_by_bus ? m_by_bus->drive(x1, y1, x2, y2) : -1;
	if (by_road >= 0) return std::max(1u, (uint32_t)(m_real_speeds ? std::round(by_road) : std::ceil(by_road - TOO_SMALL_TO_MATTER)));
	double squares = straight_line(x1, y1, x2, y2);
	double minutes = m_real_speeds
		? std::round(squares * m_metres_per_square * 60 / 1000 / kilometres_an_hour(type))
		: std::ceil(squares / squares_a_minute(type));
	return std::max(1u, (uint32_t)minutes);
}
