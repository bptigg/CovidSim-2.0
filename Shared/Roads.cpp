#include "Roads.h"

#include "Editor.h"

#include <algorithm>
#include <map>
#include <unordered_set>
#include <set>

namespace
{
	uint64_t key_of(uint32_t x, uint32_t y) { return ((uint64_t)x << 32) | y; }

	uint32_t apart(uint32_t a, uint32_t b) { return a < b ? b - a : a - b; }

	bool between(uint32_t value, uint32_t a, uint32_t b) { return value >= std::min(a, b) && value <= std::max(a, b); }

	bool goes_through(const road_point& from, const road_point& to, const road_point& where)
	{
		return between(where.x, from.x, to.x) && between(where.y, from.y, to.y);
	}
}

const scenario_road* road_at(const scenario& town, road_point where, road_user who)
{
	for (const scenario_road& road : town.roads)
	{
		if (!road.lets(who)) continue;
		for (size_t i = 1; i < road.points.size(); i++) if (goes_through(road.points[i - 1], road.points[i], where)) return &road;
	}
	return nullptr;
}

bool part_of_road(const scenario_road& road, road_point from, road_point to, uint32_t& begins, uint32_t& ends)
{
	std::vector<uint32_t> froms, tos;
	uint32_t along = 0;
	for (size_t i = 0; i < road.points.size(); i++)
	{
		if (i > 0) along += apart(road.points[i - 1].x, road.points[i].x) + apart(road.points[i - 1].y, road.points[i].y);
		if (road.points[i] == from) froms.push_back(along);
		if (road.points[i] == to) tos.push_back(along);
	}
	if (from == to || froms.empty() || tos.empty()) return false;
	begins = froms[0];
	ends = tos[0];
	for (uint32_t one : froms) for (uint32_t other : tos)
	{
		if (apart(one, other) >= apart(begins, ends)) continue;
		begins = one;
		ends = other;
	}
	return true;
}

void join_roads(scenario& town)
{
	// Every part of every road, by the row or column it runs along
	struct part { road_point from, to; std::vector<road_point> joins; };
	std::vector<std::vector<part>> parts(town.roads.size());
	std::unordered_map<uint32_t, std::vector<part*>> rows, columns;
	for (size_t i = 0; i < town.roads.size(); i++)
	{
		auto& points = town.roads[i].points;
		for (size_t p = 1; p < points.size(); p++) parts[i].push_back({ points[p - 1], points[p], {} });
		for (part& one : parts[i]) (one.from.y == one.to.y ? rows[one.from.y] : columns[one.from.x]).push_back(&one);
	}

	auto join = [](part& one, road_point where)
	{
		if (!(where == one.from) && !(where == one.to) && goes_through(one.from, one.to, where)) one.joins.push_back(where);
	};
	for (auto* lines : { &rows, &columns })
	{
		for (auto& [number, along] : *lines)
		{
			for (part* one : along) for (part* other : along)
			{
				if (one == other) continue;
				join(*one, other->from);
				join(*one, other->to);
			}
		}
	}
	for (auto& [y, along] : rows)
	{
		for (part* one : along)
		{
			for (uint32_t x = std::min(one->from.x, one->to.x); x <= std::max(one->from.x, one->to.x); x++)
			{
				auto found = columns.find(x);
				if (found == columns.end()) continue;
				for (part* other : found->second)
				{
					if (!goes_through(other->from, other->to, { x, y })) continue;
					join(*one, { x, y });
					join(*other, { x, y });
				}
			}
		}
	}

	for (size_t i = 0; i < town.roads.size(); i++)
	{
		if (parts[i].empty()) continue;
		std::vector<road_point> points{ parts[i][0].from };
		for (part& one : parts[i])
		{
			auto how_far = [&](const road_point& where) { return apart(where.x, one.from.x) + apart(where.y, one.from.y); };
			std::sort(one.joins.begin(), one.joins.end(), [&](auto& a, auto& b) { return how_far(a) < how_far(b); });
			one.joins.erase(std::unique(one.joins.begin(), one.joins.end()), one.joins.end());
			points.insert(points.end(), one.joins.begin(), one.joins.end());
			points.push_back(one.to);
		}
		town.roads[i].points = points;
	}
}

