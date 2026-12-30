#include "Population.h"

#include <algorithm>
#include <numeric>

#include "Random.h"

namespace
{
	const uint32_t ADULT_AGE = 18;
	const uint32_t OLDEST_STUDENT_AGE = 21;
	const uint32_t RETIRING_AGE = 65;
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
	class places_to_fill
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
	void give_homes(const Places& places, population_plan& plan, std::vector<uint32_t>& adults, std::vector<uint32_t>& children)
	{
		places_to_fill homes;
		for (size_t i = 0; i < plan.houses.size(); i++) homes.add(i, places.at(plan.houses[i]).capacity);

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

	//The chance that a home of so many people has one child, two, or three, worked out to give the shares of real families
	//and about the right number of children. Bigger homes go by the last row.
	const int LARGEST_ROW = 6;
	const double CHILDREN_IN[LARGEST_ROW + 1][3] = { {}, {}, { 0.09, 0, 0 }, { 0.53, 0.22, 0 }, { 0.11, 0.60, 0 }, { 0, 0.15, 0.59 }, { 0, 0, 0.57 } };
	const uint32_t OLDEST_PARENT = 54, YOUNGEST_PARENT = 20;

	//The same, but children are put together as brothers and sisters. How many are to live in each home is settled first,
	//then how many of them are children, and then who.
	void give_families(const Places& places, population_plan& plan, std::vector<uint32_t>& adults, std::vector<uint32_t>& children)
	{
		std::vector<uint32_t> room(plan.houses.size());
		for (size_t i = 0; i < room.size(); i++) room[i] = places.at(plan.houses[i]).capacity;
		std::vector<size_t> order;
		for (size_t i = 0; i < room.size(); i++) if (room[i] > 0) order.push_back(i);
		rng::shuffle(order);
		//there are no more households than there are grown-ups to head them: the roomiest homes are taken first
		if (order.size() > adults.size())
		{
			std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return room[a] > room[b]; });
			order.resize(adults.size());
			rng::shuffle(order);
		}

		std::vector<uint32_t> living(room.size()), young(room.size()), grown(room.size());
		places_to_fill spaces;
		for (size_t home : order) spaces.add(home, room[home]);
		for (size_t i = 0; i < plan.people.size() && spaces.any(); i++) living[(size_t)spaces.take()]++;

		uint32_t left = (uint32_t)children.size();
		for (size_t home : order)
		{
			if (living[home] < 2) continue;
			const double* chance = CHILDREN_IN[std::min<uint32_t>(living[home], LARGEST_ROW)];
			double drawn = rng::Luck(), so_far = 0;
			for (uint32_t many = 1; many <= 3; many++)
			{
				so_far += chance[many - 1];
				if (drawn >= so_far) continue;
				young[home] = std::min({ many, living[home] - 1, left });
				break;
			}
			left -= young[home];
		}
		//children left over go where there are most grown-ups, and any places for children not taken go to grown-ups
		while (left > 0)
		{
			uint32_t most = 0;
			for (size_t home : order) most = std::max(most, living[home] - young[home]);
			if (most < 2) break;
			for (size_t home : order)
			{
				if (left == 0 || living[home] - young[home] != most) continue;
				young[home]++;
				left--;
			}
		}

		//those of an age to be parents, and the others, each in the order they were shuffled into
		struct queue { std::vector<uint32_t> waiting; size_t next = 0; };
		queue parents, others;
		for (uint32_t who : adults)
		{
			uint32_t age = plan.people[who].age;
			(age >= YOUNGEST_PARENT && age <= OLDEST_PARENT ? parents : others).waiting.push_back(who);
		}
		auto move_in = [&](size_t home, queue& first, queue& then)
		{
			queue& from = first.next < first.waiting.size() ? first : then;
			if (from.next == from.waiting.size()) return false;
			plan.people[from.waiting[from.next++]].house = (int)home;
			grown[home]++;
			return true;
		};
		//every home has one grown-up before any has a second
		for (size_t home : order) if (young[home] > 0) move_in(home, parents, others);
		for (size_t home : order) if (young[home] == 0 && living[home] > 0) move_in(home, others, parents);
		for (bool with_children : { true, false })
		{
			for (bool moved = true; moved;)
			{
				moved = false;
				for (size_t home : order)
				{
					if ((young[home] > 0) != with_children || grown[home] + young[home] >= living[home]) continue;
					moved = (with_children ? move_in(home, parents, others) : move_in(home, others, parents)) || moved;
				}
			}
		}

