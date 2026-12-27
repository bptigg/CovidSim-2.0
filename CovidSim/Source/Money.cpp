#include "Money.h"

#include "Governance.h"

bool lost_a_days_work(const person_plan& person, const Places& places, CONSTANTS::DAY_OF_THE_WEEK day)
{
	if (!person.staff || person.daily_place == NOWHERE || person.rests_on(day)) return false;
	const Places::building& work = places.at((size_t)person.daily_place);
	if (work.station || work.vehicle || !work.ordered_shut) return false;
	measure shuts = shut_by(work.type);
	return shuts == measure::SHUT_HOSPITALITY || shuts == measure::SHUT_SHOPS;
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

void Money::end_the_day(const Places& places, CONSTANTS::DAY_OF_THE_WEEK ended, const std::vector<std::shared_ptr<Agent>>& agents)
{
	for (household& home : m_households) home.lost = home.covered = 0;
	for (size_t i = 0; i < m_people.size(); i++)
	{
		if (agents[i]->get_infection_state() == Agent::infection_state::DEAD || !lost_a_days_work(m_people[i], places, ended)) continue;
		household& home = m_households[m_lives_in[i]];
		home.covered += m_settings.furlough / home.earners;
		home.lost += (1 - m_settings.furlough) / home.earners;
	}
	for (household& home : m_households) home.hardship = home.hardship * (1 - m_settings.hardship_fades) + home.lost;
}
