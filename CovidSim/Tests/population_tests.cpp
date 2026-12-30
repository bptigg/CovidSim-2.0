#include <fstream>
#include <map>
#include <algorithm>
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

TEST("population: two or more staff are never all off on the same day, and two on a shift cover it all week")
{
	using DAY = CONSTANTS::DAY_OF_THE_WEEK;
	//shops with one, two and three shifts to cover
	const std::pair<const char*, uint32_t> kinds[] = { { " hours=09:00-17:00", 1 }, { " hours=08:00-20:00", 2 }, { "", 3 } };
	for (auto [hours, shifts] : kinds)
	{
		for (uint32_t staff = 1; staff <= 10; staff++)
		{
			scenario town = town_from({ "fill house 0 0 5 9", "place shop 8 8 staff=" + std::to_string(staff) + hours });
			town.people = 100;
			for (unsigned int seed = 1; seed <= 5; seed++)
			{
				rng::set_seed(seed);
				Places places(town);
				population_plan population = plan_population(town, places);
				CHECK_EQUAL(places.at(population.workplaces.at(0)).shifts, shifts);

				std::vector<const person_plan*> workers;
				for (const person_plan& person : population.people) if (person.staff) workers.push_back(&person);
				CHECK_EQUAL(workers.size(), (size_t)staff);

				std::string bare;
				std::map<uint32_t, std::vector<const person_plan*>> on_shift;
				for (const person_plan* worker : workers) on_shift[worker->shift_starts].push_back(worker);
				for (int day = 0; day < 7; day++)
				{
					auto in = [day](const person_plan* worker) { return !worker->rests_on((DAY)day); };
					//one person has two days off a week, and nobody to stand in
					if (staff > 1 && std::none_of(workers.begin(), workers.end(), in)) bare += " day " + std::to_string(day);
					for (auto& [starts, sharing] : on_shift)
					{
						if (staff == 2 * shifts && std::none_of(sharing.begin(), sharing.end(), in)) bare += " shift at " + std::to_string(starts) + " on day " + std::to_string(day);
					}
				}
				if (!bare.empty()) bare = std::to_string(staff) + " staff, " + std::to_string(shifts) + " shifts:" + bare;
				CHECK_EQUAL(bare, std::string());
			}
		}
	}
}

namespace
{
	// So many homes of each size, several to a square, in the shares of the 2021 census, sizes taking turns along the list.
	scenario census_town(uint32_t people, uint32_t homes)
	{
		scenario town;
		town.people = people;
		town.grid_size = 100;
		const uint32_t SHARE[] = { 30, 34, 16, 13, 4, 3 };
		uint32_t made = 0, kind = 0;
		for (uint32_t i = 0; i < homes; i++)
		{
			while (made >= SHARE[kind]) { made = 0; kind = (kind + 1) % 6; }
			made++;
			scenario_building home;
			home.x = i / 12 % 100;
			home.y = i / 1200;
			home.capacity = kind + 1;
			town.buildings.push_back(home);
		}
		return town;
	}

	scenario homes_of(uint32_t people, uint32_t homes, uint32_t capacity)
	{
		scenario town = census_town(people, homes);
		for (auto& home : town.buildings) home.capacity = capacity;
		return town;
	}

	struct household { uint32_t adults = 0, children = 0, holds = 0; };

	struct households
	{
		std::vector<household> all;
		size_t unhoused_adults = 0, unhoused_children = 0, with_children = 0, two_or_more = 0, lone = 0, overfull = 0, alone = 0, empty_of_grown_ups = 0;
	};

	households households_of(const scenario& town, uint32_t seed)
	{
		Places places(town);
		rng::set_seed(seed);
		population_plan plan = plan_population(town, places);
		households found;
		found.all.resize(plan.houses.size());
		for (size_t i = 0; i < plan.houses.size(); i++) found.all[i].holds = places.at(plan.houses[i]).capacity;
		for (auto& person : plan.people)
		{
			bool child = person.age < ADULT;
			if (person.house == NOWHERE) (child ? found.unhoused_children : found.unhoused_adults)++;
			else (child ? found.all[(size_t)person.house].children : found.all[(size_t)person.house].adults)++;
		}
		for (auto& home : found.all)
		{
			found.overfull += home.adults + home.children > home.holds;
			found.alone += home.children > 0 && home.adults == 0;
			if (home.children == 0) continue;
			found.with_children++;
			found.two_or_more += home.children > 1;
			found.lone += home.adults == 1;
		}
		return found;
	}

