#include "CrimeSettings.h"

const char* name_of(offence what)
{
	const char* const NAMES[] = { "rule_breaking", "burglary", "shoplifting", "theft", "car_theft", "assault", "damage", "disorder" };
	return NAMES[(size_t)what];
}

std::vector<double*> each_number(crime_settings& c)
{
	std::vector<double*> numbers = { &c.reports_arson, &c.uneven, &c.by_approval, &c.by_hardship, &c.by_friends, &c.hardship_at, &c.friends_for, &c.reach,
		&c.near, &c.someone_in, &c.about_halves, &c.staff_halve, &c.staff_notice, &c.victim_sees, &c.other_sees, &c.gathering,
		&c.arson, &c.sleeps_from, &c.sleeps_until, &c.losses, &c.loss_burglary, &c.loss_theft, &c.loss_damage, &c.violence, &c.injury,
		&c.hurt_from, &c.hurt_to, &c.hurt_by_fire, &c.need_bed, &c.bed_from, &c.bed_to, &c.no_car_from, &c.no_car_to, &c.shut_from,
		&c.shut_to, &c.wary_to, &c.wary_trips, &c.trust_loss, &c.again, &c.again_for, &c.friend_arson, &c.friend_assault,
		&c.friend_theft, &c.friend_damage, &c.friend_mends, &c.police_level };
	for (double& first : c.police_first) numbers.push_back(&first);
	for (double* number : { &c.screen_minutes, &c.case_minutes, &c.arrest_minutes, &c.withdraw_assault, &c.withdraw, &c.withdraw_known,
		&c.found_stranger, &c.found_unseen, &c.case_days, &c.held_from, &c.held_to, &c.punished, &c.prison, &c.fine, &c.rule_noticed,
		&c.rule_fined, &c.rule_minutes, &c.rule_fine, &c.rule_fairness, &c.reports_by_approval, &c.deterrence, &c.station_spread,
		&c.casework_time })
	{
		numbers.push_back(number);
	}
	return numbers;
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
	for (double share : { crime.violence, crime.injury, crime.hurt_by_fire, crime.need_bed, crime.wary_trips, crime.trust_loss,
		crime.friend_arson, crime.friend_assault, crime.friend_theft, crime.friend_damage, crime.friend_mends })
	{
		if (!between(share, 0, 1)) return "Each share or chance for the harm of crime needs to be between 0 and 1.";
	}
	for (double times : { crime.losses, crime.loss_burglary, crime.loss_theft, crime.loss_damage, crime.again })
	{
		if (!between(times, 0, 1000)) return "What crime costs, and how much more a burgled home draws, need to be between 0 and 1,000.";
	}
	for (double days : { crime.hurt_from, crime.hurt_to, crime.bed_from, crime.bed_to, crime.no_car_from, crime.no_car_to,
		crime.shut_from, crime.shut_to, crime.wary_to, crime.again_for })
	{
		if (!between(days, 0, 3650)) return "The days that a harm lasts need to be between 0 and 3,650.";
	}
	if (crime.hurt_from > crime.hurt_to || crime.bed_from > crime.bed_to || crime.no_car_from > crime.no_car_to
		|| crime.shut_from > crime.shut_to) return "The fewest days that a harm lasts cannot be more than the most.";
	for (double share : { crime.police_level, crime.withdraw_assault, crime.withdraw, crime.found_stranger, crime.found_unseen,
		crime.punished, crime.prison, crime.rule_noticed, crime.rule_fined, crime.rule_fairness, crime.reports_by_approval })
	{
		if (!between(share, 0, 1)) return "Each share or chance for the police needs to be between 0 and 1.";
	}
	if (!between(crime.casework_time, 0, 1)) return "The share of officers' time kept for casework needs to be between 0 and 1.";
	for (double first : crime.police_first)
	{
		if (first != 0 && first != 1) return "Whether police take an offence first needs to be 0 or 1.";
	}
	for (double minutes : { crime.screen_minutes, crime.case_minutes, crime.arrest_minutes, crime.rule_minutes })
	{
		if (!between(minutes, 0, 10'000)) return "The minutes of police work need to be between 0 and 10,000.";
	}
	if (!between(crime.withdraw_known, 0, 10)) return "How much likelier those who knew them are to drop it needs to be between 0 and 10.";
	if (!between(crime.case_days, 1, 3650) || crime.case_days != (double)(uint32_t)crime.case_days)
	{
		return "The days before an untouched case is closed need to be a whole number from 1 to 3,650.";
	}
	if (!between(crime.held_from, 0, 24) || !between(crime.held_to, 0, 24) || crime.held_from > crime.held_to)
	{
		return "The hours someone is held need to be from 0 to 24, the fewest no more than the most.";
	}
	if (crime.prison > crime.punished) return "The share sent to prison cannot be more than the share punished.";
	for (double times : { crime.fine, crime.rule_fine, crime.deterrence, crime.station_spread })
	{
		if (!between(times, 0, 1000)) return "Police fines, deterrence and infection in a police station need to be between 0 and 1,000.";
	}
	return "";
}
