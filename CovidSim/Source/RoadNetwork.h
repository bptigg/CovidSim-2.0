#pragma once

// The roads that one kind of user may go along, how long each takes them, and the quickest ways along them.
//
// A road_network never changes once it is made. What is worked out from it to save time is kept apart, in route_memory,
// and can be forgotten at any moment without changing an answer.

#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

#include "Roads.h"

using grid_square = std::pair<uint32_t, uint32_t>;

// What someone on foot remembers of the way: which junction or door they are making for along the street they are on.
// The answer only changes when they get there, leave the street or think of somewhere else to go, so there is no need
// to find the way again at every step. Nothing is lost by forgetting it, or by handing one person another's.
class walking_heading
{
public:
	// Whether what they remember is still right for someone here who is going there.
	bool still_leads_to(uint32_t x, uint32_t y, uint32_t end_x, uint32_t end_y) const
	{
		return end_x == m_end_x && end_y == m_end_y && within(x, m_from_x, m_to_x) && within(y, m_from_y, m_to_y)
			&& (x != m_to_x || y != m_to_y)
			&& !(within(x, m_door_x, end_x) && within(y, m_door_y, end_y)); // or they could turn off here
	}
	grid_square makes_for() const { return { m_to_x, m_to_y }; }

private:
	friend class road_network;
	uint32_t m_from_x = 0, m_from_y = 0, m_to_x = 0, m_to_y = 0; // the ends of a straight piece of street
	uint32_t m_end_x = UINT32_MAX, m_end_y = UINT32_MAX;         // where they are going: nowhere yet
	uint32_t m_door_x = 0, m_door_y = 0;                         // and the square of road it opens onto

	static bool within(uint32_t value, uint32_t a, uint32_t b) { return a < b ? value >= a && value <= b : value >= b && value <= a; }
};

class remembered_ways;

// How much everything that has been worked out about the ways along roads may take up, whoever uses them.
class route_memory
{
public:
	static constexpr size_t USUAL_MOST = 64'000'000; // numbers of four bytes: a quarter of a gigabyte

	explicit route_memory(size_t most_numbers = USUAL_MOST) : m_most(most_numbers) {}
	route_memory(const route_memory&) = delete;
	route_memory& operator=(const route_memory&) = delete;

	// Forgets everything if there would be no room for so many more. It can all be worked out again.
	void make_room(size_t numbers) { if (m_used + numbers > m_most) forget(); }

private:
	friend class remembered_ways;
	friend class road_network;
	size_t m_most, m_used = 0;
	std::vector<remembered_ways*> m_all;

	void forget();
};

// What has been worked out so far about one road_network.
class remembered_ways
{
public:
	remembered_ways(std::shared_ptr<route_memory> memory, size_t junctions);
	~remembered_ways();
	remembered_ways(const remembered_ways&) = delete;
	remembered_ways& operator=(const remembered_ways&) = delete;

private:
	friend class road_network;
	friend class route_memory;

	std::shared_ptr<route_memory> m_memory;
	std::vector<std::vector<float>> m_from; // from each junction, the cost to every other; empty until wanted

	// The latest drives, and how many of them to keep, as a power of two: far more than are ever on the move at once.
	static constexpr int DRIVES_KEPT = 10;
	static constexpr uint64_t NO_JOURNEY = UINT64_MAX;
	struct leg { grid_square to; double minutes; };                                                   // in a straight line
	struct known_drive { uint64_t journey = NO_JOURNEY; double minutes = 0; std::vector<leg> legs; }; // none if it does not go by road
	std::vector<known_drive> m_drives;

	void make_room() { m_memory->make_room(2 * m_from.size()); } // for two more junctions
};

// The first time anyone goes to or from a junction, the time from it to every other is worked out and kept, so that every
// later journey is a few sums. A place part of the way along a street is reached from one end of it or the other.
//
// The latest drives are kept too, because a vehicle is looked for every minute that it is on the move. Each has one place
// where it can be kept, and takes that of whatever was there.
class road_network
{
public:
	// On foot the pace is one, so that costs are in squares. In a vehicle it is squares a minute, and costs are in minutes.
	road_network(const scenario& town, road_user who, double pace);

	bool empty() const { return m_roads->empty(); }
	const road_map& roads() const { return *m_roads; }

	double walk(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, remembered_ways& kept) const;
	grid_square next_step(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, walking_heading& remembered, remembered_ways& kept) const;

	// In minutes, or negative if no road leads there or it is too near to need one.
	double drive(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, remembered_ways& kept) const;

	// Where a vehicle is after this share of the time that takes. False if it does not go by road.
	bool part_way(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, double share, grid_square& where, remembered_ways& kept) const;

private:
	// From one square of road to another: the first junction on the way and the last, or NONE for both if it passes none.
	struct way;

	std::shared_ptr<const road_map> m_roads;
	double m_pace;
	std::vector<double> m_per_square; // cost of each square, for each stretch
	std::vector<double> m_costs;      // and of the whole of it
	// All there is to know about a square of road to say how far it is, kept together because it is asked for so often:
	// the ends of the stretch it is on, the cost to each, where it is, and which part of the roads it is in.
	struct both_ends { uint32_t junction[2]; float cost[2]; uint32_t x, y, part; };
	std::vector<both_ends> m_ends;

	void find_drive(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, remembered_ways::known_drive& found, remembered_ways& kept) const;
	double apart(uint32_t x, uint32_t y, uint32_t spot) const;
	double off_road(uint32_t x, uint32_t y, uint32_t spot) const;
	bool no_use(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, uint32_t near, uint32_t door) const;
	bool straight_there(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, uint32_t near, uint32_t door) const;
	double to_end(const road_map::spot& spot, uint32_t junction) const;
	int ends_of(const road_map::spot& spot, uint32_t (&ends)[2]) const;
	double cost_between(uint32_t from, uint32_t to, remembered_ways& kept) const;
	way between(uint32_t from, uint32_t to, remembered_ways& kept) const;
	route_graph::way_out onwards(uint32_t here, uint32_t goal, remembered_ways& kept) const;
	const std::vector<float>& costs_from(uint32_t junction, remembered_ways& kept) const;
};
