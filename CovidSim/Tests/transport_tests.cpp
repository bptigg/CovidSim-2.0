#include <map>
#include <set>
#include <sstream>

#include "harness.h"

#include "Editor.h"
#include "EditorCommands.h"
#include "Simulation.h"
#include "Transport.h"

namespace
{
	using B = building_type;
	using T = transport_type;
	using Day = CONSTANTS::DAY_OF_THE_WEEK;

	scenario build(const std::vector<std::string>& commands, uint32_t people)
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
		return town;
	}

	// Homes at one end of a long town, work at the other, and a bus line between them.
	scenario commuter_line(uint32_t people = 100)
	{
		scenario town = build({
			"set grid_size 120",
			"fill house 0 0 9 4",                      // 50 houses by the first stop
			"place work 115 2 staff=200 capacity=200", // a long way off
			"station 5 5 bus staff=4 capacity=200",
			"station 113 4 bus staff=4 capacity=200",
			"line \"The long bus\" bus colour=2e8b57",
			"stop \"The long bus\" 5 5",
			"stop \"The long bus\" 113 4" }, people);
		change_scenario(town, "ages", "0,0,100,0,0");
		change_scenario(town, "behaviour", "timetable"); // just work and home, so journeys are easy to follow
		return town;
	}

	size_t riders(const Simulation& simulation)
	{
		size_t on_board = 0;
		for (size_t place = 0; place < simulation.places.count(); place++)
		{
			if (simulation.places.at(place).vehicle) on_board += simulation.places.at(place).inside.size();
		}
		return on_board;
	}

	size_t find_type(const Simulation& simulation, B type)
	{
		for (size_t i = 0; i < simulation.places.count(); i++)
		{
			if (!simulation.places.at(i).station && !simulation.places.at(i).vehicle && simulation.places.at(i).type == type) return i;
		}
		return 0;
	}
}

TEST("transport: a line gets vehicles that run up and down it")
{
	simulation_options options;
	options.seed = 40;
	options.town = commuter_line();
	Simulation simulation(options);
	CHECK(simulation.transport.vehicles().size() > 0);

	// Watch one vehicle for a few hours: it should visit both ends of the line.
	size_t bus = simulation.transport.vehicles()[0];
	std::set<std::pair<unsigned int, unsigned int>> seen;
	for (int minute = 0; minute < 8 * 60; minute++)
	{
		simulation.step();
		seen.insert({ simulation.places.at(bus).x, simulation.places.at(bus).y });
	}
	CHECK(seen.size() > 20); // it moved along the line rather than sitting still
	bool at_first_stop = false, at_last_stop = false;
	for (auto [x, y] : seen)
	{
		if (x == 5 && y == 5) at_first_stop = true;
		if (x == 113 && y == 4) at_last_stop = true;
	}
	CHECK(at_first_stop);
	CHECK(at_last_stop);
}

TEST("transport: people take the bus to work when walking would take all day")
{
	simulation_options options;
	options.seed = 41;
	options.town = commuter_line();
	Simulation simulation(options);

	size_t most_on_board = 0, at_work_by_noon = 0;
	for (int minute = 0; minute < 1440; minute++)
	{
		int now = simulation.minute_of_day();
		simulation.step();
		most_on_board = std::max(most_on_board, riders(simulation));
		if (now == 12 * 60) at_work_by_noon = simulation.places.at(find_type(simulation, B::GENERIC_WORK)).inside.size();
	}
	std::cout << "    " << most_on_board << " on board at once, " << at_work_by_noon << " at work by noon\n";
	CHECK(most_on_board > 5);
	// Walking 110 squares takes nearly two hours; by bus they are there in good time.
	CHECK(at_work_by_noon > 50);
}

