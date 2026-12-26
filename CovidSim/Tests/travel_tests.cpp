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

	// Everything there is for getting there on time.
	scenario all_on(scenario town)
	{
		town.travel = { true, true, true, 10, true };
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

TEST("on time: each part has its own switch, all off to begin with, and is saved with the town")
{
	scenario town = walk_to_work();
	CHECK(town.travel == travel_settings());
	std::string path = harness::temp_file("covidsim_travel.cvsn");
	auto saved = [&path](const scenario& what)
	{
		CHECK_EQUAL(save_scenario(what, path), "");
		std::ifstream in(path, std::ios::binary);
		return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
	};
	CHECK(saved(town).find("TRVL") == std::string::npos); // so an old town's file is what it was

	const char* const SWITCHES[] = { "travel.leave_in_time", "travel.leave_early_for_work", "travel.walk_with_purpose", "travel.real_speeds" };
	for (std::string name : SWITCHES)
	{
		scenario changed = town;
		CHECK_EQUAL(change_scenario(changed, name, "on"), "");
		CHECK(saved(changed).find("TRVL") != std::string::npos);
		scenario loaded;
		CHECK_EQUAL(load_scenario(loaded, path), "");
		CHECK(loaded == changed);
		CHECK(!(loaded == town));
		CHECK(describe_scenario(loaded).find(name) != std::string::npos);
		CHECK_EQUAL(change_scenario(changed, name, "off"), "");
		CHECK(changed == town);
		CHECK(!change_scenario(changed, name, "perhaps").empty());
	}
	CHECK_EQUAL(change_scenario(town, "travel.pause_every", "6"), "");
	saved(town);
	scenario loaded;
	CHECK_EQUAL(load_scenario(loaded, path), "");
	CHECK_EQUAL(loaded.travel.pause_every, 6u);
	town.travel.pause_every = 1; // they would never move
	CHECK(!check_scenario(town).empty());
	std::filesystem::remove(path);
}

TEST("walking: with purpose, every step goes towards the place, with a pause of one minute in ten")
{
	scenario town = town_from({ "set grid_size 40" }, 20);
	town.travel.walk_with_purpose = true;
	Simulation simulation(options_for(town, 805));
	auto& walker = simulation.agents[0];
	const walking_pace brisk{ true, 10 };
	for (auto [to_x, to_y] : { std::pair{ 35u, 30u }, std::pair{ 35u, 2u }, std::pair{ 2u, 30u }, std::pair{ 2u, 2u }, std::pair{ 16u, 0u } })
	{
		simulation.world->edit_agent_location({ 16, 16 }, *walker);
		walker->set_task_state(Agent::task_state::TRANSIT);
		walker->set_target_location({ to_x, to_y });
		int squares = (int)walking_pace::squares(16, 16, to_x, to_y), left = squares, minutes = 0, pauses = 0, wrong = 0, since = 0, long_gaps = 0;
		while (left > 0 && minutes < 200)
		{
			simulation.walk(0, (uint32_t)minutes++);
			auto [x, y] = walker->get_location();
			int now = (int)walking_pace::squares(x, y, to_x, to_y);
			if (now == left) { pauses++; long_gaps += since > 9 ? 1 : 0; since = 0; }
			else if (now == left - 1) since++;
			else wrong++;
			left = now;
		}
		CHECK_EQUAL(left, 0);
		CHECK_EQUAL(wrong, 0);
		CHECK_EQUAL(long_gaps, 0);
		CHECK_EQUAL(minutes, squares + pauses);
		CHECK(pauses >= (squares - 1) / 9 && pauses <= squares / 9 + 1);
		CHECK(minutes <= brisk.minutes(16, 16, to_x, to_y)); // never longer than they would have reckoned
		CHECK(minutes + 2 >= brisk.minutes(16, 16, to_x, to_y));
	}
}

TEST("walking: people do not all pause in the same minute, and need not pause at all")
{
	scenario town = town_from({ "set grid_size 60" }, 200);
	for (uint32_t every : { 10u, 0u })
	{
		town.travel.walk_with_purpose = true;
		town.travel.pause_every = every;
		Simulation simulation(options_for(town, 806));
		size_t standing = 0;
		for (size_t i = 0; i < 200; i++)
		{
			simulation.world->edit_agent_location({ 5, 5 }, *simulation.agents[i]);
			simulation.agents[i]->set_task_state(Agent::task_state::TRANSIT);
			simulation.agents[i]->set_target_location({ 55, 55 });
		}
		for (size_t i = 0; i < 200; i++)
		{
			simulation.walk(i);
			standing += simulation.agents[i]->get_location() == std::pair{ 5u, 5u } ? 1 : 0;
		}
		CHECK_EQUAL(standing, every == 0 ? 0u : 20u);
	}
}

namespace
{
	// Four stops in a row, this many squares apart, and nobody about.
	scenario one_line(const std::string& type, int apart)
	{
		std::vector<std::string> commands = { "set grid_size 200", "line L " + type };
		for (int i = 0; i < 4; i++)
		{
			std::string at = std::to_string(2 + i * apart) + " 3";
			commands.insert(commands.begin() + 1 + i, "station " + at + " " + type + " staff=0 capacity=50");
			commands.push_back("stop L " + at);
		}
		return town_from(commands, 10);
	}
}

TEST("transport: at real speeds each kind takes about as long as a real one, stops and all")
{
	// How far apart its stops usually are, and how fast it gets along with the time at stops counted, in km an hour.
	struct kind { std::string type; int apart; double slowest, fastest; };
	for (const kind& one : { kind{ "bus", 6, 10, 18 }, kind{ "light-rail", 10, 15, 25 }, kind{ "rapid-transit", 14, 22, 36 }, kind{ "train", 60, 45, 70 } })
	{
		scenario town = one_line(one.type, one.apart);
		town.travel.real_speeds = true;
		Simulation simulation(options_for(town, 807));
		size_t vehicle = simulation.transport.vehicles()[0];
		int left = -1, took = -1;
		for (int minute = 0; minute < 1440 && took < 0; minute++)
		{
			simulation.step();
			int x = (int)simulation.places.at(vehicle).x;
			if (x == 2) left = minute;
			if (x == 2 + 3 * one.apart && left >= 0) took = minute - left + 1; // three stretches, with a minute at the end of each
		}
		double kilometres = 3 * one.apart * town.metres_per_square / 1000.0;
		double speed = took <= 0 ? 0 : kilometres / took * 60;
		std::cout << "    " << one.type << ": " << kilometres << " km in " << took << " minutes, " << speed << " km an hour\n";
		CHECK(speed >= one.slowest && speed <= one.fastest);
	}
}

TEST("transport: at real speeds nobody waits longer than the line promises")
{
	struct kind { std::string type; uint32_t promised; };
	for (const kind& one : { kind{ "bus", 10 }, kind{ "light-rail", 8 }, kind{ "rapid-transit", 5 }, kind{ "train", 30 } })
	{
		scenario town = one_line(one.type, 60);
		town.travel.real_speeds = true;
		Simulation simulation(options_for(town, 808));
		// When a vehicle turns up at the first stop, having been away from it.
		std::map<size_t, bool> was_there;
		int last = -1, longest = 0;
		for (int minute = 0; minute < 1440; minute++)
		{
			simulation.step();
			bool one_came = false;
			for (size_t vehicle : simulation.transport.vehicles())
			{
				bool there = simulation.places.at(vehicle).x == 2;
				one_came = one_came || (there && !was_there[vehicle]);
				was_there[vehicle] = there;
			}
			if (!one_came) continue;
			if (last >= 0) longest = std::max(longest, minute - last);
			last = minute;
		}
		std::cout << "    " << one.type << ": " << simulation.transport.vehicles().size() << " vehicles, never more than " << longest << " minutes apart\n";
		CHECK(longest > 0 && longest <= (int)one.promised);
	}
}
