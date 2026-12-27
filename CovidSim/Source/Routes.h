#pragma once

// The way from one square to another and how long it takes, for each way of getting about. This is the only place that
// measures the ground people cover. Walking, cars, buses, lifts, leaving on time and choosing where to go all ask here,
// so a town with roads has only this to change.
//
// It knows nothing of who is travelling or what they could catch: Travel puts whole journeys together out of these.
//
// In a town with no roads, everything goes over open ground. The ways of getting about do not measure that alike. People
// walk up and across, vehicles go in a straight line, and people judge by the straight line too when they are only
// wondering whether somewhere is near. Results depend on each, so each is kept as it was.
//
// Where there are roads, everyone goes by the quickest way along those that they may use, from the road nearest to where
// they are to the door of where they are going. All of them measure that alike. Trains, light rail and rapid transit have
// tracks of their own and still go straight. Where no road leads the whole way, people cross open ground rather than be
// stranded; cut_off_places in Roads.h says where that is.
//
// Roads can be closed, reopened and slowed down while it is in use, through close_roads and slow_roads and nothing else. What was
// worked out about the roads as they were goes then, unless somebody still holds them. Whoever is on the move at that moment has to be told:
// Simulation does that. Not for use by two threads at once.

#include <cmath>
#include <cstdint>
#include <memory>
#include <utility>

#include "RoadNetwork.h"
#include "Scenario.h"
#include "Walking.h"

class Routes
{
public:
	using square = grid_square;
	using heading = walking_heading;

	Routes() = default;
	explicit Routes(const scenario& town, size_t most_remembered = route_memory::USUAL_MOST);

	// Closes these roads, numbered as in the scenario, and opens all the others. Nobody goes along a closed road, but people
	// on foot step across it, and cross open ground for the last bit of the way where no road that is open leads to the door.
	void close_roads(const std::vector<bool>& closed);

	// Makes these parts of roads slower for cars and buses, and all the rest as quick as usual. Where several overlap the slowest
	// counts, and if another road runs along the same squares they take whichever is quicker. False if that leaves every
	// journey as it was. What is known of the ways on foot stays, as nobody walks any slower.
	bool slow_roads(const std::vector<slower_part>& slower);
	bool any_slower() const { return !m_slower.empty(); }

	// How many junctions the ways to or from are known from, for cars and buses. For tests.
	size_t ways_remembered() const;

	// The roads as they are for one kind of user, or null if there are none for them. They never change: closing one makes
	// another of these. Whoever holds this keeps it alive.
	std::shared_ptr<const road_network> roads_for(road_user who) const;

	// How long a vehicle takes to get somewhere when a road was laid that leads there, but it is closed.
	static constexpr uint32_t NO_WAY = UINT32_MAX;

	// Whether a step to the next square, on foot, goes along a closed road.
	bool along_a_closed_road(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) const
	{
		return m_on_foot.roads && m_on_foot.roads->along_a_closed_road(x1, y1, x2, y2);
	}

	// Whether someone on foot who is here and remembers this has to finish the stretch of road they are on before they think
	// again, now that a road has closed or reopened. Everyone else should forget what they remember.
	bool finishes_the_stretch(uint32_t x, uint32_t y, uint32_t end_x, uint32_t end_y, const heading& remembered) const
	{
		return m_on_foot.roads && remembered.still_leads_to(x, y, end_x, end_y) && m_on_foot.roads->between_junctions(x, y);
	}

	// On foot. How long a walk really takes, on average if people wander.
	double walk_minutes(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) const
	{
		return m_pace.minutes(m_on_foot.roads ? squares_by_road(x1, y1, x2, y2) : walking_pace::squares(x1, y1, x2, y2));
	}

	// The least the next one could be, as at_least is to how_far.
	double walk_at_least(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) const
	{
		return at_least(x1, y1, x2, y2) / WALKING_SQUARES_A_MINUTE;
	}
	// How long it looks, to someone deciding whether to walk or find a lift or a bus. Less than it really takes.
	double walk_at_a_glance(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) const
	{
		return how_far(x1, y1, x2, y2) / WALKING_SQUARES_A_MINUTE;
	}

	// The square to make for next on the way there: with no roads, the end of the walk. It depends only on where someone
	// is and where they are going, so whoever strays finds their way back. What they remember never changes it.
	square walk_towards(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, heading& remembered) const
	{
		if (!m_on_foot.roads) return { x2, y2 };
		if (remembered.still_leads_to(x1, y1, x2, y2)) return remembered.makes_for();
		return m_on_foot.roads->next_step(x1, y1, x2, y2, remembered, *m_on_foot.known);
	}
	square walk_towards(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) const
	{
		heading nothing;
		return walk_towards(x1, y1, x2, y2, nothing);
	}

