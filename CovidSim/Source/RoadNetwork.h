#pragma once

// The roads that one kind of user may go along, how long each takes them, and the quickest ways along them.
//
// A road_network never changes once it is made. What is worked out from it to save time is kept apart, in route_memory,
// and can be forgotten at any moment without changing an answer.

#include <cstdint>
#include <functional>
#include <memory>
#include <unordered_map>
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

	// Whether they have just set out on a walk that has to leave the roads because one is closed. Says so once a walk.
	bool has_left_the_roads()
	{
		bool just_now = m_just_left_the_roads;
		m_just_left_the_roads = false;
		return just_now;
	}

private:
	friend class road_network;
	uint32_t m_from_x = 0, m_from_y = 0, m_to_x = 0, m_to_y = 0; // the ends of a straight piece of street
	uint32_t m_end_x = UINT32_MAX, m_end_y = UINT32_MAX;         // where they are going: nowhere yet
	uint32_t m_door_x = 0, m_door_y = 0;                         // and the square of road it opens onto

	// While any road is closed, someone keeps to the plan they set out with until they arrive or the roads change. Otherwise
	// they could be sent back to the road, and off it again, for ever.
	uint32_t m_version = 0;                                      // of the roads it was made for: none yet
	uint32_t m_plan_x = 0, m_plan_y = 0;                         // where it leads
	uint32_t m_piece = 0, m_leave_at = 0;                        // the roads to follow and where to leave them, or NONE to go straight there
	uint32_t m_low_x = 0, m_high_x = 0, m_low_y = 0, m_high_y = 0; // where they may be by now, give or take a step astray
	bool m_just_left_the_roads = false;

	bool keeps_to_the_plan(uint32_t version, uint32_t x, uint32_t y, uint32_t end_x, uint32_t end_y) const
	{
		return version == m_version && end_x == m_plan_x && end_y == m_plan_y && x + 1 >= m_low_x && x <= m_high_x + 1 && y + 1 >= m_low_y && y <= m_high_y + 1;
	}

	static bool within(uint32_t value, uint32_t a, uint32_t b) { return a < b ? value >= a && value <= b : value >= b && value <= a; }
};

class remembered_ways;

// Part of a road that is slower than usual for vehicles going one way along it.
struct slower_part
{
	uint32_t road = 0;             // numbered as in the scenario
	uint32_t begins = 0, ends = 0; // squares along it from its first; they go from the one to the other
	double speed = 1;              // the share of the usual speed that is left

	bool operator==(const slower_part&) const = default;
};

// A piece of a vehicle's way, in a straight line.
struct road_leg
{
	grid_square to;
	double minutes;
	uint32_t junction = road_map::NONE; // that it ends at, if it does
	uint32_t along = road_map::NONE;    // the stretch of road that it is part of, if it is

	bool operator==(const road_leg&) const = default;
};

// A way for a vehicle to follow from wherever it is, which need not be the middle of a square.
struct vehicle_way
{
	double from_x = 0, from_y = 0;
	std::vector<road_leg> legs;
	uint32_t junction = road_map::NONE; // that it starts at, if it does

	double minutes() const;
	grid_square at(double share) const;      // where it is after this share of the minutes, from 0 to 1
	vehicle_way after(double share) const;   // what is left of it then
	void then(const vehicle_way& next);      // and after that this, which starts where it ends
	bool same_streets(const vehicle_way& other) const;   // whether the two go the same way, however long they take
	bool same_and_as_quick(const vehicle_way& other) const;
};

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
	size_t tables() const; // of the costs from or to one junction, that are known by now

