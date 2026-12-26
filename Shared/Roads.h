#pragma once

// The roads of a scenario as something to follow: where they join, which road is nearest to where, and which places are
// cut off. How long it takes to go along them is worked out in CovidSim/Source/Routes.cpp.

#include <cstdint>
#include <unordered_map>
#include <vector>

#include "Scenario.h"

// Puts a point into both roads wherever two of them cross, touch or run along the same squares, or one meets itself.
// Points are only added, on squares the road already went through, so nothing moves.
void join_roads(scenario& town);

// A road through this square that this user may go along, or null.
const scenario_road* road_at(const scenario& town, road_point where, road_user who);

// Calls visit(x, y) for every square a road goes through, in order. Those where it turns or joins another come once.
template<typename Visit> void for_each_square(const scenario_road& road, Visit visit)
{
	if (road.points.empty()) return;
	uint32_t x = road.points[0].x, y = road.points[0].y;
	visit(x, y);
	for (const road_point& to : road.points)
	{
		while (x != to.x || y != to.y)
		{
			if (x != to.x) x < to.x ? x++ : x--;
			else y < to.y ? y++ : y--;
			visit(x, y);
		}
	}
}

// The roads that one kind of user may go along.
class road_map
{
public:
	static constexpr uint32_t NONE = UINT32_MAX;

	// Part of a road between two junctions with nothing joining it on the way.
	struct stretch
	{
		uint32_t start = 0, end = 0; // junctions
		uint32_t length = 0;         // squares
		double speed = 0;            // kilometres an hour, or 0 for no limit
	};

	// One square of road. It is at a junction, or some way along a stretch.
	struct spot
	{
		uint32_t x = 0, y = 0;
		uint32_t junction = NONE;
		uint32_t along = NONE;    // the stretch, if it is not at a junction
		uint32_t from_start = 0;  // squares from the start of the stretch
	};

	struct way_out { uint32_t to; uint32_t along; }; // from a junction: to which other, along which stretch

	road_map(const scenario& town, road_user who);

	bool empty() const { return m_spots.empty(); }
	const std::vector<stretch>& stretches() const { return m_stretches; }
	size_t junctions() const { return m_junctions.size(); }
	const spot& at(uint32_t which) const { return m_spots[which]; }
	const spot& junction(uint32_t which) const { return m_spots[m_junctions[which]]; }
	road_point square_of(uint32_t which) const { return { m_spots[which].x, m_spots[which].y }; }

	// The spot someone at this square makes for to get onto the roads: the nearest, or the door of whoever's plot it is.
	uint32_t nearest(uint32_t x, uint32_t y) const { return m_nearest[(size_t)y * m_width + x]; }

	// The spot that a building or station on this square opens onto.
	uint32_t door(uint32_t x, uint32_t y) const
	{
		if (!m_chosen.empty())
		{
			auto found = m_chosen.find(((uint64_t)x << 32) | y);
			if (found != m_chosen.end()) return found->second;
		}
		return nearest(x, y);
	}

	// Roads that can be reached from one another have the same number.
	uint32_t network(uint32_t spot) const
	{
		const auto& here = m_spots[spot];
		return m_network[here.junction != NONE ? here.junction : m_stretches[here.along].start];
	}

	const way_out* ways_begin(uint32_t junction) const { return m_ways.data() + m_first_way[junction]; }
	const way_out* ways_end(uint32_t junction) const { return m_ways.data() + m_first_way[junction + 1]; }

private:
	uint32_t m_width = 0;
	std::vector<spot> m_spots;
	std::vector<uint32_t> m_junctions;  // to their spots
	std::vector<stretch> m_stretches;
	std::vector<way_out> m_ways;
	std::vector<uint32_t> m_first_way;
	std::vector<uint32_t> m_network;    // of each junction
	std::vector<uint32_t> m_nearest;    // spot, for each square of the town
	std::unordered_map<uint64_t, uint32_t> m_chosen;
};