	// Whether people step straight there or wander, and when they pause.
	const walking_pace& pace() const { return m_pace; }

	// By car, without the time it takes to park or to get in and out, and where a car is when it has gone this share of
	// the way, from 0 to 1.
	uint32_t drive_minutes(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) const;
	square along_the_drive(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, double share) const;

	// Where someone driving from here would leave the car if closed roads keep it from there: the junction on an open road
	// that leaves the least to walk, and of those as good the quickest to drive to. False if the car is shut in where it is.
	bool nearest_parking(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, square& where) const;

	// From one stop to the next, without the time spent standing at either, and where the vehicle is on the way.
	uint32_t ride_minutes(transport_type type, uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) const;
	square along_the_line(transport_type type, uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, double share) const;

	// The whole way for a car, or for a vehicle of a line from one stop to the next, as pieces to follow. Straight there if
	// no road was ever laid that leads there, and with no pieces at all if one was but it is closed.
	vehicle_way way_by_car(double x1, double y1, uint32_t x2, uint32_t y2) const;
	vehicle_way way_by_bus(double x1, double y1, uint32_t x2, uint32_t y2) const;

	// Whether buses can go by road from the door of one stop to that of another.
	road_network::link bus_road_between(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) const
	{
		return m_by_bus.roads ? m_by_bus.roads->between_doors(x1, y1, x2, y2, *m_by_bus.known) : road_network::link::NEVER_LAID;
	}

	// Fits what is left of a way that a vehicle is following to how quick the roads are now.
	void keep_pace(vehicle_way& way, road_user who) const;

	// The same town with every road open, though some may be slower than usual, and with none of them slower either.
	Routes with_all_open() const;
	Routes as_laid() const;

	// Cuts a way short at the first junction from which an open road leads on. False, leaving it whole, if there is none.
	bool cut_at_open_junction(vehicle_way& way, road_user who) const;

	// How far away somewhere is, in squares, to someone choosing where to go.
	double how_far(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) const
	{
		return m_on_foot.roads ? squares_by_road(x1, y1, x2, y2) : straight_line(x1, y1, x2, y2);
	}

	// The least that could be, which is quick to work out: looking through many places for the nearest, there is no need to
	// find the way to one that could not be nearer than the best so far. With no roads it is exactly the same.
	double at_least(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) const
	{
		return m_on_foot.roads ? walking_pace::squares(x1, y1, x2, y2) : straight_line(x1, y1, x2, y2);
	}

	// The same as how_far to someone asked out by friends. It is worked out another way that can differ in the last digit, which is
	// enough to give another run from the same seed, so the two stay apart until something else changes the results.
	double how_far_to_meet(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) const
	{
		return m_on_foot.roads ? squares_by_road(x1, y1, x2, y2) : std::hypot((double)x2 - x1, (double)y2 - y1);
	}

private:
	static constexpr double WALKING_SQUARES_A_MINUTE = 1.0;

	walking_pace m_pace;
	double m_car_squares_a_minute = 5;
	bool m_real_speeds = false;
	uint32_t m_metres_per_square = 80;

	// The roads for one kind of user, or null where there are none for them, and what has been worked out about them.
	struct roads_for_someone
	{
		std::shared_ptr<const road_network> roads;
		std::shared_ptr<remembered_ways> known;
	};
	roads_for_someone m_on_foot, m_by_car, m_by_bus;
	std::shared_ptr<route_memory> m_memory;
	std::vector<bool> m_closed;         // for each road of the scenario
	std::vector<slower_part> m_slower;
	uint32_t m_version = 0; // of the roads, counting each time that any closed or reopened

	const roads_for_someone& roads_of(road_user who) const { return who == road_user::FOOT ? m_on_foot : who == road_user::CAR ? m_by_car : m_by_bus; }
	vehicle_way whole_way(const roads_for_someone& by, double pace, double x1, double y1, uint32_t x2, uint32_t y2) const;
	double bus_squares_a_minute() const;

	double squares_by_road(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) const
	{
		return m_on_foot.roads->walk(x1, y1, x2, y2, *m_on_foot.known);
	}

	static double straight_line(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2)
	{
		double across = (double)x1 - x2, up = (double)y1 - y2;
		return std::sqrt(across * across + up * up);
	}
	static square part_way(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, double share)
	{
		return { (uint32_t)std::lround(x1 + ((double)x2 - x1) * share), (uint32_t)std::lround(y1 + ((double)y2 - y1) * share) };
	}
};
