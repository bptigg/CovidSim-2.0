#pragma once

// The sum that crime_rates does: see there.

#include <string>

// The base rate that would give the target, when old_rate gave got, both as recorded offences per 1,000 people a year:
// recorded crime goes up in step with the rate. An empty string and solved, or a sentence saying why it cannot be done.
inline std::string solve_rate(double old_rate, double target, double got, double& solved)
{
	if (!(target >= 0)) return "A target cannot be below 0.";
	if (!(old_rate > 0) || !(got > 0)) return "Nothing was recorded to work from: the rate, the chance of it being recorded and the number of targets all need to be above 0.";
	double rate = old_rate * target / got;
	if (!(rate <= 1)) return "That target needs each adult to intend it more than once a day, so one of the other settings is wrong.";
	solved = rate;
	return "";
}
