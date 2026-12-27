#include "RoadNetwork.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <tuple>
#include <unordered_set>

#include "Walking.h"

namespace
{
	const double FOR_EVER = std::numeric_limits<double>::infinity(); // what going along a closed road costs
	const uint32_t OUT_OF_THE_QUESTION = 1'000'000; // steps, for one along a closed road when crossing open ground
	const uint8_t ACROSS = 1, UP = 2;

	// Of steps that were added up with OUT_OF_THE_QUESTION among them, how many there really are.
	double really(uint32_t steps) { return steps % OUT_OF_THE_QUESTION + steps / OUT_OF_THE_QUESTION; }

	bool between(uint32_t value, uint32_t a, uint32_t b) { return value >= std::min(a, b) && value <= std::max(a, b); }

	// Where something is after so many minutes of these legs, or null if it has come to the end of them.
	const road_leg* find_leg(const std::vector<road_leg>& legs, double& left, double& from_x, double& from_y)
	{
		for (const road_leg& next : legs)
		{
			if (left < next.minutes) return &next; // so never one that takes no time
			left -= next.minutes;
			from_x = next.to.first;
			from_y = next.to.second;
		}
		return nullptr;
	}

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
	for (remembered_ways* ways : m_all)
	{
		for (auto* tables : { &ways->m_from, &ways->m_to }) for (auto& costs : *tables) std::vector<float>().swap(costs);
		ways->m_over_open_ground.clear();
		for (auto& steps : ways->m_to_piece) std::vector<uint32_t>().swap(steps);
		ways->m_nearest_on_foot.clear();
		ways->m_to_park.clear();
	}
	m_used = 0;
}

remembered_ways::remembered_ways(std::shared_ptr<route_memory> memory, size_t junctions)
	: m_memory(memory), m_from(junctions), m_drives(size_t(1) << DRIVES_KEPT)
{
	m_memory->m_all.push_back(this);
}

remembered_ways::~remembered_ways()
{
	for (auto* tables : { &m_from, &m_to }) for (auto& costs : *tables) m_memory->m_used -= costs.size();
	for (auto& [to, steps] : m_over_open_ground) m_memory->m_used -= steps.size();
	for (auto& steps : m_to_piece) m_memory->m_used -= steps.size();
	for (auto& [from, spots] : m_nearest_on_foot) m_memory->m_used -= spots.size();
	for (auto& [from, junctions] : m_to_park) m_memory->m_used -= junctions.size();
	std::erase(m_memory->m_all, this);
}

size_t remembered_ways::tables() const
{
	size_t count = 0;
	for (auto* tables : { &m_from, &m_to }) for (auto& costs : *tables) count += !costs.empty();
	return count;
}

double vehicle_way::minutes() const
{
	double all = 0;
	for (const road_leg& next : legs) all += next.minutes;
	return all;
}

grid_square vehicle_way::at(double share) const
{
	double left = std::clamp(share, 0.0, 1.0) * minutes(), x = from_x, y = from_y;
	const road_leg* on = find_leg(legs, left, x, y);
	double along_it = on ? left / on->minutes : 0;
	return { (uint32_t)std::lround(x + (on ? on->to.first - x : 0) * along_it), (uint32_t)std::lround(y + (on ? on->to.second - y : 0) * along_it) };
}

vehicle_way vehicle_way::after(double share) const
{
	double left = std::clamp(share, 0.0, 1.0) * minutes();
	vehicle_way rest{ from_x, from_y, {} };
	const road_leg* on = find_leg(legs, left, rest.from_x, rest.from_y);
	if (left == 0) rest.junction = on == legs.data() || legs.empty() ? junction : (on ? on - 1 : &legs.back())->junction;
	if (!on) return rest;
	rest.legs.assign(legs.begin() + (on - legs.data()), legs.end());
	rest.from_x += (on->to.first - rest.from_x) * left / on->minutes;
	rest.from_y += (on->to.second - rest.from_y) * left / on->minutes;
	rest.legs[0].minutes -= left;
	return rest;
}

void vehicle_way::then(const vehicle_way& next)
{
	legs.insert(legs.end(), next.legs.begin(), next.legs.end());
}

bool vehicle_way::same_streets(const vehicle_way& other) const
{
	//Pieces that take no time are left out, as there may or may not be one wherever two ways were put together
	auto next_of = [](const std::vector<road_leg>& legs, size_t& i) { while (i < legs.size() && legs[i].minutes == 0) i++; return i < legs.size(); };
	size_t i = 0, j = 0;
	while (true)
	{
		bool more = next_of(legs, i), others = next_of(other.legs, j);
		if (!more || !others) return more == others;
		if (legs[i++].to != other.legs[j++].to) return false;
	}
}

bool vehicle_way::same_and_as_quick(const vehicle_way& other) const
{
	const double ADDED_UP_DIFFERENTLY = 0.001; // minutes
	return same_streets(other) && std::abs(minutes() - other.minutes()) < ADDED_UP_DIFFERENTLY;
}

