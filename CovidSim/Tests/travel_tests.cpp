#include <algorithm>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <set>
#include <sstream>

#include "harness.h"

#include "Editor.h"
#include "EditorCommands.h"
#include "Simulation.h"

// Getting to places on time: how long a journey is reckoned to take, when people set off, how they walk, how fast
// the buses go, and the record of who was late and why.

namespace
{
	using B = building_type;
	using What = appointment::what;

	scenario town_from(const std::vector<std::string>& commands, uint32_t people)
	{
		scenario_editor editor;
		editor.start(scenario());
		std::ostringstream out;
		for (auto& command : commands)
		{
			std::string problem = run_command(editor, command, out);
			if (!problem.empty()) std::cout << "    the test's own town is wrong: " << command << ": " << problem << "\n";
		}
		scenario town = editor.town();
		town.people = people;
		town.disease.infection_chance = 0; // these are about where people go
		return town;
	}

	simulation_options options_for(const scenario& town, unsigned int seed)
	{
		simulation_options options;
		options.seed = seed;
		options.town = town;
		return options;
	}

	// Everybody lives twenty minutes' walk or more from an office, with nothing else to do.
	scenario walk_to_work()
	{
		scenario town = town_from({ "fill house 0 0 4 4", "place work 25 2 staff=100 capacity=100 hours=09:00-17:00" }, 80);
		change_scenario(town, "ages", "0,0,100,0,0");
		change_scenario(town, "behaviour", "timetable");
		return town;
	}

	// Homes at one end of a long town, work at the other, and a bus between them.
	scenario bus_to_work(uint32_t people = 100)
	{
		scenario town = town_from({ "set grid_size 120", "fill house 0 0 9 4", "place work 115 2 staff=200 capacity=200 hours=09:00-17:00",
			"station 5 5 bus staff=0 capacity=200", "station 60 5 bus staff=0 capacity=200", "station 113 4 bus staff=0 capacity=200",
			"line Long bus colour=2e8b57", "stop Long 5 5", "stop Long 60 5", "stop Long 113 4" }, people);
		change_scenario(town, "ages", "0,0,100,0,0");
		change_scenario(town, "behaviour", "timetable");
		return town;
	}

	void run_for(Simulation& simulation, int days)
	{
		for (int minute = 0; minute < days * 1440; minute++) simulation.step();
	}
}

TEST("on time: whoever leaves home when work starts is put down as late by their own doing")
{
	Simulation simulation(options_for(walk_to_work(), 801));
	run_for(simulation, 4);
	const Punctuality::tally& work = simulation.punctuality.of(What::WORK);
	std::cout << "    " << work.journeys << " journeys to work, " << work.minutes_late / work.journeys << " minutes late on average\n";
	CHECK(work.journeys >= 4 * 70);
	CHECK_EQUAL(work.late, work.journeys);
	CHECK_EQUAL(work.left_late, work.journeys);
	CHECK_EQUAL(work.left_in_time, 0u);
	CHECK_EQUAL(work.never_there, 0u);
	CHECK(work.minutes_late / work.journeys > 20);
	CHECK_EQUAL(simulation.punctuality.altogether().journeys, work.journeys);
}