TEST("transport: nobody squeezes onto a full bus")
{
	scenario town = build({
		"set grid_size 60",
		"fill house 0 0 9 9 large",                  // 100 houses, eight each
		"place work 55 2 staff=600 capacity=600",
		"station 5 5 bus staff=2 capacity=400",
		"station 53 4 bus staff=2 capacity=400",
		"line Packed bus colour=2e8b57",
		"stop Packed 5 5",
		"stop Packed 53 4" }, 600);
	change_scenario(town, "ages", "0,0,100,0,0");
	change_scenario(town, "behaviour", "timetable");
	simulation_options options;
	options.seed = 42;
	options.town = town;
	Simulation simulation(options);
	size_t over = 0;
	for (int minute = 0; minute < 2 * 1440; minute++)
	{
		simulation.step();
		for (size_t place = 0; place < simulation.places.count(); place++)
		{
			if (simulation.places.at(place).inside.size() > simulation.places.at(place).capacity) over++;
		}
	}
	CHECK_EQUAL(over, 0u);
}

TEST("transport: a journey that needs two lines still works")
{
	scenario town = build({
		"set grid_size 150",
		"fill house 0 0 9 4",
		"place work 145 2 staff=200 capacity=200",
		"station 5 5 bus staff=4 capacity=200",
		"station 70 5 bus,train staff=4 capacity=200", // where the two meet
		"station 143 4 train staff=4 capacity=200",
		"line Feeder bus colour=2e8b57",
		"stop Feeder 5 5",
		"stop Feeder 70 5",
		"line Express train colour=333333",
		"stop Express 70 5",
		"stop Express 143 4" }, 100);
	change_scenario(town, "ages", "0,0,100,0,0");
	change_scenario(town, "behaviour", "timetable");
	simulation_options options;
	options.seed = 43;
	options.town = town;
	Simulation simulation(options);

	size_t at_work = 0;
	for (int minute = 0; minute < 1440; minute++)
	{
		int now = simulation.minute_of_day();
		simulation.step();
		if (now == 13 * 60) at_work = simulation.places.at(find_type(simulation, B::GENERIC_WORK)).inside.size();
	}
	std::cout << "    " << at_work << " of about 100 got to work across two lines\n";
	CHECK(at_work > 40);
}

TEST("transport: a line going the wrong way is left alone")
{
	// The bus runs away from the workplace, so walking is quicker. The stops are left unstaffed, because anyone
	// working at the far stop would quite rightly catch the bus to get there.
	scenario town = build({
		"set grid_size 60",
		"fill house 0 0 9 4",
		"place work 20 2 staff=200 capacity=200",
		"station 5 5 bus staff=0 capacity=200",
		"station 5 55 bus staff=0 capacity=200",
		"line Wrongway bus colour=2e8b57",
		"stop Wrongway 5 5",
		"stop Wrongway 5 55" }, 60);
	change_scenario(town, "ages", "0,0,100,0,0");
	change_scenario(town, "behaviour", "timetable");
	simulation_options options;
	options.seed = 44;
	options.town = town;
	Simulation simulation(options);
	size_t ever_on_board = 0;
	for (int minute = 0; minute < 1440; minute++)
	{
		simulation.step();
		ever_on_board += riders(simulation);
	}
	CHECK_EQUAL(ever_on_board, 0u);
}

TEST("transport: the disease spreads on a crowded bus")
{
	scenario town = build({
		"set grid_size 120",
		"fill house 0 0 9 4",
		"place work 115 2 staff=200 capacity=200",
		"station 5 5 bus staff=4 capacity=200",
		"station 113 4 bus staff=4 capacity=200",
		"line \"The long bus\" bus colour=2e8b57",
		"stop \"The long bus\" 5 5",
		"stop \"The long bus\" 113 4" }, 100);
	change_scenario(town, "ages", "0,0,100,0,0");
	change_scenario(town, "behaviour", "timetable");
	simulation_options options;
	options.seed = 45;
	options.town = town;
	options.town.disease.infection_chance = 0.01; // a very catching disease, so one ride is enough to show it
	Simulation simulation(options);

	size_t caught_on_board = 0;
	for (int minute = 0; minute < 3 * 1440; minute++)
	{
		unsigned int before = simulation.infection->num_sucept();
		size_t riding = riders(simulation);
		simulation.step();
		if (riding > 1 && simulation.infection->num_sucept() < before) caught_on_board++;
	}
	std::cout << "    " << caught_on_board << " minutes in which someone caught it while buses were running\n";
	CHECK(caught_on_board > 0);
}