struct road_network::way
{
	double cost = std::numeric_limits<double>::infinity();
	uint32_t first = road_map::NONE, last = road_map::NONE;
};

road_network::road_network(const scenario& town, road_user who, double pace)
	: m_roads(std::make_shared<const road_map>(town, who)), m_pace(pace), m_squares_an_hour(1000.0 / std::max(1u, town.metres_per_square)),
	m_on_foot(who == road_user::FOOT)
{
	std::vector<double> limits;
	for (const road_map::stretch& one : m_roads->stretches()) limits.push_back(one.speed);
	work_out_costs(limits);
	work_out_ends();
}

road_network::road_network(const road_network& roads, const std::vector<bool>& closed, const std::vector<slower_part>& slower, uint32_t version)
	: m_roads(roads.m_roads), m_pace(roads.m_pace), m_squares_an_hour(roads.m_squares_an_hour), m_on_foot(roads.m_on_foot), m_version(version)
{
	//A stretch is closed when every road that runs along it is. Otherwise people use the fastest that is open.
	std::vector<double> limits(m_roads->stretches().size(), -1);
	for (const road_map::road_along& one : m_roads->roads_along())
	{
		double& limit = limits[one.along];
		if (!closed[one.road] && (limit < 0 || (limit != 0 && (one.speed == 0 || one.speed > limit)))) limit = one.speed;
	}
	work_out_costs(limits);
	if (!m_on_foot && !slower.empty()) slow_down(closed, slower);
	work_out_ends();
	for (uint32_t i = 0; i < limits.size(); i++) if (limits[i] < 0) m_closed.push_back(i);
	if (m_closed.empty()) return;
	find_pieces();
	if (!m_on_foot) return;
	m_closed_from.assign((size_t)m_roads->width() * m_roads->width(), 0);
	for (uint32_t which : m_closed)
	{
		const road_map::spot& start = m_roads->junction(m_roads->stretches()[which].start), & end = m_roads->junction(m_roads->stretches()[which].end);
		uint32_t x = std::min(start.x, end.x), y = std::min(start.y, end.y);
		bool across = start.y == end.y;
		for (uint32_t i = 0; i < m_roads->stretches()[which].length; i++)
		{
			m_closed_from[(size_t)(across ? y : y + i) * m_roads->width() + (across ? x + i : x)] |= across ? ACROSS : UP;
		}
	}
}

//Junctions with an open way between them are in the same piece. One with none is in no piece.
void road_network::find_pieces()
{
	const route_graph& graph = m_roads->graph();
	std::vector<uint32_t> of_junction(m_roads->junctions(), road_map::NONE), to_do;
	for (uint32_t first = 0; first < of_junction.size(); first++)
	{
		if (of_junction[first] != road_map::NONE || !leads_on(first)) continue;
		uint32_t piece = (uint32_t)m_part_of_piece.size();
		of_junction[first] = piece;
		to_do.push_back(first);
		while (!to_do.empty())
		{
			uint32_t here = to_do.back();
			to_do.pop_back();
			for (const route_graph::way_out* way = graph.begin(here); way != graph.end(here); way++)
			{
				if (m_costs[way->along] == FOR_EVER || of_junction[way->to] != road_map::NONE) continue;
				of_junction[way->to] = piece;
				to_do.push_back(way->to);
			}
		}
		m_part_of_piece.push_back(road_map::NONE);
	}
	for (uint32_t i = 0; i < m_roads->spots(); i++)
	{
		const road_map::spot& spot = m_roads->at(i);
		bool open = spot.junction != road_map::NONE || m_costs[spot.along] != FOR_EVER;
		m_piece_of.push_back(open ? of_junction[m_ends[i].junction[0]] : road_map::NONE);
		if (m_piece_of[i] != road_map::NONE) m_part_of_piece[m_piece_of[i]] = m_ends[i].part;
	}
}

double road_network::squares_a_minute(double limit) const
{
	//people on foot are never slowed down by a speed limit
	return std::min(m_pace, m_on_foot || limit == 0 ? m_pace : limit * m_squares_an_hour / 60);
}

void road_network::work_out_costs(const std::vector<double>& limits)
{
	for (size_t i = 0; i < limits.size(); i++)
	{
		m_per_square.push_back(limits[i] < 0 ? FOR_EVER : 1 / squares_a_minute(limits[i]));
		m_costs.push_back(m_roads->stretches()[i].length * m_per_square.back());
	}
}

