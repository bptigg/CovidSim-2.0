#include "Harm.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace
{
	const uint32_t MINUTES_IN_DAY = 1440;
}

Harm::Harm(const crime_settings& crime, const population_plan& population, unsigned int seed, int outdoor_squares)
	: m_settings(crime), m_seed(seed), m_outdoor_squares(outdoor_squares), m_people(population.people), m_starting(MINUTES_IN_DAY),
	m_hurt_until(population.people.size()), m_bed_until(population.people.size()), m_kept_today(population.people.size()),
	m_kept_yesterday(population.people.size())
{
	for (size_t i = 0; i < m_people.size(); i++)
	{
		const person_plan& person = m_people[i];
		if (person.staff && person.daily_place != NOWHERE) m_starting[person.shift_starts % MINUTES_IN_DAY].push_back((uint32_t)i);
		if (person.house == NOWHERE) continue;
		size_t home = population.houses[(size_t)person.house];
		if (home >= m_living_in.size()) m_living_in.resize(home + 1);
		m_living_in[home].push_back((uint32_t)i);
	}
}

double Harm::between(uint32_t offender, uint32_t about, uint32_t day, keyed::purpose why, double from, double to) const
{
	uint32_t fewest = (uint32_t)from, most = (uint32_t)to;
	return fewest + std::floor(keyed::luck(keyed::pair(m_seed, offender), about, day, (uint32_t)why) * (most - fewest + 1));
}

void Harm::injure(Agent& agent, uint32_t minute_count, uint32_t days_off, uint32_t bed_days)
{
	size_t who = agent.number();
	if (days_off == 0 && bed_days == 0) return;
	if (!agent.hurt())
	{
		m_hurt_until[who] = m_bed_until[who] = minute_count;
		m_injured.push_back((uint32_t)who);
		agent.set_hurt(true);
		on(minute_count).newly_hurt++;
	}
	m_hurt_until[who] = std::max(m_hurt_until[who], minute_count + std::max(days_off, bed_days) * MINUTES_IN_DAY);
	if (bed_days == 0) return;
	m_bed_until[who] = std::max(m_bed_until[who], minute_count + bed_days * MINUTES_IN_DAY);
	agent.set_hurt_needs_bed(true);
}

harm_day& Harm::on(uint32_t minute_count)
{
	size_t day = minute_count / MINUTES_IN_DAY;
	if (day >= m_days.size()) m_days.resize(day + 1);
	return m_days[day];
}

void Harm::end_what_is_over(uint32_t minute_count, Places&, Cars&, Behaviour&, Governance* governance,
	const std::vector<std::shared_ptr<Agent>>& agents)
{
	std::erase_if(m_injured, [&](uint32_t who)
	{
		if (minute_count >= m_bed_until[who]) agents[who]->set_hurt_needs_bed(false);
		if (minute_count < m_hurt_until[who]) return false;
		agents[who]->set_hurt(false);
		return true;
	});
	//who is kept from the work that begins this minute
	if (minute_count % MINUTES_IN_DAY == 0)
	{
		m_kept_yesterday.swap(m_kept_today);
		m_kept_today.assign(m_people.size(), false);
	}
	for (uint32_t who : m_starting[minute_count % MINUTES_IN_DAY])
	{
		if (agents[who]->hurt()) m_kept_today[who] = true;
	}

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

void Harm::happen(const Crime& crime, uint32_t minute_count, Places& places, Cars&, Behaviour& behaviour, Governance* governance,
	Approval*, Money* money, const std::vector<std::shared_ptr<Agent>>& agents)
{
	for (const crime_news& news : crime.news())
	{
		const true_offence& offence = crime.all()[news.listed];
		if (news.committed && m_settings.breaches && offence.what == offence::RULE_BREAKING && offence.rule >= 0 && governance != nullptr)
		{
			break_rule(*agents[offence.offender], (choice)offence.rule, minute_count, places, *governance);
		}
		if (!m_settings.effects) continue;
		uint32_t day = offence.minute / MINUTES_IN_DAY;
		for (uint32_t who : news.hurt)
		{
			//a harm whose most days is 0 is turned off
			uint32_t off = (uint32_t)between(offence.offender, who, day, keyed::purpose::CRIME_HURT_DAYS, m_settings.hurt_from, m_settings.hurt_to);
			uint32_t bed = 0;
			if (keyed::luck(keyed::pair(m_seed, offence.offender), who, day, (uint32_t)keyed::purpose::CRIME_BED) < m_settings.need_bed)
			{
				bed = (uint32_t)between(offence.offender, who, day, keyed::purpose::CRIME_BED_DAYS, m_settings.bed_from, m_settings.bed_to);
			}
			injure(*agents[who], minute_count, off, bed);
		}
		if (news.discovered && money != nullptr)
		{
			//What a home or its people lose. A car that is stolen is no loss of money, only one that is damaged.
			double days = 0;
			int pays = NOWHERE;
			auto at_home = [&]() { return offence.household >= 0 && (size_t)offence.household < m_living_in.size()
				&& !m_living_in[(size_t)offence.household].empty() ? (int)m_living_in[(size_t)offence.household].front() : NOWHERE; };
			if (offence.what == offence::THEFT) { pays = offence.victim; days = m_settings.loss_theft; }
			else if (offence.what == offence::BURGLARY) { pays = at_home(); days = m_settings.loss_burglary; }
			else if (offence.what == offence::DAMAGE) { pays = at_home(); days = m_settings.loss_damage; }
			days *= m_settings.losses;
			if (pays != NOWHERE && days > 0)
			{
				money->take((size_t)pays, days);
				on(minute_count).pay_lost += days;
			}
		}
	}
	//how things stand at the end of the day
	if (minute_count % MINUTES_IN_DAY != MINUTES_IN_DAY - 1) return;
	harm_day& today = on(minute_count);
	today.hurt = today.in_a_bed = 0;
	for (uint32_t who : m_injured)
	{
		if (agents[who]->get_infection_state() == Agent::infection_state::DEAD) continue;
		today.hurt++;
		today.in_a_bed += agents[who]->in_a_bed() ? 1 : 0;
	}
	today.no_bed = (uint32_t)(behaviour.no_injury_bed().size() - m_no_bed_before);
	m_no_bed_before = behaviour.no_injury_bed().size();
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