road_map::road_map(const scenario& town, road_user who) : m_width(town.grid_size)
{
	// Only the roads they may use, joined up in case the scenario was not made by the editor
	scenario open;
	std::vector<uint32_t> which_road; // where it is among all of them
	for (const scenario_road& road : town.roads)
	{
		if (!road.lets(who)) continue;
		which_road.push_back((uint32_t)(&road - town.roads.data()));
		open.roads.push_back(road);
	}
	if (open.roads.empty()) return;
	join_roads(open);

	std::unordered_map<uint64_t, uint32_t> junction_at;
	for (const scenario_road& road : open.roads)
	{
		for (const road_point& point : road.points)
		{
			if (!junction_at.emplace(key_of(point.x, point.y), (uint32_t)m_junctions.size()).second) continue;
			m_junctions.push_back((uint32_t)m_spots.size());
			m_spots.push_back({ point.x, point.y, (uint32_t)m_junctions.size() - 1, NONE, 0 });
		}
	}

	// Where two roads run along the same squares, whoever is there uses the faster
	std::unordered_map<uint64_t, uint32_t> stretch_between;
	auto quicker = [](double one, double other) { return other != 0 && (one == 0 || one > other); };
	for (const scenario_road& road : open.roads)
	{
		uint32_t so_far = 0;
		for (size_t i = 1; i < road.points.size(); i++)
		{
			const road_point& from = road.points[i - 1], & to = road.points[i];
			uint32_t start = junction_at[key_of(from.x, from.y)], end = junction_at[key_of(to.x, to.y)];
			auto [found, is_new] = stretch_between.emplace(key_of(std::min(start, end), std::max(start, end)), (uint32_t)m_stretches.size());
			uint32_t length = apart(from.x, to.x) + apart(from.y, to.y);
			m_roads_along.push_back({ found->second, which_road[&road - open.roads.data()], road.speed, so_far, is_new || m_stretches[found->second].start == start });
			so_far += length;
			if (!is_new)
			{
				stretch& same = m_stretches[found->second];
				if (quicker(road.speed, same.speed)) same.speed = road.speed;
				continue;
			}
			uint32_t which = (uint32_t)m_stretches.size();
			m_stretches.push_back({ start, end, length, road.speed });
			for (uint32_t i = 1; i < length; i++)
			{
				uint32_t x = from.x == to.x ? from.x : from.x < to.x ? from.x + i : from.x - i;
				uint32_t y = from.y == to.y ? from.y : from.y < to.y ? from.y + i : from.y - i;
				m_spots.push_back({ x, y, NONE, which, i });
			}
		}
	}

	std::vector<route_graph::way> ways;
	for (const stretch& one : m_stretches) ways.push_back({ one.start, one.end, true });
	m_graph = route_graph(m_junctions.size(), ways);

	m_part.assign(m_junctions.size(), NONE);
	std::vector<uint32_t> to_do;
	for (uint32_t first = 0; first < m_junctions.size(); first++)
	{
		if (m_part[first] != NONE) continue;
		m_part[first] = first;
		to_do.push_back(first);
		while (!to_do.empty())
		{
			uint32_t here = to_do.back();
			to_do.pop_back();
			for (const route_graph::way_out* way = m_graph.begin(here); way != m_graph.end(here); way++)
			{
				if (m_part[way->to] != NONE) continue;
				m_part[way->to] = first;
				to_do.push_back(way->to);
			}
		}
	}

	// Spreading out from every road at once finds the nearest to each square. Each square takes the answer of the one it
	// was reached from, so someone walking to their nearest road never changes their mind about which it is.
	m_nearest.assign((size_t)m_width * m_width, NONE);
	std::vector<uint32_t> edge, next_edge;
	auto at = [this](uint32_t x, uint32_t y) { return y * m_width + x; };
	for (uint32_t i = 0; i < m_spots.size(); i++)
	{
		uint32_t square = at(m_spots[i].x, m_spots[i].y);
		m_nearest[square] = i;
		edge.push_back(square);
	}
	while (!edge.empty())
	{
		next_edge.clear();
		for (uint32_t square : edge)
		{
			uint32_t x = square % m_width, y = square / m_width;
			auto reach = [&](uint32_t to)
			{
				if (m_nearest[to] != NONE) return;
				m_nearest[to] = m_nearest[square];
				next_edge.push_back(to);
			};
			if (x > 0) reach(square - 1);
			if (x + 1 < m_width) reach(square + 1);
			if (y > 0) reach(square - m_width);
			if (y + 1 < m_width) reach(square + m_width);
		}
		std::swap(edge, next_edge);
	}

	// A chosen door may not be on the nearest road. The ground between it and the building goes with it, or whoever came
	// out would turn back for the nearest road after a step. Plots may overlap, and then the later has the ground, but not
	// if its door is on roads that do not join the other's: people could be sent to and fro between the two for ever.
	for (const scenario_door& door : town.doors)
	{
		uint32_t onto = m_nearest[at(door.onto.x, door.onto.y)];
		if (!(square_of(onto) == door.onto)) continue; // on a road these users cannot take
		m_chosen[key_of(door.building.x, door.building.y)] = onto;
		std::vector<uint64_t> plot;
		bool clash = false;
		for (uint32_t y = std::min(door.building.y, door.onto.y); y <= std::max(door.building.y, door.onto.y); y++)
		{
			for (uint32_t x = std::min(door.building.x, door.onto.x); x <= std::max(door.building.x, door.onto.x); x++)
			{
				if (square_of(m_nearest[at(x, y)]) == road_point{ x, y }) continue; // a road
				auto taken = m_plots.find(key_of(x, y));
				if (taken != m_plots.end() && part(taken->second) != part(onto)) clash = true;
				plot.push_back(key_of(x, y));
			}
		}
		if (!clash) for (uint64_t square : plot) m_plots[square] = onto;
	}
}

