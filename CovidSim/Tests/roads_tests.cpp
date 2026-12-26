#include <random>
#include <sstream>

#include "harness.h"

#include "EditorCommands.h"
#include "Roads.h"
#include "Scenario.h"

// Roads as they are drawn, saved and listed. How people get about on them is in routes_tests.cpp.

using harness::temp_file;

namespace
{
	std::string all(scenario_editor& editor, const std::vector<std::string>& commands)
	{
		std::ostringstream out;
		for (auto& command : commands)
		{
			std::string problem = run_command(editor, command, out);
			if (!problem.empty()) return command + ": " + problem;
		}
		return out.str();
	}

	bool contains(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

	bool rebuilds(const scenario& town)
	{
		scenario_editor copy;
		copy.start(scenario());
		std::istringstream script(write_script(town));
		std::ostringstream out;
		for (std::string line; std::getline(script, line);) CHECK_EQUAL(run_command(copy, line, out), "");
		return copy.town() == town;
	}

	// Two streets that cross and a path off one of them, with a house, a pub and a bus stop.
	scenario_editor crossroads()
	{
		scenario_editor editor;
		editor.start(scenario());
		CHECK_EQUAL(all(editor, { "place house 2 6", "place pub 12 9", "station 0 5 bus",
			"road \"High Street\" road 0 5 20 5", "road \"Mill Lane\" street 10 0 10 12 14 12", "road Cut footpath 4 5 4 9" }), "");
		return editor;
	}
}

TEST("roads: they are laid by typing, and join where they cross or touch")
{
	scenario_editor editor = crossroads();
	auto& roads = editor.town().roads;
	CHECK_EQUAL(roads.size(), 3u);
	if (roads.size() != 3) return;
	CHECK(roads[0].points == (std::vector<road_point>{ { 0, 5 }, { 4, 5 }, { 10, 5 }, { 20, 5 } }));
	CHECK(roads[1].points == (std::vector<road_point>{ { 10, 0 }, { 10, 5 }, { 10, 12 }, { 14, 12 } }));
	CHECK(roads[0].type == road_type::ROAD && roads[0].on_foot && roads[0].by_car && roads[0].by_bus);
	CHECK(roads[2].type == road_type::FOOTPATH && roads[2].on_foot && !roads[2].by_car && !roads[2].by_bus);
	CHECK_EQUAL(roads[1].speed, 30.0);
}

TEST("roads: who may use one, and how fast, can be chosen")
{
	scenario_editor editor;
	editor.start(scenario());
	CHECK_EQUAL(all(editor, { "road Busway road 0 5 20 5 for=bus speed=12.5", "road Precinct street 0 9 9 9 for=foot,bus" }), "");
	if (editor.town().roads.size() != 2) { CHECK(false); return; }
	const scenario_road& busway = editor.town().roads[0];
	CHECK(!busway.on_foot && !busway.by_car && busway.by_bus);
	CHECK_EQUAL(busway.speed, 12.5);
	CHECK(!editor.town().roads[1].by_car);
	CHECK(rebuilds(editor.town()));
}

TEST("roads: ones along the same line join at each other's ends")
{
	scenario_editor editor;
	editor.start(scenario());
	CHECK_EQUAL(all(editor, { "road A street 0 5 10 5", "road B street 15 5 6 5" }), "");
	if (editor.town().roads.size() != 2) { CHECK(false); return; }
	CHECK(editor.town().roads[0].points == (std::vector<road_point>{ { 0, 5 }, { 6, 5 }, { 10, 5 } }));
	CHECK(editor.town().roads[1].points == (std::vector<road_point>{ { 15, 5 }, { 10, 5 }, { 6, 5 } }));
}

TEST("roads: mistakes are explained and change nothing")
{
	scenario_editor editor = crossroads();
	scenario before = editor.town();
	std::ostringstream out;
	for (std::string mistake : { "road", "road X", "road X street", "road X street 1 1", "road X street 1 1 5", "road X street 1 1 5 5", "road X street 1 1 1 1",
		"road X lane 1 1 5 1", "road X street 1 1 40 1", "road \"High Street\" street 1 1 5 1", "road \"\" street 1 1 5 1", "road X street 1 1 5 1 for=horse",
		"road X street 1 1 5 1 for=", "road X street 1 1 5 1 speed=-3", "road X street 1 1 5 1 speed=fast", "road X street 1 1 5 1 lanes=2", "road X street 1 1 5 1 speed=nan",
		"remove-road Nowhere", "door 30 30 4 5", "door 2 6 2 7", "door 2 6", "remove-door 2 6", "roads now" })
	{
		if (run_command(editor, mistake, out).empty()) CHECK_EQUAL(mistake, "refused");
	}
	CHECK(editor.town() == before);
	CHECK(contains(run_command(editor, "road X street 1 1 5 4", out), "across or up")); // slanting
}

TEST("roads: they are listed and removed")
{
	scenario_editor editor = crossroads();
	std::string list = all(editor, { "roads" });
	CHECK(contains(list, "High Street (road, for foot,car,bus, up to 50 km/h)\n  0 5, 4 5, 10 5, 20 5\n"));
	CHECK(contains(list, "Cut (footpath, for foot)\n"));
	CHECK(contains(all(editor, { "show" }), "3 roads"));
	CHECK_EQUAL(all(editor, { "remove-road \"Mill Lane\"" }), "");
	CHECK_EQUAL(editor.town().roads.size(), 2u);
	CHECK(rebuilds(editor.town()));
	CHECK_EQUAL(all(editor, { "undo" }), "");
	CHECK_EQUAL(editor.town().roads.size(), 3u);
}

TEST("roads: every building has a door on the nearest one, unless another is chosen")
{
	scenario_editor editor = crossroads();
	std::string doors = all(editor, { "doors" });
	CHECK(contains(doors, "house 2 6 opens onto High Street at 2 5\n"));
	CHECK(contains(doors, "pub 12 9 opens onto Mill Lane at 10 9\n"));
	CHECK(contains(doors, "station 0 5 opens onto High Street at 0 5\n"));

	CHECK_EQUAL(all(editor, { "door 2 6 4 6" }), "");
	CHECK_EQUAL(editor.town().doors.size(), 1u);
	CHECK(contains(all(editor, { "doors" }), "house 2 6 opens onto Cut at 4 6 (chosen)\n"));
	CHECK(contains(all(editor, { "look 2 6" }), "opens onto Cut at 4 6"));
	CHECK(rebuilds(editor.town()));

	scenario chosen = editor.town();
	CHECK_EQUAL(all(editor, { "remove-road Cut" }), ""); // and the door on it with it
	CHECK(editor.town().doors.empty());
	editor.start(chosen);
	CHECK_EQUAL(all(editor, { "clear 2 6" }), "");
	CHECK(editor.town().doors.empty());
	editor.start(chosen);
	CHECK_EQUAL(all(editor, { "remove-door 2 6" }), "");
	CHECK(contains(all(editor, { "doors" }), "house 2 6 opens onto High Street at 2 5\n"));
}

TEST("roads: they are saved and loaded with their doors, and a file without them is as it was")
{
	scenario_editor editor = crossroads();
	all(editor, { "door 2 6 4 6", "road Busway road 0 20 20 20 for=bus speed=12.5" });
	std::string file = temp_file("covidsim_roads.cvsn"), plain = temp_file("covidsim_no_roads.cvsn");
	CHECK_EQUAL(save_scenario(editor.town(), file), "");
	scenario loaded;
	CHECK_EQUAL(load_scenario(loaded, file), "");
	CHECK_EQUAL(loaded.roads.size(), 4u);
	CHECK_EQUAL(loaded.doors.size(), 1u);
	CHECK(loaded == editor.town());

	CHECK_EQUAL(save_scenario(scenario(), plain), "");
	std::ifstream in(plain, std::ios::binary);
	std::string bytes{ std::istreambuf_iterator<char>(in), {} };
	CHECK(!contains(bytes, "ROAD"));
	CHECK(!contains(bytes, "DOOR"));
	in.close();
	std::filesystem::remove(file);
	std::filesystem::remove(plain);
}

TEST("roads: the map shows them, under everything else")
{
	scenario_editor editor;
	editor.start(scenario());
	CHECK_EQUAL(all(editor, { "road A street 0 1 5 1", "road B footpath 3 0 3 3", "place pub 1 1" }), "");
	CHECK_EQUAL(draw_map(editor.town(), { 0, 0, 5, 3 }),
		"3 ...,..\n"
		"2 ...,..\n"
		"1 =b====\n"
		"0 ...,..\n"
		"  0    5\n");
}

TEST("roads: random laying and lifting never breaks a town, its undo or its script")
{
	std::mt19937 random(2);
	auto pick = [&](int limit) { return (uint32_t)(random() % limit); };
	scenario_editor editor;
	editor.start(scenario());
	editor.set("grid_size", "12");
	std::ostringstream out;
	int worked = 0;
	size_t most_roads = 0, most_doors = 0;
	for (int i = 0; i < 3000; i++)
	{
		std::string a = std::to_string(pick(12)), b = std::to_string(pick(12)), c = std::to_string(pick(12)), d = std::to_string(pick(12)), name = std::to_string(pick(8));
		std::vector<std::string> commands = { "road " + name + " street " + a + " " + b + " " + c + " " + b + " " + c + " " + d,
			"road " + name + " footpath " + a + " " + b + " " + a + " " + d, "remove-road " + name, "place house " + a + " " + b, "clear " + a + " " + b,
			"door " + a + " " + b + " " + c + " " + d, "remove-door " + a + " " + b, "undo", "redo" };
		scenario before = editor.town();
		if (run_command(editor, commands[pick((int)commands.size())], out).empty()) worked++;
		else CHECK(editor.town() == before);
		CHECK_EQUAL(check_scenario(editor.town()), "");
		most_roads = std::max(most_roads, editor.town().roads.size());
		most_doors = std::max(most_doors, editor.town().doors.size());
		if (i % 50 == 0)
		{
			CHECK(rebuilds(editor.town()));
			scenario joined = editor.town();
			join_roads(joined);
			CHECK(joined == editor.town()); // already joined wherever they meet
		}
	}
	CHECK(worked > 500);
	CHECK(most_roads > 4);
	CHECK(most_doors > 1);
}
