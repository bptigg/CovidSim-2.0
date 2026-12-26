#pragma once

// How fast people get about on foot, kept in one place so that whoever works out when to set off reckons on the same
// pace as people really walk at. A step is one square, across or up, and takes a minute.

#include <cmath>
#include <cstdint>
#include <cstdlib>

struct walking_pace
{
	bool with_purpose = false; // every step in the right direction, or one in ten or so astray
	uint32_t pause_every = 10; // with purpose, one minute in this many goes on standing still; 0 for none

	// How long it takes to walk between two squares. With purpose this is certain to within a pause or so, and is the
	// longest it can be. Without, it is only the average.
	double minutes(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) const
	{
		return minutes(squares(x1, y1, x2, y2));
	}

	// The same for a walk of so many squares, whichever way it goes.
	double minutes(double steps) const
	{
		if (!with_purpose) return steps * 1.2; // each step astray has to be made up
		return pause_every < 2 ? steps : steps + std::ceil(steps / (pause_every - 1));
	}

	// Whether someone on foot stands still this minute. The number is their own, so that a crowd does not stop as one.
	bool pausing(uint32_t minute, uint32_t number) const
	{
		return with_purpose && pause_every >= 2 && (minute + number) % pause_every == 0;
	}

	static double squares(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2)
	{
		return std::abs((double)x1 - x2) + std::abs((double)y1 - y2);
	}
};
