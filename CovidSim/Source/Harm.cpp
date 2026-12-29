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
	m_kept_yesterday(population.people.size()), m_houses(population.houses)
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

void Harm::give_job(size_t person, const job& one)
{
	for (auto& starting : m_starting) std::erase(starting, (uint32_t)person);
	person_plan& plan = m_people[person];
	plan.staff = true;
	plan.daily_place = one.place;
	plan.shift_starts = one.shift_starts;
	plan.shift_ends = one.shift_ends;
	plan.rest_days = one.rest_days;
	m_starting[one.shift_starts % MINUTES_IN_DAY].push_back((uint32_t)person);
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

void Harm::burn(size_t place, uint32_t minute_count, uint32_t days, Places& places, Cars& cars)
{
	const Places::building& building = places.at(place);
	if (building.car)
	{
		cars.take_away(place, UINT32_MAX, places);
		return;
	}
	if (days == 0 || building.station || building.vehicle || building.type == building_type::HOUSE
		|| building.type == building_type::HOSPITAL || building.type == building_type::POLICE || building.type == building_type::PRISON
		|| open_to_the_sky(building.type)) return;
	uint32_t until = minute_count + days * MINUTES_IN_DAY;
	auto burnt = std::find_if(m_burnt.begin(), m_burnt.end(), [&](const auto& one) { return one.first == place; });
	if (burnt == m_burnt.end()) m_burnt.push_back({ place, until });
	else burnt->second = std::max(burnt->second, until);
	places.damage(place, true);
	std::vector<Agent*> inside = building.inside; //as leaving changes the list
	for (Agent* agent : inside) places.leave(*agent);
}

void Harm::end_what_is_over(uint32_t minute_count, Places& places, Cars&, Behaviour& behaviour, Governance* governance,
	const std::vector<std::shared_ptr<Agent>>& agents)
{
	std::erase_if(m_injured, [&](uint32_t who)
	{
		if (minute_count >= m_bed_until[who]) agents[who]->set_hurt_needs_bed(false);
		if (minute_count < m_hurt_until[who]) return false;
		agents[who]->set_hurt(false);
		return true;
	});
	std::erase_if(m_burnt, [&](const std::pair<size_t, uint32_t>& one)
	{
		if (minute_count < one.second) return false;
		places.damage(one.first, false);
		return true;
	});
	//who is kept from the work that begins this minute
	if (minute_count % MINUTES_IN_DAY == 0)
	{
		if (minute_count > 0) behaviour.mend_friendships(m_settings.friend_mends);
		m_kept_yesterday.swap(m_kept_today);
		m_kept_today.assign(m_people.size(), false);
	}
	for (uint32_t who : m_starting[minute_count % MINUTES_IN_DAY])
	{
		if (agents[who]->hurt() || places.at((size_t)m_people[who].daily_place).damaged) m_kept_today[who] = true;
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

void Harm::happen(const Crime& crime, uint32_t minute_count, Places& places, Cars& cars, Behaviour& behaviour, Governance* governance,
	Approval* approval, Money* money, const std::vector<std::shared_ptr<Agent>>& agents)
{
	for (const crime_news& news : crime.news())
	{
		const true_offence& offence = crime.all()[news.listed];
		if (news.committed && m_settings.breaches && offence.what == offence::RULE_BREAKING && offence.rule >= 0 && governance != nullptr)
		{
			break_rule(*agents[offence.offender], (choice)offence.rule, minute_count, places, *governance);
		}
		uint32_t day = offence.minute / MINUTES_IN_DAY;
		if (m_settings.wariness && news.discovered && (offence.what == offence::THEFT || offence.what == offence::ASSAULT))
		{
			uint32_t days = (uint32_t)between(offence.offender, (uint32_t)offence.victim, day, keyed::purpose::CRIME_WARY, 0, m_settings.wary_to);
			if (days > 0) behaviour.make_wary((size_t)offence.victim, minute_count + days * MINUTES_IN_DAY);
		}
		if (!m_settings.effects) continue;
		if (!news.hurt.empty()) m_unfound_hurt.push_back({ news.listed, news.hurt });
		if (news.discovered)
		{
			//the victim, whoever was hurt, and everyone they live with, each once
			std::vector<uint32_t> theirs;
			auto of = [&](size_t who)
			{
				theirs.push_back((uint32_t)who);
				int house = m_people[who].house;
				if (house == NOWHERE) return;
				for (uint32_t other : m_living_in[m_houses[(size_t)house]]) theirs.push_back(other);
			};
			if (offence.victim != NOWHERE) of((size_t)offence.victim);
			if (offence.household >= 0 && (size_t)offence.household < m_living_in.size())
			{
				for (uint32_t other : m_living_in[(size_t)offence.household]) theirs.push_back(other);
			}
			std::erase_if(m_unfound_hurt, [&](const auto& one)
			{
				if (one.first != news.listed) return false;
				for (uint32_t who : one.second) of(who);
				return true;
			});
			std::sort(theirs.begin(), theirs.end());
			theirs.erase(std::unique(theirs.begin(), theirs.end()), theirs.end());
			if (governance != nullptr && approval != nullptr)
			{
				for (uint32_t who : theirs) approval->nudge(who, approval_part::TRUST, -m_settings.trust_loss);
			}
		}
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
		if (news.committed && offence.what == offence::CAR_THEFT)
		{
			uint32_t days = (uint32_t)between(offence.offender, (uint32_t)offence.place, day, keyed::purpose::CRIME_CAR_DAYS,
				m_settings.no_car_from, m_settings.no_car_to);
			if (days > 0) cars.take_away((size_t)offence.place, minute_count + days * MINUTES_IN_DAY, places);
		}
		if (news.committed && offence.what == offence::DAMAGE && offence.arson)
		{
			uint32_t days = (uint32_t)between(offence.offender, (uint32_t)offence.place, day, keyed::purpose::CRIME_SHUT_DAYS,
				m_settings.shut_from, m_settings.shut_to);
			burn((size_t)offence.place, minute_count, days, places, cars);
		}
		//A friend who is known to have done it, to them or their home or car, is less of a friend
		if (news.discovered && offence.known)
		{
			double lost = 0;
			switch (offence.what)
			{
			case offence::DAMAGE: lost = offence.arson ? m_settings.friend_arson : m_settings.friend_damage; break;
			case offence::ASSAULT: lost = m_settings.friend_assault; break;
			case offence::THEFT: case offence::BURGLARY: case offence::CAR_THEFT: lost = m_settings.friend_theft; break;
			default: break;
			}
			if (offence.victim != NOWHERE) behaviour.strain((size_t)offence.victim, offence.offender, lost);
			else if (offence.household >= 0 && (size_t)offence.household < m_living_in.size())
			{
				for (uint32_t who : m_living_in[(size_t)offence.household])
				{
					if (m_people[who].age >= 18) behaviour.strain(who, offence.offender, lost);
				}
			}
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
	today.wary = 0;
	for (size_t i = 0; i < agents.size() && i < m_people.size(); i++)
	{
		today.wary += behaviour.wary(i, minute_count) && agents[i]->get_infection_state() != Agent::infection_state::DEAD ? 1 : 0;
	}
	today.strained = (uint32_t)behaviour.strained_friendships();
	today.fallen_out = (uint32_t)behaviour.fallen_friendships();
	today.places_shut = (uint32_t)m_burnt.size();
	today.cars_gone = 0;
	for (const Cars::car& car : cars.all()) today.cars_gone += car.gone ? 1 : 0;
	today.no_bed = (uint32_t)(behaviour.no_injury_bed().size() - m_no_bed_before);
	m_no_bed_before = behaviour.no_injury_bed().size();
}

void Harm::note_infections(uint32_t minute_count, const std::vector<Agent*>& caught, const Governance* governance,
	const std::vector<std::shared_ptr<Agent>>& agents)
{
	harm_day& today = on(minute_count);
	for (const Agent* one : caught)
	{
		if (one->outsider()) continue; //the town's figures leave them out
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