// Each stretch takes as long as it does by the quickest of the open roads along it, each at the lowest share of its usual
// speed that anybody has asked for in that direction.
void road_network::slow_down(const std::vector<bool>& closed, const std::vector<slower_part>& slower)
{
	std::vector<std::vector<const slower_part*>> of_road(closed.size());
	for (const slower_part& part : slower) of_road[part.road].push_back(&part);
	std::vector<std::pair<double, double>> best(m_roads->stretches().size(), { 0, 0 }); // squares a minute, there and back
	std::vector<bool> touched(best.size(), false);
	for (const road_map::road_along& one : m_roads->roads_along())
	{
		if (closed[one.road]) continue;
		uint32_t length = m_roads->stretches()[one.along].length;
		double with_the_road = 1, against_it = 1;
		for (const slower_part* part : of_road[one.road])
		{
			if (std::min(part->begins, part->ends) > one.at || std::max(part->begins, part->ends) < one.at + length) continue;
			double& share = part->begins < part->ends ? with_the_road : against_it;
			share = std::min(share, part->speed);
			touched[one.along] = true;
		}
		double usual = squares_a_minute(one.speed);
		best[one.along].first = std::max(best[one.along].first, usual * (one.same_way ? with_the_road : against_it));
		best[one.along].second = std::max(best[one.along].second, usual * (one.same_way ? against_it : with_the_road));
	}
	std::vector<double> back = m_per_square;
	bool differ = false;
	for (size_t i = 0; i < best.size(); i++)
	{
		if (!touched[i]) continue;
		m_per_square[i] = 1 / best[i].first;
		back[i] = 1 / best[i].second;
		m_costs[i] = m_roads->stretches()[i].length * m_per_square[i];
		differ = differ || m_per_square[i] != back[i];
	}
	if (!differ) return;
	m_per_square_back = back;
	for (size_t i = 0; i < back.size(); i++) m_costs_back.push_back(m_roads->stretches()[i].length * back[i]);
}

void road_network::work_out_ends()
{
	for (uint32_t i = 0; i < m_roads->spots(); i++)
	{
		uint32_t ends[2];
		const road_map::spot& spot = m_roads->at(i);
		if (ends_of(spot, ends) == 1) ends[1] = ends[0];
		m_ends.push_back({ { ends[0], ends[1] }, { (float)to_end(spot, ends[0]), (float)to_end(spot, ends[1]) }, spot.x, spot.y, m_roads->part(i) });
		if (!same_both_ways()) m_from_ends.push_back({ { (float)from_end(spot, ends[0]), (float)from_end(spot, ends[1]) } });
	}
}

void road_network::keep_pace(vehicle_way& way) const
{
	double x = way.from_x, y = way.from_y;
	for (road_leg& next : way.legs)
	{
		double across = next.to.first - x, up = next.to.second - y;
		if (next.along != road_map::NONE)
		{
			const road_map::spot& start = m_roads->junction(m_roads->stretches()[next.along].start), & end = m_roads->junction(m_roads->stretches()[next.along].end);
			bool there = across * ((double)end.x - start.x) + up * ((double)end.y - start.y) > 0;
			double each = there || same_both_ways() ? m_per_square[next.along] : m_per_square_back[next.along];
			if (each != FOR_EVER) next.minutes = (std::abs(across) + std::abs(up)) * each;
		}
		x = next.to.first;
		y = next.to.second;
	}
}

double road_network::cost_from(uint32_t here, const route_graph::way_out& next) const
{
	return same_both_ways() || m_roads->stretches()[next.along].start == here ? m_costs[next.along] : m_costs_back[next.along];
}

double road_network::cost_back(uint32_t here, const route_graph::way_out& next) const
{
	return same_both_ways() || m_roads->stretches()[next.along].start != here ? m_costs[next.along] : m_costs_back[next.along];
}

bool road_network::along_a_closed_road(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) const
{
	if (m_closed_from.empty() || (x1 == x2 && y1 == y2)) return false;
	return (m_closed_from[(size_t)std::min(y1, y2) * m_roads->width() + std::min(x1, x2)] & (y1 == y2 ? ACROSS : UP)) != 0;
}

bool road_network::leads_on(uint32_t junction) const
{
	const route_graph& graph = m_roads->graph();
	return std::any_of(graph.begin(junction), graph.end(junction), [&](const route_graph::way_out& way) { return m_costs[way.along] != FOR_EVER; });
}

bool road_network::between_junctions(uint32_t x, uint32_t y) const
{
	const road_map::spot& nearest = m_roads->at(m_roads->nearest(x, y));
	return nearest.x == x && nearest.y == y && nearest.junction == road_map::NONE;
}

