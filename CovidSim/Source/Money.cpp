#include "Money.h"

#include <algorithm>

#include "Governance.h"

namespace
{
	// Pubs, shops and the like do not pay for a day not worked.
	bool stops_pay(const Places::building& work)
	{
		if (work.station || work.vehicle) return false;
		measure shuts = shut_by(work.type);
		return shuts == measure::SHUT_HOSPITALITY || shuts == measure::SHUT_SHOPS;
	}
}

bool lost_a_days_work(const person_plan& person, const Places& places, CONSTANTS::DAY_OF_THE_WEEK day)
{
	if (!person.staff || person.daily_place == NOWHERE || person.rests_on(day)) return false;
	const Places::building& work = places.at((size_t)person.daily_place);
	return work.ordered_shut && stops_pay(work);
}

Money::Money(const money_settings& settings, const population_plan& population)
	: m_settings(settings), m_people(population.people), m_households(population.houses.size())
{
	for (const person_plan& person : m_people)
	{
		//person.house is a place in the list of houses here, not a place number
		m_lives_in.push_back(person.house != NOWHERE ? (size_t)person.house : m_households.size());
		if (person.house == NOWHERE) m_households.emplace_back();
		if (person.staff && person.daily_place != NOWHERE) m_households[m_lives_in.back()].earners++;
	}
}

void Money::end_the_day(const Places& places, CONSTANTS::DAY_OF_THE_WEEK ended, const std::vector<std::shared_ptr<Agent>>& agents,
	const std::vector<bool>& stayed_off, const std::vector<bool>& kept_from_work)
{
	//what crime costs adds to hardship alone, so that it does not reach approval both as money and as trust
	std::vector<double> to_crime(m_households.size());
	m_kept_pay = 0;
	for (household& home : m_households) home.lost = home.covered = 0;
	for (size_t i = 0; i < m_people.size(); i++)
	{
		const person_plan& person = m_people[i];
		if (agents[i]->get_infection_state() == Agent::infection_state::DEAD) continue;
		bool shut = lost_a_days_work(person, places, ended);
		bool kept_off = !shut && i < stayed_off.size() && stayed_off[i] && person.staff && person.daily_place != NOWHERE
			&& stops_pay(places.at((size_t)person.daily_place));
		if (!shut && !kept_off)
		{
			if (i < kept_from_work.size() && kept_from_work[i] && person.staff && person.daily_place != NOWHERE && !person.rests_on(ended)
				&& stops_pay(places.at((size_t)person.daily_place)))
			{
				to_crime[m_lives_in[i]] += 1.0 / m_households[m_lives_in[i]].earners;
				m_kept_pay++;
			}
			continue;
		}
		household& home = m_households[m_lives_in[i]];
		double furlough = shut ? m_settings.furlough : 0; //which is for work shut by order, and nothing else
		home.covered += furlough / home.earners;
		home.lost += (1 - furlough) / home.earners;
	}
	for (size_t i = 0; i < m_households.size(); i++)
	{
		household& home = m_households[i];
		home.hardship = home.hardship * (1 - m_settings.hardship_fades) + home.lost + to_crime[i];
	}
}

void Money::take(size_t person, double days)
{
	household& home = m_households[m_lives_in[person]];
	home.hardship += days / std::max(1u, home.earners);
}
