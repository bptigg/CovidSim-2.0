#include <map>
#include <sstream>

#include "harness.h"

#include "Editor.h"
#include "EditorCommands.h"
#include "Places.h"
#include "Population.h"
#include "Random.h"

namespace
{
	using B = building_type;

	const uint32_t ADULT = 18;

	// Builds a town from editor commands, so the tests read like the scenarios people will write.
	scenario town_from(const std::vector<std::string>& commands)
	{
		scenario_editor editor;
		editor.start(scenario());
		std::ostringstream out;
		for (auto& command : commands)
		{
			std::string problem = run_command(editor, command, out);
			if (!problem.empty()) std::cout << "    the test's own town is wrong: " << command << ": " << problem << "\n";
		}
		return editor.town();
	}

	// Houses for everyone, a school of each kind, and a few workplaces.
	scenario full_town(uint32_t people = 200)
	{
		scenario town = town_from({
			"fill house 0 0 9 9 large",          // 100 houses, capacity 8
			"place nursery 12 0",
			"place primary-school 14 0",
			"place secondary-school 16 0",
			"place college 18 0",
			"place university 20 0 small",
			"place hospital 22 0",
			"fill work 12 5 16 5",               // 5 workplaces, 50 jobs each
			"place park 30 30",                  // nobody works in a park
		});
		town.people = people;
		return town;
	}

	size_t count_if_people(const population_plan& plan, const std::function<bool(const person_plan&)>& test)
	{
		size_t found = 0;
		for (auto& person : plan.people) found += test(person) ? 1 : 0;
		return found;
	}
}

TEST("population: a town with only a handful of people still works")
{
	scenario town = town_from({ "place house 0 0" });
	town.people = 4;
	rng::set_seed(12);
	population_plan plan = plan_population(town, Places(town));
	CHECK_EQUAL(plan.people.size(), 4u);
}

TEST("population: ages follow the bands in the scenario")
{
	scenario town = full_town(20000);
	town.ages = age_bands();
	rng::set_seed(1);
	population_plan plan = plan_population(town, Places(town));
	CHECK_EQUAL(plan.people.size(), 20000u);

	double in_band[age_bands::COUNT] = {};
	for (auto& person : plan.people)
	{
		for (size_t band = 0; band < age_bands::COUNT; band++)
		{
			if (person.age >= age_bands::LOWEST_AGE[band] && person.age <= age_bands::HIGHEST_AGE[band]) in_band[band]++;
		}
	}
	for (size_t band = 0; band < age_bands::COUNT; band++)
	{
		double percentage = in_band[band] * 100 / 20000;
		CHECK(std::abs(percentage - town.ages.percentage[band]) < 1.5);
	}
}

TEST("population: an unusual set of age bands is followed too")
{
	scenario town = full_town(5000);
	CHECK_EQUAL(change_scenario(town, "ages", "0,0,100,0,0"), "");
	rng::set_seed(2);
	population_plan plan = plan_population(town, Places(town));
	CHECK_EQUAL(count_if_people(plan, [](auto& person) { return person.age < ADULT || person.age > 49; }), 0u);
}

TEST("population: everyone lives somewhere, and no house is overfull")
{
	scenario town = full_town();
	rng::set_seed(3);
	population_plan plan = plan_population(town, Places(town));
	CHECK_EQUAL(plan.houses.size(), 100u);
	CHECK_EQUAL(count_if_people(plan, [](auto& person) { return person.house == NOWHERE; }), 0u);

	std::map<int, size_t> living_here;
	for (auto& person : plan.people) living_here[person.house]++;
	for (auto& [house, living] : living_here) CHECK(living <= town.buildings[plan.houses[house]].capacity);
}

TEST("population: no child lives without an adult")
{
	scenario town = full_town();
	for (unsigned seed = 1; seed <= 20; seed++)
	{
		rng::set_seed(seed);
		population_plan plan = plan_population(town, Places(town));
		std::map<int, size_t> adults, children;
		for (auto& person : plan.people) (person.age >= ADULT ? adults : children)[person.house]++;
		for (auto& [house, young] : children) CHECK(adults[house] > 0);
	}
}

TEST("population: people without a house are told, rather than squeezed in")
{
	scenario town = town_from({ "place house 0 0 small" }); // capacity 2
	town.people = 50;
	rng::set_seed(4);
	population_plan plan = plan_population(town, Places(town));
	CHECK_EQUAL(count_if_people(plan, [](auto& person) { return person.house != NOWHERE; }), 2u);
}

