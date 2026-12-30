#include "GovernmentSettings.h"

std::string check_government(const government_settings& settings)
{
	auto between = [](double value, double low, double high) { return value >= low && value <= high; }; // false for NaN
	const uint32_t A_CENTURY = 36'500; // days

	for (const double* trigger : { settings.cases_for_level, settings.beds_for_level })
	{
		for (size_t level = 0; level < government_settings::LEVELS; level++)
		{
			if (!between(trigger[level], 0, 1000)) return "What brings in each level needs to be between 0 and 1,000.";
			if (level > 0 && trigger[level] < trigger[level - 1]) return "A stricter level cannot come in sooner than a milder one.";
		}
	}
	for (uint32_t level : settings.measure_at)
	{
		if (level > government_settings::LEVELS) return "Each measure comes in at level 1, 2 or 3, or 0 for never.";
	}
	for (size_t which = 0; which < benefit_settings::COUNT; which++)
	{
		if (settings.benefit_at[which] > government_settings::LEVELS) return "Each benefit is raised at level 1, 2 or 3, or 0 for never.";
		if (!between(settings.benefit_extra[which], -100, 100)) return "What is added to a benefit needs to be between -100 and 100 days' pay.";
	}
	for (double share : { settings.compliance, settings.testing_finds, settings.key_workers, settings.mask_protects_others,
		settings.mask_protects_wearer, settings.ppe_protects, settings.vaccine_a_day, settings.vaccine_uptake,
		settings.vaccine_against_catching, settings.vaccine_against_illness })
	{
		if (!between(share, 0, 1)) return "The government's shares and protections each need to be between 0 and 1.";
	}
	if (!between(settings.ppe_stock, 0, 100'000) || !between(settings.ppe_a_day, 0, 100'000))
	{
		return "The protective equipment for each member of staff needs to be between 0 and 100,000 sets.";
	}
	for (uint32_t days : { settings.eases_after, settings.reports_take, settings.ppe_arrives_after, settings.vaccine_ready, settings.vaccine_takes })
	{
		if (days > A_CENTURY) return "One of the government's times is longer than 100 years.";
	}
	return "";
}