// Whether a closed stretch goes along any side of any square in the rectangle between two corners.
bool road_network::closed_within(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) const
{
	uint32_t low_x = std::min(x1, x2), high_x = std::max(x1, x2), low_y = std::min(y1, y2), high_y = std::max(y1, y2);
	if ((uint64_t)(high_x - low_x + 1) * (high_y - low_y + 1) < m_closed.size()) //which is quicker, and comes to the same
	{
		for (uint32_t y = low_y; y <= high_y; y++) for (uint32_t x = low_x; x <= high_x; x++)
		{
			uint8_t closed = m_closed_from[(size_t)y * m_roads->width() + x];
			if ((x < high_x && (closed & ACROSS)) || (y < high_y && (closed & UP))) return true;
		}
		return false;
	}
	return std::any_of(m_closed.begin(), m_closed.end(), [&](uint32_t which)
	{
		const road_map::spot& start = m_roads->junction(m_roads->stretches()[which].start), & end = m_roads->junction(m_roads->stretches()[which].end);
		auto overlap = [](uint32_t a, uint32_t b, uint32_t c, uint32_t d) // in squares, or negative if they do not meet
		{
			return (int64_t)std::min(std::max(a, b), std::max(c, d)) - std::max(std::min(a, b), std::min(c, d));
		};
		int64_t across = overlap(start.x, end.x, x1, x2), up = overlap(start.y, end.y, y1, y2);
		return across >= 0 && up >= 0 && across + up > 0;
	});
}

// Every square a step away, what the step costs and nothing: visit(to, cost, 0).
template<typename Visit>
void road_network::beside(uint32_t square, Visit visit) const
{
	uint32_t width = m_roads->width(), x = square % width, y = square / width;
	auto step = [&](uint32_t to_x, uint32_t to_y) { visit(to_y * width + to_x, along_a_closed_road(x, y, to_x, to_y) ? OUT_OF_THE_QUESTION : 1u, 0u); };
	if (x > 0) step(x - 1, y);
	if (x + 1 < width) step(x + 1, y);
	if (y > 0) step(x, y - 1);
	if (y + 1 < width) step(x, y + 1);
}

// The first step of the quickest way over open ground, given how many there are from every square.
grid_square road_network::step_nearer(const std::vector<uint32_t>& steps, uint32_t x, uint32_t y) const
{
	uint32_t width = m_roads->width(), here = y * width + x, next = here;
	beside(here, [&](uint32_t to, uint32_t cost, uint32_t) { if (next == here && steps[to] + cost == steps[here]) next = to; });
	return { next % width, next / width };
}

const std::vector<uint32_t>& road_network::steps_to_piece(uint32_t piece, remembered_ways& kept) const
{
	if (kept.m_to_piece.empty()) kept.m_to_piece.resize(m_part_of_piece.size());
	std::vector<uint32_t>& steps = kept.m_to_piece[piece];
	if (!steps.empty()) return steps;
	uint32_t width = m_roads->width(), anywhere_on_it = width * width;
	kept.m_memory->make_room((size_t)width * width);
	kept.m_memory->m_used += (size_t)width * width;
	find_quickest(anywhere_on_it, (size_t)width * width + 1, UINT32_MAX, steps, [&](uint32_t here, auto step)
	{
		if (here != anywhere_on_it) return beside(here, step);
		for (uint32_t i = 0; i < m_piece_of.size(); i++) if (m_piece_of[i] == piece) step(m_ends[i].y * width + m_ends[i].x, 0u, 0u);
	}, [](uint32_t, uint32_t, uint32_t) {});
	steps.pop_back();
	return steps;
}

// The squares of a piece of the roads that are the fewest steps over open ground from here, all of them if there are several.
std::vector<uint32_t> road_network::nearest_on_foot(uint32_t x, uint32_t y, uint32_t piece, remembered_ways& kept) const
{
	uint32_t width = m_roads->width(), start = y * width + x;
	uint64_t key = (uint64_t)start << 32 | piece;
	auto known = kept.m_nearest_on_foot.find(key);
	if (known != kept.m_nearest_on_foot.end()) return known->second;
	const std::vector<uint32_t>& steps = steps_to_piece(piece, kept);
	std::vector<uint32_t> found, to_do{ start };
	std::unordered_set<uint32_t> seen{ start };
	while (!to_do.empty())
	{
		uint32_t here = to_do.back();
		to_do.pop_back();
		if (steps[here] == 0) found.push_back(m_roads->nearest(here % width, here / width));
		else beside(here, [&](uint32_t to, uint32_t cost, uint32_t) { if (steps[to] + cost == steps[here] && seen.insert(to).second) to_do.push_back(to); });
	}
	std::sort(found.begin(), found.end());
	kept.m_memory->make_room(found.size());
	kept.m_memory->m_used += found.size();
	return kept.m_nearest_on_foot[key] = found;
}

