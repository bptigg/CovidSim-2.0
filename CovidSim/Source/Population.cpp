#include "Population.h"

#include <algorithm>
#include <numeric>

#include "Random.h"

namespace
{
	const uint32_t ADULT_AGE = 18;
	const uint32_t OLDEST_STUDENT_AGE = 21;
	const double GOES_TO_UNIVERSITY = 0.4; //of those old enough, where there is room

	//Draws an age for everyone, following the bands in the scenario.
	void give_ages(const scenario& town, std::vector<person_plan>& people)
	{
		std::vector<double> weights(std::begin(town.ages.percentage), std::end(town.ages.percentage));
		for (auto& person : people)
		{
			size_t band = (size_t)rng::Discrete_distribution(weights);
			person.age = rng::Random_number(age_bands::LOWEST_AGE[band], age_bands::HIGHEST_AGE[band] + 1);
		}
	}

	//Hands out places one at a time, going round the buildings in turn, so that nowhere fills up while others stand empty.
	class places
	{
		struct place { size_t building; uint32_t space; };
		std::vector<place> m_places;
		size_t m_next = 0;
	public:
		void add(size_t building, uint32_t space)
		{
			if (space > 0) m_places.push_back({ building, space });
		}
		bool any() const { return !m_places.empty(); }

		//The next building with room, or NOWHERE when they are all full.
		int take()
		{
			if (m_places.empty()) return NOWHERE;
			if (m_next >= m_places.size()) m_next = 0;
			place& chosen = m_places[m_next];
			int building = (int)chosen.building;
			if (--chosen.space == 0) m_places.erase(m_places.begin() + m_next);
			else m_next++;
			return building;
		}
	};

	//Everyone lives with an adult: each house gets one first, then the children, then whoever is left.
	void give_homes(const scenario& town, population_plan& plan, std::vector<uint32_t>& adults, std::vector<uint32_t>& children)
	{
		places homes;
		for (size_t i = 0; i < plan.houses.size(); i++) homes.add(i, town.buildings[plan.houses[i]].capacity);

		size_t next_adult = 0;
		for (size_t i = 0; i < plan.houses.size() && next_adult < adults.size(); i++)
		{
			int home = homes.take();
			if (home == NOWHERE) break;
			plan.people[adults[next_adult++]].house = home;
		}
		for (uint32_t child : children)
		{
			int home = homes.take();
			if (home == NOWHERE) break;
			plan.people[child].house = home;
		}
		for (; next_adult < adults.size(); next_adult++)
		{
			int home = homes.take();
			if (home == NOWHERE) break;
			plan.people[adults[next_adult]].house = home;
		}
	}

	//Staff come before students and other workers, so that no school opens without teachers.
	size_t give_jobs(const scenario& town, population_plan& plan, std::vector<uint32_t>& adults)
	{
		places jobs;
		//schools, hospitals and the rest first; ordinary workplaces take whoever is left over
		for (size_t place : plan.workplaces)
		{
			if (town.buildings[place].type != building_type::GENERIC_WORK) jobs.add(place, town.buildings[place].staff);
		}
		size_t next_adult = 0;
		while (jobs.any() && next_adult < adults.size())
		{
			person_plan& person = plan.people[adults[next_adult++]];
			person.daily_place = jobs.take();
			person.staff = true;
		}
		return next_adult;
	}

	void give_other_jobs(const scenario& town, population_plan& plan, std::vector<uint32_t>& adults, size_t from)
	{
		places jobs;
		for (size_t place : plan.workplaces)
		{
			if (town.buildings[place].type == building_type::GENERIC_WORK) jobs.add(place, town.buildings[place].staff);
		}
		for (size_t i = from; i < adults.size() && jobs.any(); i++)
		{
			person_plan& person = plan.people[adults[i]];
			if (person.daily_place != NOWHERE) continue;
			person.daily_place = jobs.take();
			person.staff = true;
		}
	}

	//Children go to the school for their age; those old enough may go to university instead of working.
	void give_school_places(const scenario& town, population_plan& plan, std::vector<uint32_t>& children, std::vector<uint32_t>& adults)
	{
		places schools[(size_t)building_type::COUNT];
		for (size_t i = 0; i < town.buildings.size(); i++)
		{
			const scenario_building& building = town.buildings[i];
			size_t type = (size_t)building.type;
			bool teaches = building.type == building_type::NURSERY || building.type == building_type::PRIMARY_SCHOOL
				|| building.type == building_type::SECONDARY_SCHOOL || building.type == building_type::COLLEGE
				|| building.type == building_type::UNIVERSITY;
			if (teaches && building.capacity > building.staff) schools[type].add(i, building.capacity - building.staff);
		}

		for (uint32_t child : children)
		{
			person_plan& person = plan.people[child];
			building_type school = school_for_age(person.age);
			if (school != building_type::COUNT) person.daily_place = schools[(size_t)school].take();
		}
		for (uint32_t grown : adults)
		{
			person_plan& person = plan.people[grown];
			if (person.age > OLDEST_STUDENT_AGE || person.staff) continue;
			if (rng::Chance(GOES_TO_UNIVERSITY)) person.daily_place = schools[(size_t)building_type::UNIVERSITY].take();
		}
	}
}

building_type school_for_age(uint32_t age)
{
	if (age <= 4) return building_type::NURSERY;
	if (age <= 10) return building_type::PRIMARY_SCHOOL;
	if (age <= 15) return building_type::SECONDARY_SCHOOL;
	if (age <= 17) return building_type::COLLEGE;
	return building_type::COUNT;
}

population_plan plan_population(const scenario& town)
{
	population_plan plan;
	plan.people.resize(town.people);
	give_ages(town, plan.people);

	for (size_t i = 0; i < town.buildings.size(); i++)
	{
		if (town.buildings[i].type == building_type::HOUSE) plan.houses.push_back(i);
		if (town.buildings[i].staff > 0) plan.workplaces.push_back(i);
	}

	std::vector<uint32_t> adults, children;
	for (uint32_t i = 0; i < plan.people.size(); i++)
	{
		(plan.people[i].age >= ADULT_AGE ? adults : children).push_back(i);
	}
	rng::shuffle(adults);
	rng::shuffle(children);

	give_homes(town, plan, adults, children);
	size_t next_adult = give_jobs(town, plan, adults);
	give_school_places(town, plan, children, adults);
	give_other_jobs(town, plan, adults, next_adult);
	return plan;
}
