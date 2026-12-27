#pragma once

// The roads of a scenario as something to follow: where they join, which road is nearest to where, and which places are
// cut off. How long it takes to go along them is worked out in CovidSim/Source/Routes.cpp.

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "RouteGraph.h"
#include "Scenario.h"

// Puts a point into both roads wherever two of them cross, touch or run along the same squares, or one meets itself.
// Points are only added, on squares the road already went through, so nothing moves.
void join_roads(scenario& town);

// A road through this square that this user may go along, or null.
const scenario_road* road_at(const scenario& town, road_point where, road_user who);

// Where along a road one of its junctions is and where another is, in squares from the beginning of the road. If it goes
// through either more than once they are the two that are nearest together. False if it has no such junctions.
bool part_of_road(const scenario_road& road, road_point from, road_point to, uint32_t& begins, uint32_t& ends);

// Every square where a road begins, ends, turns, joins another or was given a junction, and the roads that go through it.
struct road_junction
{
	road_point where;
	std::vector<std::string> roads;
};
std::vector<road_junction> list_junctions(const scenario& town);

// The door of every building and then of every station. None if there is no road that people can walk along.
struct listed_door
{
	std::string what; // "house", "pub", "station"
	road_point building, onto;
	std::string road;
	bool chosen = false; // or on the nearest road, because nobody has chosen
};
std::vector<listed_door> list_doors(const scenario& town);

// Which places cannot be reached by road from most of the others, on foot and (if anyone has one) by car, and which bus
// lines have stops that no road joins. A sentence about each, naming no more places than asked; none if all is well.
// People still get to such places, but over open ground.
std::vector<std::string> cut_off_places(const scenario& town, size_t most_named = SIZE_MAX);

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

	// A road that runs along a stretch: several may run along the same one.
	struct road_along
	{
		uint32_t along;    // which stretch
		uint32_t road;     // and which of the scenario's roads
		double speed;
		uint32_t at;       // squares from where the road begins to the nearer end of the stretch
		bool same_way;     // whether the road goes from the start of the stretch to its end, rather than back
	};

	road_map(const scenario& town, road_user who);

	bool empty() const { return m_spots.empty(); }
	const std::vector<stretch>& stretches() const { return m_stretches; }
	const std::vector<road_along>& roads_along() const { return m_roads_along; }
	size_t spots() const { return m_spots.size(); }
	size_t junctions() const { return m_junctions.size(); }
	const spot& at(uint32_t which) const { return m_spots[which]; }
	const spot& junction(uint32_t which) const { return m_spots[m_junctions[which]]; }
	road_point square_of(uint32_t which) const { return { m_spots[which].x, m_spots[which].y }; }

	uint32_t width() const { return m_width; } // of the town
	uint32_t nearest(uint32_t x, uint32_t y) const { return m_nearest[(size_t)y * m_width + x]; }

	// The spot someone at this square makes for to get onto this part of the roads: the nearest, or the chosen door of
	// whoever's plot it is. If the nearest is in another part, so is the answer.
	uint32_t way_onto(uint32_t part_wanted, uint32_t x, uint32_t y) const
	{
		if (!m_plots.empty())
		{
			auto found = m_plots.find(((uint64_t)x << 32) | y);
			if (found != m_plots.end() && part(found->second) == part_wanted) return found->second;
		}
		return nearest(x, y);
	}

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

	// Which part of the roads it is in. Roads that can be reached from one another are in the same one.
	uint32_t part(uint32_t spot) const
	{
		const auto& here = m_spots[spot];
		return m_part[here.junction != NONE ? here.junction : m_stretches[here.along].start];
	}

	size_t parts() const; // how many there are that do not join

	const route_graph& graph() const { return m_graph; } // of the junctions, with the stretches as the ways between them

private:
	uint32_t m_width = 0;
	std::vector<spot> m_spots;
	std::vector<uint32_t> m_junctions;  // to their spots
	std::vector<stretch> m_stretches;
	std::vector<road_along> m_roads_along;
	route_graph m_graph;
	std::vector<uint32_t> m_part;       // of each junction
	std::vector<uint32_t> m_nearest;    // spot, for each square of the town
	std::unordered_map<uint64_t, uint32_t> m_chosen; // building to spot, for doors that were chosen
	std::unordered_map<uint64_t, uint32_t> m_plots;  // and the same for the ground between the two
};