		size_t next_child = 0;
		for (size_t home : order)
		{
			for (uint32_t i = 0; i < young[home] && grown[home] > 0; i++) plan.people[children[next_child++]].house = (int)home;
		}
	}

	const uint8_t WEEKEND = (1 << (int)CONSTANTS::DAY_OF_THE_WEEK::SATURDAY) | (1 << (int)CONSTANTS::DAY_OF_THE_WEEK::SUNDAY);
	const int DAYS_IN_WEEK = 7;

	//Gives a worker a shift and two days off. Offices and schools all work the same hours and take the weekend off.
	//Shift workers are spread across the shifts and across the week, so that somewhere open all week is staffed every day
	//if it has two or more of them. That takes knowing how many workers the place has in all.
	void give_shift(const Places& places, person_plan& person, size_t place, size_t which_worker, size_t workers)
	{
		const Places::building& work = places.at(place);
		//Police have a rota of their own: day, evening and then night, and no two days off in common, so that two officers
		//cover some of every day of the week
		bool police = work.is_a_police_station();
		uint32_t shift = work.pattern() == work_pattern::OFFICE_HOURS ? 0 : (uint32_t)((which_worker + (police ? 1 : 0)) % work.shifts);
		places.shift_times(place, shift, person.shift_starts, person.shift_ends);

		if (work.pattern() == work_pattern::OFFICE_HOURS)
		{
			person.rest_days = WEEKEND;
			return;
		}
		size_t turn = which_worker / work.shifts; //how many before them work the same shift
		size_t first_day_off = police ? which_worker * DAYS_OFF : turn;
		//With no more than two to a shift, going by turn alone would rest every one of them on the same day. Instead the
		//shifts start their days off two apart, and the second on a shift three days after the first.
		if (!police && workers <= 2 * work.shifts) first_day_off = which_worker % work.shifts * DAYS_OFF + turn * 3;
		person.rest_days = 0;
		for (int i = 0; i < DAYS_OFF; i++)
		{
			person.rest_days |= (uint8_t)(1 << ((first_day_off + i) % DAYS_IN_WEEK));
		}
	}

	//Staff come before students and other workers, so that no school opens without teachers.
	size_t give_jobs(const scenario& town, const Places& places, population_plan& plan, std::vector<uint32_t>& adults)
	{
		places_to_fill jobs;
		//schools, shops, hospitals and stations first; ordinary workplaces take whoever is left over
		for (size_t place : plan.workplaces)
		{
			if (places.at(place).type != building_type::GENERIC_WORK || places.at(place).station)
			{
				jobs.add(place, places.at(place).staff_needed);
			}
		}
		size_t next_adult = 0;
		std::vector<size_t> hired(places.count(), 0);
		while (jobs.any() && next_adult < adults.size())
		{
			person_plan& person = plan.people[adults[next_adult++]];
			if (!person.in_workforce) continue;
			person.daily_place = jobs.take();
			person.staff = true;
			hired[(size_t)person.daily_place]++;
		}
		//shifts are given out only now that it is known how many each place took on
		std::vector<size_t> given(places.count(), 0);
		for (size_t i = 0; i < next_adult; i++)
		{
			person_plan& person = plan.people[adults[i]];
			if (!person.staff) continue; //not everyone passed over above was looking for work
			size_t place = (size_t)person.daily_place;
			give_shift(places, person, place, given[place]++, hired[place]);
		}
		return next_adult;
	}

	void give_other_jobs(const scenario& town, const Places& places, population_plan& plan, std::vector<uint32_t>& adults, size_t from)
	{
		places_to_fill jobs;
		for (size_t place : plan.workplaces)
		{
			if (places.at(place).type == building_type::GENERIC_WORK && !places.at(place).station)
			{
				jobs.add(place, places.at(place).staff_needed);
			}
		}
		std::vector<size_t> hired(places.count(), 0);
		for (size_t i = from; i < adults.size() && jobs.any(); i++)
		{
			person_plan& person = plan.people[adults[i]];
			if (person.daily_place != NOWHERE || !person.in_workforce) continue;
			person.daily_place = jobs.take();
			person.staff = true;
			give_shift(places, person, (size_t)person.daily_place, hired[(size_t)person.daily_place]++, 0); //offices: all work the same days
		}
	}

	//Children go to the school for their age; those old enough may go to university instead of working.
	void give_school_places(const scenario& town, const Places& places, population_plan& plan, std::vector<uint32_t>& children, std::vector<uint32_t>& adults)
	{
		places_to_fill schools[(size_t)building_type::COUNT];
		for (size_t i = 0; i < places.count(); i++)
		{
			const Places::building& building = places.at(i);
			if (building.station) continue;
			bool teaches = building.type == building_type::NURSERY || building.type == building_type::PRIMARY_SCHOOL
				|| building.type == building_type::SECONDARY_SCHOOL || building.type == building_type::COLLEGE
				|| building.type == building_type::UNIVERSITY;
			if (teaches && building.capacity > building.staff_needed) schools[(size_t)building.type].add(i, building.capacity - building.staff_needed);
		}

		auto send_to_school = [&](person_plan& person, building_type school)
		{
			person.daily_place = schools[(size_t)school].take();
			if (person.daily_place == NOWHERE) return;
			person.rest_days = WEEKEND;
			person.shift_starts = places.at((size_t)person.daily_place).opens;
			person.shift_ends = places.at((size_t)person.daily_place).closes;
		};
		for (uint32_t child : children)
		{
			person_plan& person = plan.people[child];
			building_type school = school_for_age(person.age);
			if (school != building_type::COUNT) send_to_school(person, school);
		}
		for (uint32_t grown : adults)
		{
			person_plan& person = plan.people[grown];
			if (person.age > OLDEST_STUDENT_AGE || person.staff) continue;
			if (rng::Chance(GOES_TO_UNIVERSITY)) send_to_school(person, building_type::UNIVERSITY);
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

population_plan plan_population(const scenario& town, const Places& places)
{
	population_plan plan;
	plan.people.resize(town.people);
	give_ages(town, plan.people);

	for (size_t i = 0; i < places.count(); i++)
	{
		if (!places.at(i).station && places.at(i).type == building_type::HOUSE) plan.houses.push_back(i);
		if (places.at(i).staff_needed > 0) plan.workplaces.push_back(i);
	}

	std::vector<uint32_t> adults, children;
	for (uint32_t i = 0; i < plan.people.size(); i++)
	{
		(plan.people[i].age >= ADULT_AGE ? adults : children).push_back(i);
	}
	rng::shuffle(adults);
	rng::shuffle(children);

	if (town.life.families) give_families(places, plan, adults, children);
	else give_homes(places, plan, adults, children);
	//Where not everyone wants work, the grown-ups are shuffled again: homes were handed out in their order, so hiring in
	//the same order would give every home a worker before any home had two
	if (town.life.work_share < 1 || town.life.work_share_over_65 < 1)
	{
		rng::shuffle(adults);
		for (uint32_t grown : adults)
		{
			person_plan& person = plan.people[grown];
			person.in_workforce = rng::Chance(person.age < RETIRING_AGE ? town.life.work_share : town.life.work_share_over_65);
		}
	}
	size_t next_adult = give_jobs(town, places, plan, adults);
	give_school_places(town, places, plan, children, adults);
	give_other_jobs(town, places, plan, adults, next_adult);
	return plan;
}

int where_to_be(const person_plan& person, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day)
{
	//School or work during their hours, otherwise home. Trips out for anything else come with the next piece of work.
	if (person.daily_place != NOWHERE && !person.rests_on(day) && between_times(minute_of_day, person.shift_starts, person.shift_ends))
	{
		return person.daily_place;
	}
	return person.house;
}