std::vector<grid_square> road_network::to_park(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, const std::function<double(uint32_t, uint32_t)>& walk, remembered_ways& kept) const
{
	std::vector<grid_square> squares;
	uint32_t piece = m_piece_of.empty() ? road_map::NONE : m_piece_of[m_roads->door(x1, y1)];
	if (piece == road_map::NONE) return squares;
	uint64_t key = ((uint64_t)y2 * m_roads->width() + x2) << 32 | piece;
	auto known = kept.m_to_park.find(key);
	std::vector<uint32_t> best;
	if (known != kept.m_to_park.end()) best = known->second;
	else
	{
		//No walk is shorter than the plain distance, so only junctions nearer than the best walk so far need looking at
		std::vector<std::pair<double, uint32_t>> nearest;
		for (uint32_t i = 0; i < m_roads->junctions(); i++)
		{
			const road_map::spot& spot = m_roads->junction(i);
			if (m_piece_of[m_roads->nearest(spot.x, spot.y)] == piece) nearest.push_back({ ::apart(spot.x, spot.y, x2, y2), i });
		}
		std::sort(nearest.begin(), nearest.end());
		double least = FOR_EVER;
		for (auto [at_least, i] : nearest)
		{
			if (at_least > least) break;
			double left = walk(m_roads->junction(i).x, m_roads->junction(i).y);
			if (left < least) best.clear();
			if (left <= least) best.push_back(i);
			least = std::min(least, left);
		}
		kept.m_memory->make_room(best.size());
		kept.m_memory->m_used += best.size();
		kept.m_to_park[key] = best;
	}
	for (uint32_t junction : best) squares.push_back({ m_roads->junction(junction).x, m_roads->junction(junction).y });
	return squares;
}

// The next square to make for on the way over open ground, stepping across closed roads but never along them, unless they
// are so hemmed in that there is no other way out.
grid_square road_network::over_open_ground(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, remembered_ways& kept) const
{
	if (!closed_within(x1, y1, x2, y2)) return { x2, y2 };
	//Turning one corner is nearly always enough. Each step on the way there leaves the same corner open.
	if (!closed_within(x1, y1, x2, y1) && !closed_within(x2, y1, x2, y2)) return x1 == x2 ? grid_square{ x2, y2 } : grid_square{ x2, y1 };
	if (!closed_within(x1, y1, x1, y2) && !closed_within(x1, y2, x2, y2)) return y1 == y2 ? grid_square{ x2, y2 } : grid_square{ x1, y2 };

	uint32_t width = m_roads->width();
	std::vector<uint32_t>& steps = kept.m_over_open_ground[y2 * width + x2];
	if (steps.empty())
	{
		kept.m_memory->make_room((size_t)width * width); // which may forget this one too
		std::vector<uint32_t>& found = kept.m_over_open_ground[y2 * width + x2];
		kept.m_memory->m_used += (size_t)width * width;
		find_quickest(y2 * width + x2, (size_t)width * width, UINT32_MAX, found, [&](uint32_t here, auto step) { beside(here, step); }, [](uint32_t, uint32_t, uint32_t) {});
		return over_open_ground(x1, y1, x2, y2, kept);
	}
	return step_nearer(steps, x1, y1);
}

// Follow open roads as far as they go. Someone who starts on one that is open leaves it at the point nearest the door.
// Someone cut off from the start crosses to the roads the door is on, or if that is cut off as well, to whichever piece of
// them leaves the least open ground to cross. They go straight there if that is no more open ground than going by road.
road_network::walking_plan road_network::plan_walk(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, remembered_ways& kept) const
{
	walking_plan plan;
	double straight = ::apart(x1, y1, x2, y2);
	plan.squares = straight;
	uint32_t door = m_roads->door(x2, y2), part = m_ends[door].part, near = m_roads->way_onto(part, x1, y1);
	uint32_t begins = m_piece_of[near], ends = m_piece_of[door];
	if (straight_there(x1, y1, x2, y2, near, door) || (near == door && ends == road_map::NONE)) return plan;
	if (begins == ends && ends != road_map::NONE && !closed_within(x1, y1, m_ends[near].x, m_ends[near].y))
	{
		return { ends, door, false, apart(x1, y1, near) + cost_between(near, door, kept) + apart(x2, y2, door) };
	}
	plan.leaves_the_roads = true;
	double least = straight;
	auto consider = [&](uint32_t piece)
	{
		//over open ground until they are beside the road, as next_step_round_closures does it
		uint32_t x = x1, y = y1, join;
		double before = 0;
		while (true)
		{
			join = m_roads->way_onto(part, x, y);
			if (m_piece_of[join] == piece && !closed_within(x, y, m_ends[join].x, m_ends[join].y)) break;
			std::tie(x, y) = step_nearer(steps_to_piece(piece, kept), x, y);
			before++;
		}
		before += apart(x, y, join);
		double after = piece == ends ? apart(x2, y2, door) : really(steps_to_piece(piece, kept)[y2 * m_roads->width() + x2]);
		if (before + after > least || (before + after == least && plan.piece == road_map::NONE)) return;
		walking_plan by_road{ piece, door, true, FOR_EVER };
		for (uint32_t spot : piece == ends ? std::vector<uint32_t>{ door } : nearest_on_foot(x2, y2, piece, kept))
		{
			double squares = before + cost_between(join, spot, kept) + after;
			if (squares >= by_road.squares) continue;
			by_road.squares = squares;
			by_road.leave_at = spot;
		}
		if (before + after == least && by_road.squares >= plan.squares) return;
		least = before + after;
		plan = by_road;
	};
	if (begins != road_map::NONE) consider(begins);
	else if (ends != road_map::NONE) consider(ends);
	else for (uint32_t piece = 0; piece < m_part_of_piece.size(); piece++) if (m_part_of_piece[piece] == part) consider(piece);
	return plan;
}

