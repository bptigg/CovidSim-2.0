#include "Harm.h"

#include <algorithm>
#include <cstdlib>

namespace
{
	const uint32_t MINUTES_IN_DAY = 1440;
}

Harm::Harm(const crime_settings& crime, const population_plan&, unsigned int seed, int outdoor_squares)
	: m_settings(crime), m_seed(seed), m_outdoor_squares(outdoor_squares)
{
}

harm_day& Harm::on(uint32_t minute_count)
{
	size_t day = minute_count / MINUTES_IN_DAY;
	if (day >= m_days.size()) m_days.resize(day + 1);
	return m_days[day];
}

void Harm::end_what_is_over(uint32_t minute_count, Places&, Cars&, Behaviour&, Governance* governance,
	const std::vector<std::shared_ptr<Agent>>&)
{
	if (minute_count % MINUTES_IN_DAY == 0 && governance != nullptr)
	{
		for (uint32_t person : m_breaking) governance->stop_breaking(person);
		m_breaking.clear();
	}
}

void Harm::break_rule(Agent& agent, choice rule, uint32_t minute_count, const Places& places, Governance& governance)
{
	governance.break_rule(agent, places, rule);
	m_breaking.push_back(agent.number());
	on(minute_count).breaches++;
}

void Harm::happen(const Crime& crime, uint32_t minute_count, Places& places, Cars&, Behaviour&, Governance* governance,
	Approval*, Money*, const std::vector<std::shared_ptr<Agent>>& agents)
{
	for (const crime_news& news : crime.news())
	{
		const true_offence& offence = crime.all()[news.listed];
		if (news.committed && m_settings.breaches && offence.what == offence::RULE_BREAKING && offence.rule >= 0 && governance != nullptr)
		{
			break_rule(*agents[offence.offender], (choice)offence.rule, minute_count, places, *governance);
		}
	}
}

void Harm::note_infections(uint32_t minute_count, const std::vector<Agent*>& caught, const Governance* governance,
	const std::vector<std::shared_ptr<Agent>>& agents)
{
	harm_day& today = on(minute_count);
	for (const Agent* one : caught)
	{
		today.caught++;
		if (governance == nullptr) continue;
		bool in_breach = governance->breaking(one->number());
		for (size_t i = 0; i < m_breaking.size() && !in_breach; i++)
		{
			const Agent& other = *agents[m_breaking[i]];
			if (!governance->breaking(m_breaking[i]) || other.get_infection_state() != Agent::infection_state::INFECTED) continue;
			if (one->get_inside() != NOWHERE) in_breach = other.get_inside() == one->get_inside();
			else if (other.get_inside() == NOWHERE)
			{
				auto [x, y] = one->get_location();
				auto [their_x, their_y] = other.get_location();
				in_breach = std::abs((int)x - (int)their_x) <= m_outdoor_squares && std::abs((int)y - (int)their_y) <= m_outdoor_squares;
			}
		}
		today.caught_in_breach += in_breach ? 1 : 0;
	}
}