TEST("transport: a town with no stations runs exactly as before")
{
	simulation_options options;
	options.seed = 46;
	options.town = scenario();
	Simulation simulation(options);
	CHECK_EQUAL(simulation.transport.vehicles().size(), 0u);
	for (int minute = 0; minute < 3 * 1440; minute++) simulation.step();
	CHECK(simulation.infection->num_sucept() < 200u); // the outbreak still gets going outdoors
}

TEST("transport: getting off a bus leaves the town's own lists straight")
{
	// A busy town where people are forever getting on and off, to be sure that nobody is left on two squares at once
	// or dropped from the lists altogether.
	scenario town = build({
		"set grid_size 40",
		"fill house 0 0 9 9",
		"place work 35 35 staff=300 capacity=300",
		"place supermarket 20 35 staff=10 capacity=200 hours=08:00-20:00",
		"station 5 10 bus staff=2 capacity=200",
		"station 33 33 bus staff=2 capacity=200",
		"station 20 33 bus staff=2 capacity=200",
		"line Round bus colour=2e8b57 loop",
		"stop Round 5 10",
		"stop Round 20 33",
		"stop Round 33 33" }, 400);
	simulation_options options;
	options.seed = 47;
	options.town = town;
	Simulation simulation(options);

	size_t wrong = 0;
	for (int minute = 0; minute < 3 * 1440; minute++)
	{
		simulation.step();
		if (minute % 61 != 0) continue;
		// Everyone stands on a square, whether or not they are indoors, so the town should always count the whole
		// population exactly once: more means somebody is on two squares, fewer means somebody has been dropped.
		size_t inside = 0;
		for (size_t place = 0; place < simulation.places.count(); place++) inside += simulation.places.at(place).inside.size();
		if (simulation.world->count_out_and_about(500) != 400 || inside > 400) wrong++;
	}
	CHECK_EQUAL(wrong, 0u);
}

namespace
{
	// Shuts 60 people in a bus stop made to hold so many, five of them ill, and counts who has caught it after an hour. Nobody
	// moves and the draws are the same every time, so whatever difference there is comes from the stop itself.
	unsigned int caught_waiting(uint32_t stop_holds)
	{
		scenario town = build({ "fill house 0 0 9 9", "station 5 15 bus staff=0 capacity=" + std::to_string(stop_holds) }, 60);
		change_scenario(town, "ages", "0,0,100,0,0");
		simulation_options options;
		options.seed = 48;
		options.town = town;
		options.town.disease.infection_chance = 0.0004;
		Simulation simulation(options);
		size_t stop = town.buildings.size();
		for (auto& agent : simulation.agents) CHECK(simulation.places.enter(stop, *agent, false));
		simulation.infection->start_them_off({ simulation.agents.begin(), simulation.agents.begin() + 5 });
		unsigned int before = simulation.infection->num_sucept();
		rng::set_seed(48);
		for (int minute = 0; minute < 60; minute++) simulation.infection->run_infection(Infection::infection_type::INDOORS);
		std::cout << "    holds " << stop_holds << ": shared air " << simulation.places.at(stop).shared_air << ", caught by "
			<< before - simulation.infection->num_sucept() << "\n";
		return before - simulation.infection->num_sucept();
	}
}

TEST("transport: letting more people into a station does not make it a bigger room")
{
	unsigned int usual = caught_waiting(100); // what a bus stop holds unless told otherwise
	CHECK_EQUAL(caught_waiting(60), usual);
	CHECK_EQUAL(caught_waiting(1000), usual);
}

TEST("transport: letting more people onto a vehicle does not make it a bigger one, but a train is bigger than a bus")
{
	Places places;
	const Places::building bus = places.at(places.add_vehicle(T::BUS, 100));
	const Places::building packed = places.at(places.add_vehicle(T::BUS, 300));
	const Places::building train = places.at(places.add_vehicle(T::TRAIN, 100));
	CHECK_EQUAL(packed.capacity, 300u);
	CHECK_EQUAL(packed.shared_air, bus.shared_air);
	CHECK_EQUAL(packed.built_for, bus.built_for);
	CHECK(train.shared_air < bus.shared_air);
}