double road_network::walk(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, remembered_ways& kept) const
{
	//Any crossing of open ground is a step or two more than this says if it starts or finishes on a closed road
	if (!all_open()) return plan_walk(x1, y1, x2, y2, kept).squares;
	uint32_t door = m_roads->door(x2, y2), part = m_ends[door].part, near = m_roads->way_onto(part, x1, y1);
	if (straight_there(x1, y1, x2, y2, near, door)) return ::apart(x1, y1, x2, y2);
	return apart(x1, y1, near) + cost_between(near, door, kept) + apart(x2, y2, door);
}

grid_square road_network::next_step(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, walking_heading& remembered, remembered_ways& kept) const
{
	if (!all_open()) return next_step_round_closures(x1, y1, x2, y2, remembered, kept);
	uint32_t door = m_roads->door(x2, y2), part = m_ends[door].part, near = m_roads->way_onto(part, x1, y1);
	if (straight_there(x1, y1, x2, y2, near, door)) return { x2, y2 };
	return along_the_roads(x1, y1, x2, y2, near, door, remembered, kept);
}

// Over open ground to the piece of the roads they mean to use, along it to where they leave it, and over open ground from
// there. The first of these gets shorter with every step, wherever they stand, so nobody goes to and fro.
grid_square road_network::next_step_round_closures(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, walking_heading& remembered, remembered_ways& kept) const
{
	if (!remembered.keeps_to_the_plan(m_version, x1, y1, x2, y2))
	{
		walking_plan plan = plan_walk(x1, y1, x2, y2, kept);
		remembered = walking_heading();
		remembered.m_version = m_version;
		remembered.m_plan_x = x2;
		remembered.m_plan_y = y2;
		remembered.m_piece = plan.piece;
		remembered.m_leave_at = plan.leave_at;
		remembered.m_just_left_the_roads = plan.leaves_the_roads;
	}
	remembered.m_end_x = UINT32_MAX; //no street to follow, until along_the_roads finds one
	auto going_to = [&](grid_square next)
	{
		remembered.m_low_x = std::min(x1, next.first);
		remembered.m_high_x = std::max(x1, next.first);
		remembered.m_low_y = std::min(y1, next.second);
		remembered.m_high_y = std::max(y1, next.second);
		return next;
	};
	uint32_t piece = remembered.m_piece, leave_at = remembered.m_leave_at;
	if (piece != road_map::NONE)
	{
		const both_ends& leaves = m_ends[leave_at];
		uint32_t near = m_roads->way_onto(leaves.part, x1, y1);
		bool there = leaves.x == x1 && leaves.y == y1;
		if (m_roads->door(x2, y2) == leave_at) there = there || (::between(x1, leaves.x, x2) && ::between(y1, leaves.y, y2)); //or already past it
		if (there) remembered.m_piece = road_map::NONE;
		else if (m_piece_of[near] == piece && !closed_within(x1, y1, m_ends[near].x, m_ends[near].y))
		{
			return going_to(along_the_roads(x1, y1, x2, y2, near, leave_at, remembered, kept));
		}
		else return going_to(step_nearer(steps_to_piece(piece, kept), x1, y1));
	}
	going_to({ x1, y1 });
	return over_open_ground(x1, y1, x2, y2, kept);
}

// Onto the road at one square of it, and along to another, on the way to somewhere.
grid_square road_network::along_the_roads(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, uint32_t near, uint32_t leave_at, walking_heading& remembered, remembered_ways& kept) const
{
	uint32_t part = m_ends[leave_at].part;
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
	way along = between(near, leave_at, kept);
	uint32_t next = along.first;
	if (next != road_map::NONE && next == here.junction) next = next == along.last ? road_map::NONE : onwards(next, along.last, kept).to;
	const road_map::spot& to = next == road_map::NONE ? m_roads->at(leave_at) : m_roads->junction(next);
	//Each step from here to there makes this way shorter by one, and no other can get shorter by more, so it stays the best
	remembered.m_from_x = x1;
	remembered.m_from_y = y1;
	remembered.m_to_x = to.x;
	remembered.m_to_y = to.y;
	remembered.m_end_x = x2;
	remembered.m_end_y = y2;
	remembered.m_door_x = m_ends[leave_at].x;
	remembered.m_door_y = m_ends[leave_at].y;
	return { to.x, to.y };
}

