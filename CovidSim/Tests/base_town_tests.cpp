#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <sstream>

#include "harness.h"

#include "Editor.h"
#include "EditorCommands.h"
#include "Money.h"
#include "Places.h"
#include "Population.h"
#include "Random.h"
#include "Roads.h"
#include "Simulation.h"

// The town of ten thousand, as committed in Scenarios/base-town.txt. Only the last test here steps it, and only for a
// day: it is far too big for any more, and no other test should.

namespace
{
	using B = building_type;

	// Built once, as its commands take a while with the memory checks on
	const scenario& base_town()
	{
		static const scenario town = []
		{
			scenario_editor editor;
			editor.start(scenario());
			std::ifstream script(std::string(COVIDSIM_SCENARIOS) + "/base-town.txt");
			CHECK(script.good());
			std::ostringstream out;
			for (std::string line; std::getline(script, line);)
			{
				if (line == "save") continue; //there is nowhere to save it to
				std::string problem = run_command(editor, line, out);
				if (!problem.empty()) { CHECK_EQUAL(line + ": " + problem, ""); break; }
			}
			return editor.town();
		}();
		return town;
	}
}

TEST("base town: it has the places it says it has, and the people in them add up")
{
	const scenario& town = base_town();
	CHECK_EQUAL(town.people, 10000u);
	std::map<B, size_t> many;
	std::map<B, uint32_t> staff;
	std::map<uint32_t, size_t> homes_of;
	size_t homes = 0;
	uint32_t jobs = 0, room = 0;
	for (auto& one : town.buildings)
	{
		many[one.type]++;
		staff[one.type] += one.staff;
		jobs += one.staff;
		if (one.type == B::HOUSE) { homes++; homes_of[one.capacity]++; room += one.capacity; }
		if (one.type == B::GENERIC_WORK) CHECK(one.staff >= 4 && one.staff <= 120);
		if (one.type == B::HOSPITAL) CHECK_EQUAL(one.beds, 24u);
		if (one.type == B::POLICE) CHECK_EQUAL(one.capacity, 6u);
	}
	const std::pair<B, size_t> EXPECTED[] = { { B::NURSERY, 8 }, { B::PRIMARY_SCHOOL, 3 }, { B::SECONDARY_SCHOOL, 1 }, { B::COLLEGE, 1 },
		{ B::HOSPITAL, 1 }, { B::POLICE, 1 }, { B::PUB, 5 }, { B::CAFE, 6 }, { B::RESTAURANT, 9 }, { B::SUPERMARKET, 2 }, { B::SHOP, 45 },
		{ B::CINEMA, 1 }, { B::PLACE_OF_WORSHIP, 6 }, { B::PARK, 4 }, { B::PLAYGROUND, 5 }, { B::SPORTS_GROUND, 2 }, { B::NATURE_RESERVE, 1 } };
	for (auto& [type, count] : EXPECTED) CHECK_EQUAL(type_name(type) + " x " + std::to_string(many[type]), type_name(type) + " x " + std::to_string(count));
	CHECK(many[B::GENERIC_WORK] >= 120 && many[B::GENERIC_WORK] <= 180);
	CHECK_EQUAL(staff[B::SHOP] + staff[B::SUPERMARKET], 560u);
	CHECK_EQUAL(staff[B::HOSPITAL], 120u);
	CHECK_EQUAL(staff[B::POLICE], 10u);

	for (auto& station : town.stations) jobs += station.staff;
	CHECK_EQUAL(jobs, 4640u);
	CHECK_EQUAL(town.stations.size(), 9u);
	CHECK_EQUAL(std::count_if(town.stations.begin(), town.stations.end(), [](auto& one) { return one.types.size() > 1; }), 1);
	CHECK_EQUAL(town.lines.size(), 3u);

	//homes of each size, in 100, as the census has them
	CHECK_EQUAL(room, 10000u);
	const double SHARE[] = { 30, 34, 16, 13, 4, 3 };
	for (uint32_t size = 1; size <= 6; size++) CHECK(std::abs(100.0 * (double)homes_of[size] / (double)homes - SHARE[size - 1]) < 1);

	CHECK(town.life.families);
	CHECK_EQUAL(town.life.work_share, 0.77);
	CHECK_EQUAL(town.life.work_share_over_65, 0.12);
	CHECK_EQUAL(town.budget.pension, 1.1);
	CHECK_EQUAL(town.budget.rent, 0.3);
	CHECK_EQUAL(town.budget.needs_adult, 0.12);
	CHECK_EQUAL(town.budget.needs_child, 0.06);
	CHECK_EQUAL(town.budget.wants_adult, 0.15);
	CHECK(!town.budget.on && !town.approval.on && !town.crime.offences && town.government.model == government_model::NONE);
	CHECK_EQUAL(town.crime.prison_places, 40);
	CHECK_EQUAL(town.crime.prison_outsiders, 14);
	CHECK_EQUAL(town.crime.prison_staff, 15);
}

