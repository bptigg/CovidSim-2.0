#include "CrimeSettings.h"

const char* name_of(offence what)
{
	const char* const NAMES[] = { "rule_breaking", "burglary", "shoplifting", "theft", "car_theft", "assault", "damage", "disorder" };
	return NAMES[(size_t)what];
}

std::vector<double*> each_number(crime_settings& c)
{
	return { &c.reports_arson, &c.uneven, &c.by_approval, &c.by_hardship, &c.by_friends, &c.hardship_at, &c.friends_for, &c.reach,
		&c.near, &c.someone_in, &c.about_halves, &c.staff_halve, &c.staff_notice, &c.victim_sees, &c.other_sees, &c.gathering,
		&c.arson, &c.sleeps_from, &c.sleeps_until };
}

std::vector<const double*> each_number(const crime_settings& crime)
{
	std::vector<double*> numbers = each_number(const_cast<crime_settings&>(crime)); // which changes nothing
	return { numbers.begin(), numbers.end() };
}

std::string check_crime(const crime_settings& crime)
{
	auto between = [](double value, double low, double high) { return value >= low && value <= high; }; // false for NaN
	for (size_t i = 0; i < crime_settings::DRAWN; i++)
	{
		for (double chance : { crime.rates[i], crime.reports[i], crime.writes_down[i] })
		{
			if (!between(chance, 0, 1)) return "Each rate of crime, and the chance of it being reported or written down, needs to be between 0 and 1.";
		}
	}
	for (double share : { crime.reports_arson, crime.someone_in, crime.staff_notice, crime.victim_sees, crime.other_sees, crime.arson })
	{
		if (!between(share, 0, 1)) return "Each share or chance for crime needs to be between 0 and 1.";
	}
	if (!between(crime.uneven, 0, 0.9)) return "How uneven crime is needs to be between 0 and 0.9.";
	for (double strength : { crime.by_approval, crime.by_hardship, crime.by_friends })
	{
		if (!between(strength, 0, 1000)) return "How much pushes people to crime needs to be between 0 and 1,000.";
	}
	if (!between(crime.hardship_at, 0.000001, 1e9)) return "The hardship that pushes hardest needs to be above 0.";
	if (!between(crime.friends_for, 0, 36'500)) return "The days that a friend's offence counts need to be between 0 and 36,500.";
	for (double distance : { crime.reach, crime.near })
	{
		if (!between(distance, 0, 1e9)) return "A distance for crime cannot be below 0.";
	}
	for (double halves : { crime.about_halves, crime.staff_halve })
	{
		if (!between(halves, 0, 1e9)) return "What halves a crime cannot be below 0.";
	}
	if (!between(crime.gathering, 2, 1e9)) return "A gathering needs at least 2 people.";
	for (double minute : { crime.sleeps_from, crime.sleeps_until })
	{
		if (!between(minute, 0, 1439)) return "The times of sleep need to be minutes of the day, from 0 to 1439.";
	}
	return "";
}
