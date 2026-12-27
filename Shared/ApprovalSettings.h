#pragma once

// What a scenario says about what people think of their government, and about the pay they lose to what it orders.
//
// Not one figure here comes from data. They are guesses, to be varied: see "Approval" in CovidSim/MODEL.md.

#include <cstddef>
#include <cstdint>
#include <string>

struct money_settings
{
	double furlough = 0;         // the share of a day's pay that is still paid to somebody whose work is shut by order
	double hardship_fades = 0.02; // how much of the hardship that is left goes each day

	bool operator==(const money_settings&) const = default;
};