private:
	friend class road_network;
	friend class route_memory;

	std::shared_ptr<route_memory> m_memory;
	std::vector<std::vector<float>> m_from; // from each junction, the cost to every other; empty until wanted
	std::vector<std::vector<float>> m_to;   // and to each from every other, where that is not the same

	// The latest drives, and how many of them to keep, as a power of two: far more than are ever on the move at once.
	static constexpr int DRIVES_KEPT = 10;
	static constexpr uint64_t NO_JOURNEY = UINT64_MAX;
	struct known_drive { uint64_t journey = NO_JOURNEY; double minutes = 0; std::vector<road_leg> legs; }; // none if it does not go by road
	std::vector<known_drive> m_drives;

	std::unordered_map<uint32_t, std::vector<uint32_t>> m_over_open_ground; // to a square, the steps from every other

	// While roads are closed: the steps from every square to each piece of the roads that is still joined up (empty until
	// wanted), and for a square and a piece, where along it is nearest to there on foot.
	std::vector<std::vector<uint32_t>> m_to_piece;
	std::unordered_map<uint64_t, std::vector<uint32_t>> m_nearest_on_foot; // spots
	std::unordered_map<uint64_t, std::vector<uint32_t>> m_to_park;         // junctions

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

	// The same roads with these ones closed, numbered as in the scenario, and all the others open. Everything stays where
	// it was, doors as well. Going along a closed one costs more than can be counted. The others are as quick as they ever
	// are, but for these parts, and nobody on foot is slowed down.
	road_network(const road_network& roads, const std::vector<bool>& closed, const std::vector<slower_part>& slower, uint32_t version);

	bool empty() const { return m_roads->empty(); }
	uint32_t version() const { return m_version; } // 0 for the roads as they were laid; no two have the same
	bool all_open() const { return m_closed.empty(); }
	bool as_quick_as(const road_network& other) const { return m_per_square == other.m_per_square && m_per_square_back == other.m_per_square_back; }
	bool same_both_ways() const { return m_costs_back.empty(); } // whether going back always takes as long as going there

	// Goes through what was remembered about the same roads, with the same ones closed, when some were quicker or slower than now,
	// and keeps whatever has not changed. That is exactly what working it all out again would give.
	void keep_what_holds(const road_network& was, const remembered_ways& before, remembered_ways& kept) const;

	// Fits a way that somebody is following to how quick the roads are now, without changing where it goes. Whoever is on a
	// road that has closed goes on at the pace they were going.
	void keep_pace(vehicle_way& way) const;

	// Whether a step from this square to one beside it goes along a closed road, rather than across it or nowhere near.
	bool along_a_closed_road(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) const;

	// Whether some road that is open leads from this junction.
	bool leads_on(uint32_t junction) const;
	bool between_junctions(uint32_t x, uint32_t y) const; // whether this square is part of the way along a stretch of road
	const road_map& roads() const { return *m_roads; }

	// On foot, in squares. Where closed roads leave no way, people follow open ones to the point nearest the door and cross
	// open ground from there. If it is where they start that is cut off, they first cross to an open road.
	double walk(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, remembered_ways& kept) const;
	grid_square next_step(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, walking_heading& remembered, remembered_ways& kept) const;

	enum class link { NEVER_LAID, OPEN, CLOSED };
	link between_doors(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, remembered_ways& kept) const;

	// In minutes: negative if no road was ever laid that leads there or it is too near to need one, and infinite if one was
	// but it is closed.
	double drive(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, remembered_ways& kept) const;

	// Where a vehicle is after this share of the time that takes. False if it does not go by road.
	bool part_way(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, double share, grid_square& where, remembered_ways& kept) const;
	std::vector<road_leg> legs(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, remembered_ways& kept) const; // none if it does not

	// The junctions that a car here can get to, on roads that are open, from which there is the least left to walk: walk(x, y)
	// says how far that is. More than one if they are equally good, and none if the car is shut in.
	std::vector<grid_square> to_park(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, const std::function<double(uint32_t, uint32_t)>& walk, remembered_ways& kept) const;

