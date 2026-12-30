#include "Government.h"

uint32_t RuleGovernment::level_called_for(const situation& today) const
{
	double cases = today.people == 0 ? 0 : (double)today.cases_this_week / today.people;
	double beds = today.hospital_beds == 0 ? 0 : (double)today.in_hospital / today.hospital_beds;
	uint32_t level = 0;
	for (uint32_t i = 0; i < government_settings::LEVELS; i++)
	{
		double needed = m_settings.cases_for_level[i];
		bool enough_to_matter = needed == 0 || today.cases_this_week >= (double)m_settings.fewest_cases * (i + 1);
		if ((cases >= needed && enough_to_matter) || beds >= m_settings.beds_for_level[i]) level = i + 1;
	}
	return level;
}

orders RuleGovernment::decide(const situation& today)
{
	uint32_t called_for = level_called_for(today);
	m_quiet_days = called_for < m_level ? m_quiet_days + 1 : 0;
	if (called_for > m_level) m_level = called_for;
	else if (m_quiet_days > 0 && m_quiet_days >= m_settings.eases_after)
	{
		m_level--;
		m_quiet_days = 0;
	}

	orders now;
	now.level = m_level;
	for (size_t i = 0; i < government_settings::MEASURES; i++)
	{
		now.in_force[i] = m_settings.measure_at[i] > 0 && m_level >= m_settings.measure_at[i];
	}
	for (size_t i = 0; i < benefit_settings::COUNT; i++)
	{
		uint32_t at = m_settings.benefit_at[i];
		if (at > 0 && m_level >= at) now.benefits[i].extra = m_settings.benefit_extra[i];
	}
	now.vaccinate = today.vaccine_ready;
	return now;
}

std::unique_ptr<Government> make_government(const government_settings& settings)
{
	if (settings.model == government_model::RULES) return std::make_unique<RuleGovernment>(settings);
	return nullptr;
}
