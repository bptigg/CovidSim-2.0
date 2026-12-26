#pragma once

// The way from one square to another and how long it takes, for each way of getting about. This is the only place that
// measures the ground people cover. Walking, cars, buses, lifts, leaving on time and choosing where to go all ask here,
// so a town with roads has only this to change.
//
// It knows nothing of who is travelling or what they could catch: Travel puts whole journeys together out of these.
//
// There are no roads yet, so everything goes over open ground. The ways of getting about do not measure that alike.
// People walk up and across, vehicles go in a straight line, and people judge by the straight line too when they are
// only wondering whether somewhere is near. Results depend on each, so each is kept as it was.

#include <cmath>
#include <cstdint>
#include <utility>

#include "Scenario.h"
#include "Walking.h"

class Routes
{
public:
	using square = std::pair<uint32_t, uint32_t>;

	Routes() = default;
	explicit Routes(const scenario& town);

	// On foot. How long a walk really takes, on average if people wander.
	double walk_minutes(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) const { return m_pace.minutes(x1, y1, x2, y2); }

	// How long it looks, to someone deciding whether to walk or find a lift or a bus. Less than it really takes.
	double walk_at_a_glance(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) const
	{
		return straight_line(x1, y1, x2, y2) / WALKING_SQUARES_A_MINUTE;
	}

	// The square to make for next on the way there: with no roads, the end of the walk.
	square walk_towards(uint32_t /*x1*/, uint32_t /*y1*/, uint32_t x2, uint32_t y2) const { return { x2, y2 }; }

	// Whether people step straight there or wander, and when they pause.
	const walking_pace& pace() const { return m_pace; }

	// By car, without the time it takes to park or to get in and out, and where a car is when it has gone this share of
	// the way, from 0 to 1.
	uint32_t drive_minutes(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) const
	{
		return (uint32_t)std::ceil(straight_line(x1, y1, x2, y2) / m_car_squares_a_minute);
	}
	square along_the_drive(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, double share) const
	{
		return part_way(x1, y1, x2, y2, share);
	}

	// From one stop to the next, without the time spent standing at either, and where the vehicle is on the way.
	uint32_t ride_minutes(transport_type type, uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) const;
	square along_the_line(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, double share) const
	{
		return part_way(x1, y1, x2, y2, share);
	}

	// How far away somewhere is, in squares, to someone choosing where to go.
	double how_far(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) const { return straight_line(x1, y1, x2, y2); }

	// The same to someone asked out by friends. It is worked out another way that can differ in the last digit, which is
	// enough to give another run from the same seed, so the two stay apart until something else changes the results.
	double how_far_to_meet(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) const
	{
		return std::hypot((double)x2 - x1, (double)y2 - y1);
	}

private:
	static constexpr double WALKING_SQUARES_A_MINUTE = 1.0;

	walking_pace m_pace;
	double m_car_squares_a_minute = 5;
	bool m_real_speeds = false;
	uint32_t m_metres_per_square = 80;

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