private:
	// From one square of road to another: the first junction on the way and the last, or NONE for both if it passes none.
	struct way;

	std::shared_ptr<const road_map> m_roads;
	double m_pace;
	double m_squares_an_hour; // that a kilometre an hour comes to
	bool m_on_foot;
	uint32_t m_version = 0;
	std::vector<uint32_t> m_closed;     // stretches
	std::vector<uint8_t> m_closed_from; // each square: 1 if the way to the next one across is closed, 2 if up; none if none are
	std::vector<double> m_per_square; // cost of each square, for each stretch
	std::vector<double> m_costs;      // and of the whole of it
	std::vector<double> m_per_square_back, m_costs_back; // the same from its end to its start; empty if none differs
	// All there is to know about a square of road to say how far it is, kept together because it is asked for so often:
	// the ends of the stretch it is on, the cost to each, where it is, and which part of the roads it is in.
	struct both_ends { uint32_t junction[2]; float cost[2]; uint32_t x, y, part; };
	std::vector<both_ends> m_ends;
	struct from_ends { float cost[2]; };
	std::vector<from_ends> m_from_ends;    // the costs from those ends to it instead; empty if none differs
	std::vector<uint32_t> m_piece_of;      // each spot: which of the pieces that closures leave it is on, or NONE if every way from it is closed
	std::vector<uint32_t> m_part_of_piece; // empty, both of these, when no road is closed

	// How someone gets somewhere on foot while roads are closed.
	struct walking_plan
	{
		uint32_t piece = road_map::NONE, leave_at = road_map::NONE; // as walking_heading has them
		bool leaves_the_roads = false; // because one is closed
		double squares = 0;            // all told
	};
	walking_plan plan_walk(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, remembered_ways& kept) const;
	grid_square next_step_round_closures(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, walking_heading& remembered, remembered_ways& kept) const;
	grid_square along_the_roads(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, uint32_t near, uint32_t leave_at, walking_heading& remembered, remembered_ways& kept) const;
	void find_pieces();
	const std::vector<uint32_t>& steps_to_piece(uint32_t piece, remembered_ways& kept) const;
	grid_square step_nearer(const std::vector<uint32_t>& steps, uint32_t x, uint32_t y) const;
	std::vector<uint32_t> nearest_on_foot(uint32_t x, uint32_t y, uint32_t piece, remembered_ways& kept) const;
	template<typename Visit> void beside(uint32_t square, Visit visit) const;

	void work_out_costs(const std::vector<double>& limits); // for each stretch, in kilometres an hour, 0 for none, negative if closed
	void slow_down(const std::vector<bool>& closed, const std::vector<slower_part>& slower);
	void work_out_ends();
	double squares_a_minute(double limit) const; // for this user, with a speed limit in kilometres an hour, or 0
	double cost_from(uint32_t here, const route_graph::way_out& next) const; // along a way out of a junction
	double cost_back(uint32_t here, const route_graph::way_out& next) const; // and along the same way to it
	const std::vector<float>& costs_to(uint32_t junction, remembered_ways& kept) const;
	grid_square over_open_ground(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, remembered_ways& kept) const;
	bool closed_within(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) const;
	void find_drive(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, remembered_ways::known_drive& found, remembered_ways& kept) const;
	double apart(uint32_t x, uint32_t y, uint32_t spot) const;
	double off_road(uint32_t x, uint32_t y, uint32_t spot) const;
	bool no_use(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, uint32_t near, uint32_t door) const;
	bool straight_there(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, uint32_t near, uint32_t door) const;
	double to_end(const road_map::spot& spot, uint32_t junction) const;
	double from_end(const road_map::spot& spot, uint32_t junction) const;
	int ends_of(const road_map::spot& spot, uint32_t (&ends)[2]) const;
	double cost_between(uint32_t from, uint32_t to, remembered_ways& kept) const;
	way between(uint32_t from, uint32_t to, remembered_ways& kept) const;
	route_graph::way_out onwards(uint32_t here, uint32_t goal, remembered_ways& kept) const;
	const std::vector<float>& costs_from(uint32_t junction, remembered_ways& kept) const;
};