	scenario with_families(scenario town)
	{
		CHECK_EQUAL(change_scenario(town, "homes.families", "on"), "");
		return town;
	}
}

TEST("households: in a town with families most children have a brother or sister, and about one home in four has one parent")
{
	scenario town = with_families(census_town(10000, 4300));
	for (uint32_t seed = 1; seed <= 20; seed++)
	{
		households found = households_of(town, seed);
		CHECK_EQUAL(found.unhoused_adults + found.unhoused_children, 0u);
		CHECK_EQUAL(found.overfull, 0u);
		CHECK_EQUAL(found.alone, 0u);
		double two = (double)found.two_or_more / (double)found.with_children, lone = (double)found.lone / (double)found.with_children;
		CHECK(two >= 0.45 && two <= 0.65);
		CHECK(lone >= 0.15 && lone <= 0.32);
		if (two < 0.45 || two > 0.65 || lone < 0.15 || lone > 0.32) std::cout << "    seed " << seed << ": two or more " << two << ", one adult " << lone << "\n";
	}
}

TEST("households: families fit towns with too few homes, room to spare, no children and homes all of one size")
{
	for (uint32_t seed = 1; seed <= 5; seed++)
	{
		households crowded = households_of(with_families(census_town(2000, 300)), seed);
		CHECK_EQUAL(crowded.overfull + crowded.alone, 0u);
		size_t room = 0, taken = 0;
		for (auto& home : crowded.all) { room += home.holds; taken += home.adults + home.children; }
		CHECK_EQUAL(taken, room);

		households roomy = households_of(with_families(census_town(2000, 3000)), seed);
		CHECK_EQUAL(roomy.overfull + roomy.alone + roomy.unhoused_adults + roomy.unhoused_children, 0u);

		scenario grown = with_families(census_town(2000, 900));
		grown.ages = { { 0, 0, 60, 20, 20 } };
		households no_children = households_of(grown, seed);
		CHECK_EQUAL(no_children.overfull + no_children.unhoused_adults + no_children.with_children, 0u);

		for (uint32_t size : { 1u, 4u, 10u })
		{
			households same = households_of(with_families(homes_of(2000, 2000 / size + 20, size)), seed);
			CHECK_EQUAL(same.overfull + same.alone + same.unhoused_adults, 0u);
			if (size > 1) CHECK_EQUAL(same.unhoused_children, 0u);
		}

		//more children than grown-ups
		scenario young = with_families(census_town(2000, 850));
		young.ages = { { 30, 40, 30, 0, 0 } };
		households many_children = households_of(young, seed);
		CHECK_EQUAL(many_children.overfull + many_children.alone, 0u);
	}
}

TEST("households: whether a town has families is saved, and only when it has")
{
	auto bytes = [](const scenario& town)
	{
		std::string path = harness::temp_file("covidsim_life.cvsn");
		CHECK_EQUAL(save_scenario(town, path), "");
		std::ifstream file(path, std::ios::binary);
		return std::string{ std::istreambuf_iterator<char>(file), {} };
	};
	scenario town = with_families(scenario());
	CHECK(bytes(town).find("LIFE") != std::string::npos);
	CHECK(bytes(scenario()).find("LIFE") == std::string::npos);
	scenario loaded;
	CHECK_EQUAL(load_scenario(loaded, harness::temp_file("covidsim_life.cvsn")), "");
	CHECK(loaded == scenario());
	CHECK_EQUAL(save_scenario(town, harness::temp_file("covidsim_life.cvsn")), "");
	CHECK_EQUAL(load_scenario(loaded, harness::temp_file("covidsim_life.cvsn")), "");
	CHECK(loaded == town);
	CHECK(describe_scenario(loaded).find("homes.families = on\n") != std::string::npos);
}

