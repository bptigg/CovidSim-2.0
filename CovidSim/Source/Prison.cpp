#include "Prison.h"

#include <algorithm>
#include <cmath>

#include "Infection.h"
#include "Keyed.h"

namespace
{
	const uint32_t PEOPLE_TO_A_LOT = 600;
	const uint32_t PLACES_IN_A_LOT = 20, OUTSIDERS_IN_A_LOT = 16, STAFF_IN_A_LOT = 5;

	const uint32_t MINUTES_IN_DAY = 1440, SLOT = 8 * 60;
	const uint32_t SEATS = 5; // the fewest there are turns for, so that nobody works two running
	const uint32_t YOUNGEST_GUARD = 18, OLDEST_GUARD = 64;

	bool dead(const Agent& agent) { return agent.get_infection_state() == Agent::infection_state::DEAD; }
}

prison_size size_of_prison(const crime_settings& settings, uint32_t people, std::vector<std::string>* warnings)
{
	uint32_t lots = std::max(1u, people / PEOPLE_TO_A_LOT);
	auto said = [lots](double asked, uint32_t usual) { return asked < 0 ? usual * lots : (uint32_t)asked; };
	prison_size size{ said(settings.prison_places, PLACES_IN_A_LOT), said(settings.prison_outsiders, OUTSIDERS_IN_A_LOT),
		said(settings.prison_staff, STAFF_IN_A_LOT), (uint32_t)settings.prison_start_infected };
	if (size.outsiders > size.places)
	{
		if (warnings) warnings->push_back("The prison has " + std::to_string(size.places) + " places, so it holds that many outsiders, not "
			+ std::to_string(size.outsiders) + ".");
		size.outsiders = size.places;
	}
	size.start_infected = std::min(size.start_infected, size.outsiders);
	return size;
}

void hire_guards(population_plan& population, const Places& places, uint32_t many, uint32_t seed)
{
	std::vector<size_t> stations;
	for (size_t i = 0; i < places.count(); i++) if (places.at(i).is_a_police_station()) stations.push_back(i);
	if (stations.empty() || many == 0) return;

	std::vector<std::pair<double, uint32_t>> could;
	for (size_t i = 0; i < population.people.size(); i++)
	{
		const person_plan& person = population.people[i];
		if (!person.staff || person.daily_place == NOWHERE || person.age < YOUNGEST_GUARD || person.age > OLDEST_GUARD) continue;
		const Places::building& work = places.at((size_t)person.daily_place);
		if (work.station || work.type != building_type::GENERIC_WORK) continue;
		could.push_back({ keyed::luck(seed, (uint32_t)i, 0, (uint32_t)keyed::purpose::GUARD_CHOSEN), (uint32_t)i });
	}
	std::sort(could.begin(), could.end());
	could.resize(std::min(could.size(), (size_t)many));
	for (const auto& [luck, who] : could)
	{
		person_plan& person = population.people[who];
		size_t nearest = stations.front();
		if (person.house != NOWHERE)
		{
			const Places::building& home = places.at(population.houses[(size_t)person.house]);
			auto away = [&](size_t station) { return std::hypot((double)places.at(station).x - home.x, (double)places.at(station).y - home.y); };
			nearest = *std::min_element(stations.begin(), stations.end(), [&](size_t one, size_t other) { return away(one) < away(other); });
		}
		person.daily_place = (int)nearest;
		population.guards.push_back(who);
	}
	std::sort(population.guards.begin(), population.guards.end());
}

bool guard_on_duty(uint32_t which, uint32_t guards, uint64_t slot)
{
	if (which >= guards) return false;
	uint64_t seats = std::max(guards, SEATS);
	uint64_t at_once = std::max<uint64_t>(1, seats / SEATS);
	return (which + seats - (slot * at_once) % seats) % seats < at_once;
}

void Prison::give_shift(uint32_t which, uint64_t after, Behaviour& behaviour, Police& police)
{
	officer_inside& one = m_guards[which];
	for (one.slot = after; !guard_on_duty(which, (uint32_t)m_guards.size(), one.slot); one.slot++) {}
	uint32_t starts = (uint32_t)(one.slot * SLOT % MINUTES_IN_DAY), ends = (starts + SLOT) % MINUTES_IN_DAY;
	//a run begins on a Monday, and the shift's day is the only one they do not rest on
	uint8_t rests = (uint8_t)(0x7F & ~(1u << (one.slot * SLOT / MINUTES_IN_DAY % 7)));
	behaviour.set_shift(one.person, starts, ends, rests);
	police.set_shift(one.person, starts, ends, rests);
}