road_network::link road_network::between_doors(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, remembered_ways& kept) const
{
	uint32_t near = m_roads->door(x1, y1), door = m_roads->door(x2, y2);
	if (m_ends[near].part != m_ends[door].part) return link::NEVER_LAID;
	return cost_between(near, door, kept) == FOR_EVER ? link::CLOSED : link::OPEN;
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
	double x = x1, y = y1;
	const road_leg* on = find_leg(known.legs, left, x, y);
	where = { x2, y2 };
	if (!on) return true;
	double along_it = left / on->minutes;
	where = { (uint32_t)std::lround(x + (on->to.first - x) * along_it), (uint32_t)std::lround(y + (on->to.second - y) * along_it) };
	return true;
}

std::vector<road_leg> road_network::legs(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, remembered_ways& kept) const
{
	remembered_ways::known_drive found;
	find_drive(x1, y1, x2, y2, found, kept);
	return found.legs;
}

void road_network::find_drive(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, remembered_ways::known_drive& found, remembered_ways& kept) const
{
	found.legs.clear();
	uint32_t near = m_roads->door(x1, y1), door = m_roads->door(x2, y2);
	if (no_use(x1, y1, x2, y2, near, door)) return;
	way along = between(near, door, kept);
	if (along.cost == FOR_EVER) return;
	found.minutes = off_road(x1, y1, near) + along.cost + off_road(x2, y2, door);
	auto then = [&](const road_map::spot& to, double minutes, uint32_t stretch) { found.legs.push_back({ { to.x, to.y }, minutes, to.junction, stretch }); };
	then(m_roads->at(near), off_road(x1, y1, near), road_map::NONE);
	if (along.first != road_map::NONE)
	{
		then(m_roads->junction(along.first), to_end(m_roads->at(near), along.first), m_roads->at(near).along);
		for (uint32_t here = along.first; here != along.last;)
		{
			route_graph::way_out next = onwards(here, along.last, kept);
			then(m_roads->junction(next.to), cost_from(here, next), next.along);
			here = next.to;
		}
		then(m_roads->at(door), from_end(m_roads->at(door), along.last), m_roads->at(door).along);
	}
	else then(m_roads->at(door), along.cost, m_roads->at(door).along);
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
	return (::between(x1, gate.x, x2) && ::between(y1, gate.y, y2)) || no_use(x1, y1, x2, y2, near, door);
}

// From a square of road to a junction at an end of the stretch it is on.
double road_network::to_end(const road_map::spot& spot, uint32_t junction) const
{
	if (spot.junction != road_map::NONE) return 0;
	const road_map::stretch& along = m_roads->stretches()[spot.along];
	if (junction == along.start && !same_both_ways()) return spot.from_start * m_per_square_back[spot.along];
	return (junction == along.start ? spot.from_start : along.length - spot.from_start) * m_per_square[spot.along];
}

// And back from there.
double road_network::from_end(const road_map::spot& spot, uint32_t junction) const
{
	if (same_both_ways() || spot.junction != road_map::NONE) return to_end(spot, junction);
	const road_map::stretch& along = m_roads->stretches()[spot.along];
	return junction == along.start ? spot.from_start * m_per_square[spot.along] : (along.length - spot.from_start) * m_per_square_back[spot.along];
}

// The cost alone of what comes next, which is asked for far more often than the way.
double road_network::cost_between(uint32_t from, uint32_t to, remembered_ways& kept) const
{
	const both_ends& start = m_ends[from], & finish = m_ends[to];
	if (start.junction[0] == finish.junction[0] && start.junction[1] == finish.junction[1]) return between(from, to, kept).cost;
	kept.make_room();
	//someone choosing where to go asks about many places from the same one, so it is quicker to look from this end
	const float* one = costs_from(start.junction[0], kept).data(), * other = costs_from(start.junction[1], kept).data();
	const float* last_bit = same_both_ways() ? finish.cost : m_from_ends[to].cost;
	float a = std::min(start.cost[0] + one[finish.junction[0]], start.cost[1] + other[finish.junction[0]]) + last_bit[0];
	float b = std::min(start.cost[0] + one[finish.junction[1]], start.cost[1] + other[finish.junction[1]]) + last_bit[1];
	return std::min(a, b);
}

