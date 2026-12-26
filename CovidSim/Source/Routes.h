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
// The roads have to stay as they are while this is in use, because the ways along them are remembered. Not for use by two
// threads at once.

#include <cmath>
#include <cstdint>
#include <memory>
#include <utility>

#include "Scenario.h"
#include "Walking.h"

class road_ways;

class Routes
{
public:
	using square = std::pair<uint32_t, uint32_t>;

	Routes() = default;
	explicit Routes(const scenario& town);

	// On foot. How long a walk really takes, on average if people wander.
	double walk_minutes(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) const
	{
		return m_pace.minutes(m_on_foot ? squares_by_road(x1, y1, x2, y2) : walking_pace::squares(x1, y1, x2, y2));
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

	// What someone on foot remembers of the way: which junction or door they are making for along the street they are on.
	// The answer only changes when they get there, leave the street or think of somewhere else to go, so there is no need
	// to find the way again at every step. Nothing is lost by forgetting it, or by handing one person another's.
	class heading
	{
	public:
		// Whether what they remember is still right for someone here who is going there.
		bool still_leads_to(uint32_t x, uint32_t y, uint32_t end_x, uint32_t end_y) const
		{
			return end_x == m_end_x && end_y == m_end_y && within(x, m_from_x, m_to_x) && within(y, m_from_y, m_to_y)
				&& (x != m_to_x || y != m_to_y)
				&& !(within(x, m_door_x, end_x) && within(y, m_door_y, end_y)); // or they could turn off here
		}

	private:
		friend class Routes;
		friend class road_ways;
		uint32_t m_from_x = 0, m_from_y = 0, m_to_x = 0, m_to_y = 0; // the ends of a straight piece of street
		uint32_t m_end_x = UINT32_MAX, m_end_y = UINT32_MAX;         // where they are going: nowhere yet
		uint32_t m_door_x = 0, m_door_y = 0;                         // and the square of road it opens onto

		static bool within(uint32_t value, uint32_t a, uint32_t b) { return a < b ? value >= a && value <= b : value >= b && value <= a; }
	};

	// The square to make for next on the way there: with no roads, the end of the walk. It depends only on where someone
	// is and where they are going, so whoever strays finds their way back. What they remember never changes it.
	square walk_towards(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, heading& remembered) const
	{
		if (!m_on_foot) return { x2, y2 };
		if (remembered.still_leads_to(x1, y1, x2, y2)) return { remembered.m_to_x, remembered.m_to_y };
		return next_square(x1, y1, x2, y2, remembered);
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

	// From one stop to the next, without the time spent standing at either, and where the vehicle is on the way.
	uint32_t ride_minutes(transport_type type, uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) const;
	square along_the_line(transport_type type, uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, double share) const;

	// How far away somewhere is, in squares, to someone choosing where to go.
	double how_far(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) const
	{
		return m_on_foot ? squares_by_road(x1, y1, x2, y2) : straight_line(x1, y1, x2, y2);
	}

	// The least that could be, which is quick to work out: looking through many places for the nearest, there is no need to
	// find the way to one that could not be nearer than the best so far. With no roads it is exactly the same.
	double at_least(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) const
	{
		return m_on_foot ? walking_pace::squares(x1, y1, x2, y2) : straight_line(x1, y1, x2, y2);
	}

	// The same as how_far to someone asked out by friends. It is worked out another way that can differ in the last digit, which is
	// enough to give another run from the same seed, so the two stay apart until something else changes the results.
	double how_far_to_meet(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) const
	{
		return m_on_foot ? squares_by_road(x1, y1, x2, y2) : std::hypot((double)x2 - x1, (double)y2 - y1);
	}

private:
	static constexpr double WALKING_SQUARES_A_MINUTE = 1.0;

	walking_pace m_pace;
	double m_car_squares_a_minute = 5;
	bool m_real_speeds = false;
	uint32_t m_metres_per_square = 80;
	std::shared_ptr<const road_ways> m_on_foot, m_by_car, m_by_bus; // null where there are no roads for them

	double squares_by_road(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) const;
	square next_square(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, heading& remembered) const;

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
