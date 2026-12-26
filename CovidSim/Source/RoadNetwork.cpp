#include "RoadNetwork.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "Walking.h"

namespace
{
	double apart(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) { return walking_pace::squares(x1, y1, x2, y2); }

	// A town is never more than 10,000 squares wide, so each of these fits in 16 bits.
	uint64_t number_of(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2)
	{
		return (uint64_t)x1 << 48 | (uint64_t)y1 << 32 | (uint64_t)x2 << 16 | y2;
	}
	size_t place_for(uint64_t journey, int bits) { return (size_t)((journey * 0x9E3779B97F4A7C15u) >> (64 - bits)); } // scattered evenly
}

void route_memory::forget()
{
	for (remembered_ways* ways : m_all) for (auto& costs : ways->m_from) std::vector<float>().swap(costs);
	m_used = 0;
}

remembered_ways::remembered_ways(std::shared_ptr<route_memory> memory, size_t junctions)
	: m_memory(memory), m_from(junctions), m_drives(size_t(1) << DRIVES_KEPT)
{
	m_memory->m_all.push_back(this);
}

remembered_ways::~remembered_ways()
{
	for (auto& costs : m_from) m_memory->m_used -= costs.size();
	std::erase(m_memory->m_all, this);
}

struct road_network::way
{
	double cost = std::numeric_limits<double>::infinity();
	uint32_t first = road_map::NONE, last = road_map::NONE;
};

road_network::road_network(const scenario& town, road_user who, double pace)
	: m_roads(std::make_shared<const road_map>(town, who)), m_pace(pace)
{
	double squares_an_hour = 1000.0 / std::max(1u, town.metres_per_square);
	for (const road_map::stretch& one : m_roads->stretches())
	{
		//people on foot are never slowed down by a speed limit
		double limit = who == road_user::FOOT || one.speed == 0 ? pace : one.speed * squares_an_hour / 60;
		m_per_square.push_back(1 / std::min(pace, limit));
		m_costs.push_back(one.length * m_per_square.back());
	}
	for (uint32_t i = 0; i < m_roads->spots(); i++)
	{
		uint32_t ends[2];
		const road_map::spot& spot = m_roads->at(i);
		if (ends_of(spot, ends) == 1) ends[1] = ends[0];
		m_ends.push_back({ { ends[0], ends[1] }, { (float)to_end(spot, ends[0]), (float)to_end(spot, ends[1]) }, spot.x, spot.y, m_roads->part(i) });
	}
}

double road_network::walk(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, remembered_ways& kept) const
{
	uint32_t door = m_roads->door(x2, y2), part = m_ends[door].part, near = m_roads->way_onto(part, x1, y1);
	if (straight_there(x1, y1, x2, y2, near, door)) return ::apart(x1, y1, x2, y2);
	return apart(x1, y1, near) + cost_between(near, door, kept) + apart(x2, y2, door);
}