Prison::Prison(const scenario& town, size_t place, Places& places, const population_plan& population, Behaviour& behaviour,
	Police& police, uint32_t seed) : m_guard_of(population.people.size(), NOWHERE), m_place(place)
{
	uint32_t people = town.people;
	m_size = size_of_prison(town.crime, people, &m_warnings);
	uint32_t youngest = (uint32_t)town.crime.prison_age_from, oldest = (uint32_t)town.crime.prison_age_to;
	//Outsider k has bunk k, and the bunks are dealt round the cells, so the spare ones are beside outsiders too.
	uint32_t cell = (uint32_t)town.crime.prison_cell, cells = (m_size.places + cell - 1) / cell;
	for (uint32_t k = 0; k < m_size.outsiders; k++)
	{
		double luck = keyed::luck(seed, k, 0, (uint32_t)keyed::purpose::OUTSIDER_AGE);
		int age = (int)(youngest + (uint32_t)(luck * (oldest - youngest + 1)));
		auto outsider = std::make_shared<Agent>(Agent::outsider_tag(), people + k, age);
		set_by_age(*outsider, (uint32_t)age);
		outsider->set_cell((int)(k % cells));
		places.enter(m_place, *outsider, false);
		m_outsiders.push_back(std::move(outsider));
	}
	m_refused.resize(m_outsiders.size());
	for (uint32_t person : population.guards)
	{
		m_guard_of[person] = (int)m_guards.size();
		m_guards.push_back({ person, (size_t)population.people[person].daily_place, 0 });
	}
	for (uint32_t which = 0; which < m_guards.size(); which++) give_shift(which, 0, behaviour, police);
	if (std::none_of(places.all().begin(), places.all().end(), [](const Places::building& one) { return one.is_a_police_station(); }))
	{
		m_warnings.push_back("There is no police station, so nobody can be sent to the prison, and nobody guards it.");
	}
	else if (m_guards.size() < m_size.staff)
	{
		m_warnings.push_back("Only " + std::to_string(m_guards.size()) + " of the " + std::to_string(m_size.staff)
			+ " guards for the prison could be taken from the town's offices.");
	}
}

void Prison::count_the_minute(const std::vector<std::shared_ptr<Agent>>& agents)
{
	uint32_t on = 0;
	for (const officer_inside& one : m_guards)
	{
		const Agent& agent = *agents[one.person];
		on += agent.get_inside() == (int)m_place && agent.working_here();
	}
	m_guard_minutes += on;
	m_minutes_unguarded += on == 0;
}

void Prison::start_the_minute(uint32_t minute_count, Places& places, Behaviour& behaviour, Police& police)
{
	for (uint32_t which = 0; which < m_guards.size(); which++)
	{
		if (minute_count >= (m_guards[which].slot + 1) * SLOT) give_shift(which, m_guards[which].slot + 1, behaviour, police);
	}
	for (auto& outsider : m_outsiders)
	{
		if (dead(*outsider)) places.leave(*outsider); //from a hospital bed too, which nothing else would see to
	}
}

void Prison::note_infections(const std::vector<Agent*>& caught)
{
	for (const Agent* agent : caught)
	{
		if (agent->get_inside() != (int)m_place) continue;
		if (agent->outsider()) m_caught_outsiders++;
		else if (guard(agent->number())) m_caught_guards++;
		else m_caught_prisoners++;
	}
}

void Prison::see_to_beds(Places& places, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day)
{
	for (size_t k = 0; k < m_outsiders.size(); k++)
	{
		Agent& outsider = *m_outsiders[k];
		if (dead(outsider)) continue;
		if (!(outsider.needs_care() && outsider.ready_for_care()))
		{
			m_refused[k] = false;
			if (outsider.in_a_bed()) places.enter(m_place, outsider, false);
			continue;
		}
		if (outsider.in_a_bed()) continue;
		//the nearest one, rather than looking about as townspeople do, which would draw from their dice
		const Places::building& here = places.at(m_place);
		int nearest = NOWHERE;
		double best = 0;
		for (size_t i = 0; i < places.count(); i++)
		{
			const Places::building& there = places.at(i);
			if (there.type != building_type::HOSPITAL || there.station || there.vehicle || !there.has_room(false)
				|| !places.serving(i, minute_of_day, day)) continue;
			double away = std::hypot((double)there.x - here.x, (double)there.y - here.y);
			if (nearest == NOWHERE || away < best)
			{
				nearest = (int)i;
				best = away;
			}
		}
		if (nearest != NOWHERE) places.enter((size_t)nearest, outsider, false);
		else if (!m_refused[k])
		{
			m_refused[k] = true;
			m_turned_away++;
		}
	}
}