TEST("base town: everyone is housed, every child has a school place, jobs are filled and work is not far off")
{
	const scenario& town = base_town();
	for (auto& problem : cut_off_places(town)) CHECK_EQUAL(problem, "");
	Places places(town);
	for (uint32_t seed = 1; seed <= 5; seed++)
	{
		rng::set_seed(seed);
		population_plan plan = plan_population(town, places);
		size_t unhoused = 0, no_school = 0, hired = 0, jobs = 0;
		std::vector<double> away;
		for (size_t place : plan.workplaces) jobs += places.at(place).staff_needed;
		for (auto& person : plan.people)
		{
			hired += person.staff;
			if (person.house == NOWHERE) { unhoused++; continue; }
			if (person.age < 18 && person.daily_place == NOWHERE) no_school++;
			if (person.daily_place == NOWHERE) continue;
			const Places::building& home = places.at(plan.houses[(size_t)person.house]), & there = places.at((size_t)person.daily_place);
			away.push_back(std::hypot((double)home.x - there.x, (double)home.y - there.y) * town.metres_per_square / 1000);
		}
		CHECK_EQUAL(plan.people.size(), 10000u);
		CHECK_EQUAL(unhoused, 0u);
		CHECK_EQUAL(no_school, 0u);
		CHECK((double)hired >= 0.98 * (double)jobs);
		std::nth_element(away.begin(), away.begin() + (std::ptrdiff_t)(away.size() / 2), away.end());
		double median = away.empty() ? 0 : away[away.size() / 2];
		CHECK(median >= 0.8 && median <= 2.0);
	}
}

//Money alone, which steps in a moment what the whole town would take an hour over. No one is ill, and nothing is shut.
TEST("base town: with household budgets on, benefits leave under 3 in 100 homes desperate after two months")
{
	scenario town = base_town();
	CHECK(town.benefits.on);
	town.budget.on = true;
	Places places(town);
	for (uint32_t seed = 1; seed <= 3; seed++)
	{
		rng::set_seed(seed);
		population_plan plan = plan_population(town, places);
		std::vector<std::shared_ptr<Agent>> agents;
		for (size_t i = 0; i < plan.people.size(); i++) agents.push_back(std::make_shared<Agent>());
		Money money(town.money, plan, town.budget, &places, seed, town.benefits);
		for (uint32_t day = 0; day < 59; day++) money.end_the_day(places, (CONSTANTS::DAY_OF_THE_WEEK)(day % 7), agents);
		double share = 100.0 * money.today().homes_desperate / (double)plan.houses.size();
		std::cout << "    seed " << seed << ": " << share << " in 100 desperate at day 59\n";
		CHECK(share < 3);
	}
}

TEST("base town: over a day people get to work, every kind of place is staffed and nobody is lost")
{
	simulation_options options;
	options.seed = 1;
	options.town = base_town();
	options.town.disease.infection_chance = 0;
	Simulation simulation(options);
	simulation.infection->start_them_off({});
	simulation.agents[0]->set_infection_state(Agent::infection_state::SUCEPTIBLE); //ill from the outset otherwise

	const auto& people = simulation.population.people;
	std::vector<bool> got_there(people.size());
	std::set<B> staffed;
	for (int minute = 0; minute < 1440; minute++)
	{
		simulation.step();
		for (size_t i = 0; i < people.size(); i++)
		{
			const Agent& agent = *simulation.agents[i];
			if (people[i].staff && agent.get_inside() == people[i].daily_place && agent.working_here()) got_there[i] = true;
		}
		if (minute % 30 != 0) continue;
		for (auto& place : simulation.places.all()) if (!place.station && !place.vehicle && place.staff_inside > 0) staffed.insert(place.type);
	}

	//Office hours on the first day, which is a Monday; shift workers may be on nights or on a day off
	size_t due = 0, arrived = 0, on_the_map = 0;
	for (size_t i = 0; i < people.size(); i++)
	{
		auto [x, y] = simulation.agents[i]->get_location();
		on_the_map += x < options.town.grid_size && y < options.town.grid_size;
		if (!people[i].staff || people[i].rests_on(CONSTANTS::DAY_OF_THE_WEEK::MONDAY) || people[i].shift_starts >= people[i].shift_ends) continue;
		due++;
		arrived += got_there[i];
	}
	CHECK(due > 2000);
	CHECK((double)arrived >= 0.9 * (double)due);
	for (auto& building : options.town.buildings)
	{
		if (building.staff > 0 && !staffed.count(building.type)) CHECK_EQUAL(type_name(building.type) + " is never staffed", "");
	}
	CHECK_EQUAL(on_the_map, 10000u);
	CHECK_EQUAL(simulation.agents.size(), 10000u);
}