TEST("on time: the record tells what people did from how the journey went")
{
	scenario town = walk_to_work();
	Simulation simulation(options_for(town, 802));
	int work = (int)simulation.population.workplaces[0];
	const Places::building& office = simulation.places.at((size_t)work);
	Agent& agent = *simulation.agents[0];
	double needs = simulation.travel->minutes_to(0, work, agent);
	CHECK(needs >= 20 && needs <= 40);

	// The same person, let us say, on several mornings.
	struct morning { int leaves; double reckoned; int arrives; int back_home_at; };
	const int DUE = 540, ALL_DAY = 100000;
	Punctuality::tally what;
	auto watch = [&](const morning& day)
	{
		Punctuality record(simulation.population);
		auto home = agent.get_location();
		for (int minute = day.leaves; minute < day.leaves + 1440; minute++)
		{
			if (minute == day.arrives) simulation.world->edit_agent_location({ office.x, office.y }, agent);
			bool going = minute < day.back_home_at;
			appointment to;
			if (going) to = { What::WORK, work, DUE, day.reckoned, false };
			record.watch(0, (uint32_t)minute, to, agent, simulation.places, *simulation.travel);
		}
		simulation.world->edit_agent_location(home, agent);
		return record.of(What::WORK);
	};
	simulation.places.enter((size_t)simulation.population.houses[(size_t)simulation.population.people[0].house], agent, false);

	what = watch({ DUE - 60, -1, DUE - 20, ALL_DAY }); // in good time
	CHECK_EQUAL(what.journeys, 1u); CHECK_EQUAL(what.late, 0u); CHECK_EQUAL(what.left_in_time, 1u); CHECK_EQUAL(what.minutes_early, 20.0);
	what = watch({ DUE - 60, -1, DUE + 5, ALL_DAY }); // five minutes is not called late
	CHECK_EQUAL(what.late, 0u); CHECK_EQUAL(what.minutes_late, 5.0);
	what = watch({ DUE - 60, -1, DUE + 6, ALL_DAY }); // in good time, but the journey went badly
	CHECK_EQUAL(what.late, 1u); CHECK_EQUAL(what.misjudged, 1u); CHECK_EQUAL(what.left_in_time_and_late, 1u);
	what = watch({ DUE - 10, 10, DUE + 20, ALL_DAY }); // as they reckoned, and they reckoned wrong
	CHECK_EQUAL(what.misjudged, 1u); CHECK_EQUAL(what.left_in_time, 0u);
	what = watch({ DUE - 10, 30, DUE + 20, ALL_DAY }); // later than they knew they should have
	CHECK_EQUAL(what.left_late, 1u); CHECK_EQUAL(what.misjudged, 0u);
	what = watch({ DUE - 60, -1, ALL_DAY, DUE + 30 }); // gave up on the way
	CHECK_EQUAL(what.late, 1u); CHECK_EQUAL(what.never_there, 1u); CHECK_EQUAL(what.misjudged, 1u);
	what = watch({ DUE - 60, -1, ALL_DAY, DUE - 30 }); // called off beforehand
	CHECK_EQUAL(what.journeys, 0u);
	simulation.places.leave(agent);
	what = watch({ DUE - 10, -1, DUE + 20, ALL_DAY }); // still out when they should have been on their way
	CHECK_EQUAL(what.stayed_on, 1u); CHECK_EQUAL(what.left_late, 0u);
}

TEST("on time: a journey by bus is reckoned with the wait")
{
	Simulation simulation(options_for(bus_to_work(), 803));
	int work = (int)simulation.population.workplaces[0];
	double by_bus = simulation.travel->minutes_without_a_car(0, 0, work);
	std::cout << "    " << by_bus << " minutes by bus\n";
	CHECK(by_bus > 108 / 1.5 + 10); // the ride alone, at a square and a half a minute, and walking to it
}

TEST("on time: people going to meet friends reckon on the way they will really travel")
{
	// Homes at two ends of a wide town with everywhere to go in the middle: too far to walk to, for anyone with a car.
	scenario town = town_from({ "set grid_size 80", "fill house 0 0 9 9", "fill house 60 60 69 69", "place supermarket 40 40 staff=20 capacity=200 hours=08:00-20:00",
		"place pub 44 40 staff=8 capacity=150 hours=11:00-23:00", "place cafe 42 40 staff=8 capacity=150 hours=11:00-23:00", "place park 36 36" }, 500);
	town.meet_ups = 1;
	town.cars.owned = 1;
	Simulation simulation(options_for(town, 804));
	size_t drivers = 0, as_if_on_foot = 0;
	for (int minute = 0; minute < 14 * 1440; minute++)
	{
		std::vector<bool> already(simulation.agents.size());
		for (size_t i = 0; i < already.size(); i++) already[i] = simulation.behaviour.expected_at(i).kind == What::MEET_UP;
		simulation.step();
		for (size_t i = 0; i < already.size(); i++)
		{
			const appointment& to = simulation.behaviour.expected_at(i);
			if (already[i] || to.kind != What::MEET_UP) continue;
			// nobody has moved off yet: whoever is going by car is still picking up the keys
			auto [x, y] = simulation.agents[i]->get_location();
			const Places::building& there = simulation.places.at((size_t)to.where);
			bool at_the_wheel = std::any_of(simulation.cars.all().begin(), simulation.cars.all().end(), [&](const Cars::car& car)
			{
				return car.taken_by == (int)i && simulation.places.at(car.place).x == x && simulation.places.at(car.place).y == y;
			});
			if (!at_the_wheel || walking_pace::squares(x, y, there.x, there.y) < 30) continue;
			drivers++;
			as_if_on_foot += to.reckoned > 35 ? 1 : 0; // two drives, for someone already out in the car, and the longest is 14
		}
	}
	std::cout << "    " << drivers << " people drove to meet friends, " << as_if_on_foot << " of them having allowed time to walk\n";
	CHECK(drivers > 30);
	CHECK_EQUAL(as_if_on_foot, 0u);
}