TEST("population: children go to the school for their age")
{
	scenario town = full_town(2000);
	rng::set_seed(5);
	population_plan plan = plan_population(town, Places(town));
	for (auto& person : plan.people)
	{
		if (person.staff || person.daily_place == NOWHERE) continue;
		B type = town.buildings[person.daily_place].type;
		if (person.age < ADULT) CHECK(type == school_for_age(person.age));
	}
	CHECK(school_for_age(3) == B::NURSERY);
	CHECK(school_for_age(8) == B::PRIMARY_SCHOOL);
	CHECK(school_for_age(13) == B::SECONDARY_SCHOOL);
	CHECK(school_for_age(17) == B::COLLEGE);
	CHECK(school_for_age(30) == B::COUNT);
}

TEST("population: schools and workplaces are not overfilled")
{
	scenario town = full_town(2000);
	rng::set_seed(6);
	population_plan plan = plan_population(town, Places(town));
	std::map<int, size_t> staff, others;
	for (auto& person : plan.people)
	{
		if (person.daily_place != NOWHERE) (person.staff ? staff : others)[person.daily_place]++;
	}
	for (auto& [place, people] : others)
	{
		auto& building = town.buildings[place];
		CHECK(people + building.staff <= building.capacity);
	}
	for (auto& [place, working] : staff) CHECK(working <= town.buildings[place].staff);
}

TEST("population: staff are adults, and every job is listed")
{
	scenario town = full_town(2000);
	rng::set_seed(7);
	population_plan plan = plan_population(town, Places(town));
	CHECK_EQUAL(plan.workplaces.size(), 11u); // 5 workplaces, 5 schools, 1 hospital
	CHECK_EQUAL(count_if_people(plan, [](auto& person) { return person.staff && person.age < ADULT; }), 0u);

	// Every school needs its staff before anyone else gets a job, or the children have nobody to teach them.
	std::map<int, size_t> staff;
	for (auto& person : plan.people) if (person.staff) staff[person.daily_place]++;
	for (size_t place : plan.workplaces)
	{
		if (town.buildings[place].type == B::GENERIC_WORK) continue;
		CHECK_EQUAL(staff[(int)place], town.buildings[place].staff);
	}
}

TEST("population: when there are more people than jobs, the rest stay at home")
{
	scenario town = town_from({ "fill house 0 0 9 9 large", "place work 12 5 small" }); // 25 jobs
	town.people = 500;
	CHECK_EQUAL(change_scenario(town, "ages", "0,0,100,0,0"), "");
	rng::set_seed(8);
	population_plan plan = plan_population(town, Places(town));
	CHECK_EQUAL(count_if_people(plan, [](auto& person) { return person.daily_place != NOWHERE; }), 25u);
}

TEST("population: a town with no buildings leaves everyone unplaced")
{
	scenario town;
	rng::set_seed(9);
	population_plan plan = plan_population(town, Places(town));
	CHECK_EQUAL(plan.people.size(), 200u);
	CHECK_EQUAL(count_if_people(plan, [](auto& person) { return person.house == NOWHERE && person.daily_place == NOWHERE; }), 200u);
}

TEST("population: the same seed gives the same people")
{
	scenario town = full_town(1000);
	rng::set_seed(10);
	population_plan first = plan_population(town, Places(town));
	rng::set_seed(10);
	population_plan second = plan_population(town, Places(town));
	bool same = first.people.size() == second.people.size();
	for (size_t i = 0; same && i < first.people.size(); i++)
	{
		auto& a = first.people[i];
		auto& b = second.people[i];
		same = a.age == b.age && a.house == b.house && a.daily_place == b.daily_place && a.staff == b.staff;
	}
	CHECK(same);
}

TEST("population: a big town is planned quickly")
{
	scenario town = town_from({ "set grid_size 600", "fill house 0 0 499 199 large", "fill work 0 300 199 399" });
	town.people = 500000;
	rng::set_seed(11);
	auto start = std::chrono::steady_clock::now();
	population_plan plan = plan_population(town, Places(town));
	double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
	std::cout << "    planned 500,000 people in " << seconds << " seconds\n";
	CHECK(seconds < 20);
	CHECK_EQUAL(count_if_people(plan, [](auto& person) { return person.house == NOWHERE; }), 0u);
}
