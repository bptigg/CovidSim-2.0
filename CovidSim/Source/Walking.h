#pragma once

// How fast people get about on foot, kept in one place so that whoever works out when to set off reckons on the same
// pace as people really walk at. A step is one square, across or up, and takes a minute.

#include <cstdint>
#include <cstdlib>

struct walking_pace
{
	// How long it takes to walk between two squares. One step in ten or so goes astray and has to be made up.
	double minutes(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) const
	{
		return squares(x1, y1, x2, y2) * 1.2;
	}

	static double squares(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2)
	{
		return std::abs((double)x1 - x2) + std::abs((double)y1 - y2);
	}
};