std::vector<road_junction> list_junctions(const scenario& town)
{
	std::vector<road_junction> junctions;
	std::unordered_map<uint64_t, size_t> places;
	for (const scenario_road& road : town.roads)
	{
		for (const road_point& point : road.points)
		{
			auto [found, is_new] = places.emplace(key_of(point.x, point.y), junctions.size());
			if (is_new) junctions.push_back({ point, {} });
			auto& roads = junctions[found->second].roads;
			if (roads.empty() || roads.back() != road.name) roads.push_back(road.name); // once, if it crosses itself
		}
	}
	return junctions;
}

std::vector<listed_door> list_doors(const scenario& town)
{
	std::vector<listed_door> doors;
	road_map paths(town, road_user::FOOT);
	if (paths.empty()) return doors;
	std::unordered_map<uint64_t, const std::string*> names; // of the first road through each square
	for (const scenario_road& road : town.roads)
	{
		if (road.on_foot) for_each_square(road, [&](uint32_t x, uint32_t y) { names.emplace(key_of(x, y), &road.name); });
	}
	std::unordered_map<uint64_t, bool> chosen;
	for (const scenario_door& door : town.doors) chosen[key_of(door.building.x, door.building.y)] = true;
	auto add = [&](const std::string& what, uint32_t x, uint32_t y)
	{
		road_point onto = paths.square_of(paths.door(x, y));
		doors.push_back({ what, { x, y }, onto, *names[key_of(onto.x, onto.y)], chosen.count(key_of(x, y)) > 0 });
	};
	std::unordered_set<uint64_t> listed; // homes that share a square share its door
	for (auto& building : town.buildings) if (listed.insert(key_of(building.x, building.y)).second) add(type_name(building.type), building.x, building.y);
	for (auto& station : town.stations) add("station", station.x, station.y);
	return doors;
}

size_t road_map::parts() const
{
	size_t count = 0;
	for (uint32_t i = 0; i < m_part.size(); i++) count += m_part[i] == i;
	return count;
}

std::vector<std::string> cut_off_places(const scenario& town, size_t most_named)
{
	std::vector<std::string> problems;
	if (town.roads.empty()) return problems;

	struct place { std::string what; uint32_t x, y; };
	std::vector<place> places;
	for (auto& building : town.buildings) places.push_back({ type_name(building.type), building.x, building.y });
	for (auto& station : town.stations) places.push_back({ "station", station.x, station.y });

	for (road_user who : { road_user::FOOT, road_user::CAR })
	{
		if (places.empty() || (who == road_user::CAR && town.cars.owned == 0)) continue;
		std::string way = who == road_user::FOOT ? "No way on foot by road" : "No way by car by road";
		road_map roads(town, who);
		if (roads.empty())
		{
			problems.push_back(way + " anywhere in the town.");
			continue;
		}
		std::map<uint32_t, size_t> served;
		for (const place& one : places) served[roads.part(roads.door(one.x, one.y))]++;
		auto main = std::max_element(served.begin(), served.end(), [](auto& a, auto& b) { return a.second < b.second; });
		size_t cut_off = 0;
		std::string names;
		std::set<std::pair<uint32_t, uint32_t>> named;
		for (const place& one : places)
		{
			if (roads.part(roads.door(one.x, one.y)) == main->first) continue;
			if (!named.insert({ one.x, one.y }).second) continue; // once for all the homes on a square
			if (cut_off++ < most_named) names += (names.empty() ? "" : ", ") + one.what + " " + std::to_string(one.x) + " " + std::to_string(one.y);
		}
		if (cut_off == 0) continue;
		if (cut_off > most_named) names += " and " + std::to_string(cut_off - most_named) + " more";
		problems.push_back(way + " to the rest of the town from " + std::to_string(cut_off) + (cut_off == 1 ? " place: " : " places: ") + names + ".");
	}

	road_map roads(town, road_user::BUS);
	for (auto& line : town.lines)
	{
		if (line.type != transport_type::BUS || line.stops.size() < 2) continue;
		for (size_t i = 0; i + (line.loop ? 0 : 1) < line.stops.size(); i++)
		{
			const scenario_station& from = town.stations[line.stops[i]], & to = town.stations[line.stops[(i + 1) % line.stops.size()]];
			if (!roads.empty() && roads.part(roads.door(from.x, from.y)) == roads.part(roads.door(to.x, to.y))) continue;
			problems.push_back("No way for buses on " + line.name + " by road from " + std::to_string(from.x) + " " + std::to_string(from.y)
				+ " to " + std::to_string(to.x) + " " + std::to_string(to.y) + ".");
		}
	}
	return problems;
}