grid_square road_network::next_step(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, walking_heading& remembered, remembered_ways& kept) const
{
	uint32_t door = m_roads->door(x2, y2), part = m_ends[door].part, near = m_roads->way_onto(part, x1, y1);
	if (straight_there(x1, y1, x2, y2, near, door)) return { x2, y2 };
	const road_map::spot& here = m_roads->at(near);
	if (here.x != x1 || here.y != y1)
	{
		//Off the road. Going by way of a square with the same nearest road means they never dither between two.
		if (x1 != here.x)
		{
			uint32_t x = x1 < here.x ? x1 + 1 : x1 - 1;
			if (m_roads->way_onto(part, x, y1) == near) return { x, y1 };
		}
		if (y1 != here.y)
		{
			uint32_t y = y1 < here.y ? y1 + 1 : y1 - 1;
			if (m_roads->way_onto(part, x1, y) == near) return { x1, y };
		}
		return { here.x, here.y };
	}
	way along = between(near, door, kept);
	uint32_t next = along.first;
	if (next != road_map::NONE && next == here.junction) next = next == along.last ? road_map::NONE : onwards(next, along.last, kept).to;
	const road_map::spot& to = next == road_map::NONE ? m_roads->at(door) : m_roads->junction(next);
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

double road_network::drive(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, remembered_ways& kept) const
{
	uint32_t near = m_roads->door(x1, y1), door = m_roads->door(x2, y2);
	if (no_use(x1, y1, x2, y2, near, door)) return -1;
	return off_road(x1, y1, near) + cost_between(near, door, kept) + off_road(x2, y2, door);
}

bool road_network::part_way(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, double share, grid_square& where, remembered_ways& kept) const
{
	uint64_t journey = number_of(x1, y1, x2, y2);
	remembered_ways::known_drive& known = kept.m_drives[place_for(journey, remembered_ways::DRIVES_KEPT)];
	if (known.journey != journey)
	{
		known.journey = journey;
		find_drive(x1, y1, x2, y2, known, kept);
	}
	if (known.legs.empty()) return false;
	double left = std::clamp(share, 0.0, 1.0) * known.minutes;
	grid_square from{ x1, y1 };
	for (const remembered_ways::leg& next : known.legs)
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

void road_network::find_drive(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, remembered_ways::known_drive& found, remembered_ways& kept) const
{
	found.legs.clear();
	uint32_t near = m_roads->door(x1, y1), door = m_roads->door(x2, y2);
	if (no_use(x1, y1, x2, y2, near, door)) return;
	way along = between(near, door, kept);
	found.minutes = off_road(x1, y1, near) + along.cost + off_road(x2, y2, door);
	auto then = [&](const road_map::spot& to, double minutes) { found.legs.push_back({ { to.x, to.y }, minutes }); };
	then(m_roads->at(near), off_road(x1, y1, near));
	if (along.first != road_map::NONE)
	{
		then(m_roads->junction(along.first), to_end(m_roads->at(near), along.first));
		for (uint32_t here = along.first; here != along.last;)
		{
			route_graph::way_out next = onwards(here, along.last, kept);
			then(m_roads->junction(next.to), m_costs[next.along]);
			here = next.to;
		}
		then(m_roads->at(door), to_end(m_roads->at(door), along.last));
	}
	else then(m_roads->at(door), along.cost);
	found.legs.push_back({ { x2, y2 }, off_road(x2, y2, door) });
}

double road_network::apart(uint32_t x, uint32_t y, uint32_t spot) const { return ::apart(x, y, m_ends[spot].x, m_ends[spot].y); }

double road_network::off_road(uint32_t x, uint32_t y, uint32_t spot) const
{
	return std::hypot((double)x - m_ends[spot].x, (double)y - m_ends[spot].y) / m_pace;
}

bool road_network::no_use(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, uint32_t near, uint32_t door) const
{
	return m_ends[near].part != m_ends[door].part || ::apart(x1, y1, x2, y2) <= apart(x1, y1, m_roads->nearest(x1, y1));
}

// The same on foot, or if they are already between the door and the road it opens onto.
bool road_network::straight_there(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, uint32_t near, uint32_t door) const
{
	const both_ends& gate = m_ends[door];
	auto within = [](uint32_t value, uint32_t a, uint32_t b) { return value >= std::min(a, b) && value <= std::max(a, b); };
	return (within(x1, gate.x, x2) && within(y1, gate.y, y2)) || no_use(x1, y1, x2, y2, near, door);
}

// From a square of road to a junction at an end of the stretch it is on.
double road_network::to_end(const road_map::spot& spot, uint32_t junction) const
{
	if (spot.junction != road_map::NONE) return 0;
	const road_map::stretch& along = m_roads->stretches()[spot.along];
	return (junction == along.start ? spot.from_start : along.length - spot.from_start) * m_per_square[spot.along];
}

// The cost alone of what comes next, which is asked for far more often than the way.
double road_network::cost_between(uint32_t from, uint32_t to, remembered_ways& kept) const
{
	const both_ends& start = m_ends[from], & finish = m_ends[to];
	if (start.junction[0] == finish.junction[0] && start.junction[1] == finish.junction[1]) return between(from, to, kept).cost;
	kept.make_room();
	//someone choosing where to go asks about many places from the same one, so it is quicker to look from this end
	const float* one = costs_from(start.junction[0], kept).data(), * other = costs_from(start.junction[1], kept).data();
	float a = std::min(start.cost[0] + one[finish.junction[0]], start.cost[1] + other[finish.junction[0]]) + finish.cost[0];
	float b = std::min(start.cost[0] + one[finish.junction[1]], start.cost[1] + other[finish.junction[1]]) + finish.cost[1];
	return std::min(a, b);
}

road_network::way road_network::between(uint32_t from, uint32_t to, remembered_ways& kept) const
{
	const road_map::spot& start = m_roads->at(from), & finish = m_roads->at(to);
	way best;
	if (from == to) { best.cost = 0; return best; }
	if (start.junction == road_map::NONE && start.along == finish.along)
	{
		best.cost = std::abs((double)start.from_start - finish.from_start) * m_per_square[start.along];
	}
	kept.make_room();
	uint32_t starts[2], finishes[2];
	int start_count = ends_of(start, starts), finish_count = ends_of(finish, finishes);
	for (int f = 0; f < finish_count; f++)
	{
		const std::vector<float>& costs = costs_from(finishes[f], kept);
		double last_bit = to_end(finish, finishes[f]);
		for (int s = 0; s < start_count; s++)
		{
			double cost = to_end(start, starts[s]) + costs[starts[s]] + last_bit;
			if (cost < best.cost) best = { cost, starts[s], finishes[f] };
		}
	}
	return best;
}

int road_network::ends_of(const road_map::spot& spot, uint32_t (&ends)[2]) const
{
	if (spot.junction != road_map::NONE) { ends[0] = spot.junction; return 1; }
	ends[0] = m_roads->stretches()[spot.along].start;
	ends[1] = m_roads->stretches()[spot.along].end;
	return 2;
}

// Which way to turn at one junction to get to another. They must be joined, and not be the same.
route_graph::way_out road_network::onwards(uint32_t here, uint32_t goal, remembered_ways& kept) const
{
	const std::vector<float>& costs = costs_from(goal, kept);
	route_graph::way_out best{ goal, 0 };
	double least = std::numeric_limits<double>::infinity();
	for (const route_graph::way_out* way = m_roads->graph().begin(here); way != m_roads->graph().end(here); way++)
	{
		double cost = m_costs[way->along] + costs[way->to];
		if (costs[way->to] < costs[here] && cost < least)
		{
			least = cost;
			best = *way;
		}
	}
	return best;
}

// Roads run both ways, so the cost from a junction is also the cost to it.
const std::vector<float>& road_network::costs_from(uint32_t junction, remembered_ways& kept) const
{
	std::vector<float>& costs = kept.m_from[junction];
	if (!costs.empty()) return costs;
	kept.m_memory->m_used += m_roads->junctions();
	m_roads->graph().quickest_from(junction, m_costs, std::numeric_limits<float>::infinity(), costs, [](uint32_t, uint32_t, uint32_t) {});
	return costs;
}