road_network::way road_network::between(uint32_t from, uint32_t to, remembered_ways& kept) const
{
	const road_map::spot& start = m_roads->at(from), & finish = m_roads->at(to);
	way best;
	if (from == to) { best.cost = 0; return best; }
	if (start.junction == road_map::NONE && start.along == finish.along)
	{
		bool there = same_both_ways() || start.from_start < finish.from_start;
		best.cost = std::abs((double)start.from_start - finish.from_start) * (there ? m_per_square : m_per_square_back)[start.along];
	}
	kept.make_room();
	uint32_t starts[2], finishes[2];
	int start_count = ends_of(start, starts), finish_count = ends_of(finish, finishes);
	for (int f = 0; f < finish_count; f++)
	{
		const std::vector<float>& costs = costs_to(finishes[f], kept);
		double last_bit = from_end(finish, finishes[f]);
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
	const std::vector<float>& costs = costs_to(goal, kept);
	route_graph::way_out best{ goal, 0 };
	double least = std::numeric_limits<double>::infinity();
	for (const route_graph::way_out* way = m_roads->graph().begin(here); way != m_roads->graph().end(here); way++)
	{
		double cost = cost_from(here, *way) + costs[way->to];
		if (costs[way->to] < costs[here] && cost < least)
		{
			least = cost;
			best = *way;
		}
	}
	return best;
}

// The quickest ways from a junction change only if a stretch that has become quicker makes for a better one, or if one that has
// become slower was part of the only quickest way to somewhere. It is enough to look at where each such stretch leads to: if
// every place can still be reached in the same time from the one before it, the times are all what they were. The sums have
// to be done just as find_quickest does them, down to the rounding.
void road_network::keep_what_holds(const road_network& was, const remembered_ways& before, remembered_ways& kept) const
{
	struct change { uint32_t from, to; double cost_was, cost; };
	std::vector<change> changes;
	for (uint32_t i = 0; i < m_costs.size(); i++)
	{
		const road_map::stretch& one = m_roads->stretches()[i];
		double back_was = was.same_both_ways() ? was.m_costs[i] : was.m_costs_back[i], back = same_both_ways() ? m_costs[i] : m_costs_back[i];
		if (m_costs[i] != was.m_costs[i]) changes.push_back({ one.start, one.end, was.m_costs[i], m_costs[i] });
		if (back != back_was) changes.push_back({ one.end, one.start, back_was, back });
	}
	const route_graph& graph = m_roads->graph();
	auto still_holds = [&](const std::vector<float>& costs, bool outwards)
	{
		return std::all_of(changes.begin(), changes.end(), [&](const change& one)
		{
			uint32_t here = outwards ? one.from : one.to, there = outwards ? one.to : one.from; // the first is nearer the junction
			if (costs[there] == std::numeric_limits<float>::infinity()) return true;
			if ((float)(costs[here] + std::min(one.cost, one.cost_was)) > costs[there]) return true; // no use then or now
			if (one.cost < one.cost_was) return (float)(costs[here] + one.cost) == costs[there];
			return std::any_of(graph.begin(there), graph.end(there), [&](const route_graph::way_out& next)
			{
				double cost = outwards ? cost_back(there, next) : cost_from(there, next);
				return costs[next.to] < costs[there] && (float)(costs[next.to] + cost) == costs[there];
			});
		});
	};
	route_memory& memory = *kept.m_memory;
	auto keep = [&](const std::vector<std::vector<float>>& tables, std::vector<std::vector<float>>& into, bool outwards)
	{
		if (into.empty() && !tables.empty()) into.resize(tables.size());
		for (size_t i = 0; i < tables.size(); i++)
		{
			if (tables[i].empty() || memory.m_used + tables[i].size() > memory.m_most || !still_holds(tables[i], outwards)) continue;
			into[i] = tables[i];
			memory.m_used += tables[i].size();
		}
	};
	keep(before.m_from, kept.m_from, true);
	if (!same_both_ways()) keep(was.same_both_ways() ? before.m_from : before.m_to, kept.m_to, false);
}

const std::vector<float>& road_network::costs_from(uint32_t junction, remembered_ways& kept) const
{
	std::vector<float>& costs = kept.m_from[junction];
	if (!costs.empty()) return costs;
	kept.m_memory->m_used += m_roads->junctions();
	auto nothing = [](uint32_t, uint32_t, uint32_t) {};
	const float UNREACHABLE = std::numeric_limits<float>::infinity();
	if (same_both_ways()) m_roads->graph().quickest_from(junction, m_costs, UNREACHABLE, costs, nothing);
	else m_roads->graph().quickest_where(junction, [&](uint32_t here, auto& next) { return cost_from(here, next); }, UNREACHABLE, costs, nothing);
	return costs;
}

// Unless something is slower one way than the other, the cost from a junction is also the cost to it.
const std::vector<float>& road_network::costs_to(uint32_t junction, remembered_ways& kept) const
{
	if (same_both_ways()) return costs_from(junction, kept);
	if (kept.m_to.empty()) kept.m_to.resize(m_roads->junctions());
	std::vector<float>& costs = kept.m_to[junction];
	if (!costs.empty()) return costs;
	kept.m_memory->m_used += m_roads->junctions();
	m_roads->graph().quickest_where(junction, [&](uint32_t here, auto& next) { return cost_back(here, next); },
		std::numeric_limits<float>::infinity(), costs, [](uint32_t, uint32_t, uint32_t) {});
	return costs;
}