namespace
{
	// The census homes, with a police station, a school, a hospital and one great workplace of so many jobs.
	scenario town_with_jobs(uint32_t people, uint32_t homes, uint32_t office_jobs)
	{
		scenario town = census_town(people, homes);
		auto put = [&](building_type type, uint32_t x, uint32_t staff, uint32_t capacity)
		{
			scenario_building one;
			one.type = type;
			one.x = x;
			one.y = 99;
			one.staff = staff;
			one.capacity = capacity;
			town.buildings.push_back(one);
		};
		put(building_type::GENERIC_WORK, 0, office_jobs, office_jobs);
		put(building_type::POLICE, 1, 10, 6);
		put(building_type::PRIMARY_SCHOOL, 2, 35, 1000);
		put(building_type::HOSPITAL, 3, 120, 200);
		return town;
	}

	size_t homes_with_no_worker(const population_plan& plan)
	{
		std::vector<uint32_t> grown(plan.houses.size()), working(plan.houses.size());
		for (auto& person : plan.people)
		{
			if (person.house == NOWHERE || person.age < ADULT) continue;
			grown[(size_t)person.house]++;
			working[(size_t)person.house] += person.staff;
		}
		size_t none = 0;
		for (size_t i = 0; i < grown.size(); i++) none += grown[i] > 0 && working[i] == 0;
		return none;
	}
}

TEST("workforce: the asked-for shares want work, nobody else is hired, and the posts that come first are still filled")
{
	scenario town = town_with_jobs(10000, 4300, 8000);
	CHECK_EQUAL(change_scenario(town, "work.share", "0.77"), "");
	CHECK_EQUAL(change_scenario(town, "work.share_over_65", "0.12"), "");
	for (uint32_t seed = 1; seed <= 20; seed++)
	{
		Places places(town);
		rng::set_seed(seed);
		population_plan plan = plan_population(town, places);
		double under = 0, wanting_under = 0, over = 0, wanting_over = 0;
		size_t hired_outside = 0, police = 0, teachers = 0, nurses = 0;
		for (auto& person : plan.people)
		{
			if (person.age < ADULT) continue;
			(person.age < 65 ? under : over)++;
			if (person.in_workforce) (person.age < 65 ? wanting_under : wanting_over)++;
			if (!person.staff) continue;
			hired_outside += !person.in_workforce;
			building_type at = places.at((size_t)person.daily_place).type;
			police += at == building_type::POLICE;
			teachers += at == building_type::PRIMARY_SCHOOL;
			nurses += at == building_type::HOSPITAL;
		}
		CHECK(std::abs(wanting_under / under - 0.77) < 0.03);
		CHECK(std::abs(wanting_over / over - 0.12) < 0.03);
		CHECK_EQUAL(hired_outside, 0u);
		CHECK_EQUAL(police, 10u);
		CHECK_EQUAL(teachers, 35u);
		CHECK_EQUAL(nurses, 120u);
		CHECK(homes_with_no_worker(plan) > 0);
	}
}

TEST("workforce: with some out of it, jobs are not handed out in the order that homes were")
{
	scenario town = town_with_jobs(2000, 850, 700);
	town.ages = { { 0, 0, 60, 40, 0 } };
	rng::set_seed(4);
	CHECK_EQUAL(homes_with_no_worker(plan_population(town, Places(town))), 0u); //as it has always been
	CHECK_EQUAL(change_scenario(town, "work.share_over_65", "0.5"), ""); //which puts nobody out here, as none are over 65
	rng::set_seed(4);
	CHECK(homes_with_no_worker(plan_population(town, Places(town))) > 85);
}

TEST("workforce: the shares are saved, and one that is not a share is refused")
{
	scenario town;
	CHECK_EQUAL(change_scenario(town, "work.share", "0.77"), "");
	CHECK_EQUAL(change_scenario(town, "work.share_over_65", "0.12"), "");
	CHECK_EQUAL(save_scenario(town, harness::temp_file("covidsim_work.cvsn")), "");
	scenario loaded;
	CHECK_EQUAL(load_scenario(loaded, harness::temp_file("covidsim_work.cvsn")), "");
	CHECK(loaded == town);
	CHECK(describe_scenario(loaded).find("work.share = 0.77\n") != std::string::npos);
	CHECK(describe_scenario(loaded).find("work.share_over_65 = 0.12\n") != std::string::npos);
	for (const char* value : { "-0.1", "1.1", "nan" })
	{
		scenario_editor editor;
		editor.start(scenario());
		CHECK(!editor.set("work.share", value).empty());
		CHECK(!editor.set("work.share_over_65", value).empty());
	}
}
