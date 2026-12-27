#include <algorithm>
#include <cmath>
#include <map>
#include <random>
#include <set>
#include <sstream>

#include "harness.h"

#include "EditorCommands.h"
#include "Roads.h"
#include "Routes.h"
#include "Simulation.h"

// Roads that are slower than usual for a while, and who asked for that or for a road to be closed.

namespace
{
	scenario_road road(const std::string& name, std::vector<road_point> points, double speed = 0)
	{
		scenario_road one;
		one.name = name;
		one.points = points;
		one.speed = speed;
		return one;
	}

	std::string run(scenario_editor& editor, const std::string& command, std::string* said = nullptr)
	{
		std::ostringstream out;
		std::string problem = run_command(editor, command, out);
		if (said) *said = out.str();
		return problem;
	}

	bool contains(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

	scenario_slowdown slow(const std::string& name, double speed, uint32_t starts, uint32_t ends)
	{
		return { name, speed, starts, ends, slowed_part::WHOLE_ROAD, {}, {} };
	}
	scenario_slowdown slow(const std::string& name, double speed, uint32_t starts, uint32_t ends, road_point from, road_point to, slowed_part part = slowed_part::ONE_WAY)
	{
		return { name, speed, starts, ends, part, from, to };
	}

	// Two roads that cross, at 5 5.
	scenario_editor crossroads()
	{
		scenario_editor editor;
		editor.start(scenario());
		CHECK_EQUAL(run(editor, "road \"High Street\" road 0 5 20 5"), "");
		CHECK_EQUAL(run(editor, "road Lane street 5 0 5 20"), "");
		return editor;
	}
}

TEST("slowdowns: they are planned by typing, listed, saved, undone and written as commands")
{
	scenario_editor editor = crossroads();
	std::string said;
	CHECK_EQUAL(run(editor, "slowdowns", &said), "");
	CHECK(contains(said, "No road is slowed"));
	CHECK_EQUAL(run(editor, "slow-road \"High Street\" 0.5 3 17:30 3 18:30 0 5 5 5"), "");
	CHECK_EQUAL(run(editor, "slow-road Lane 0.25 1 08:00 2 24:00"), "");
	CHECK_EQUAL(run(editor, "slow-road \"High Street\" 1 2 00:00 4 00:00 20 5 0 5 both"), "");
	CHECK(editor.town().slowdowns == (std::vector<scenario_slowdown>{ slow("Lane", 0.25, 480, 2880),
		slow("High Street", 1, 1440, 3 * 1440, { 20, 5 }, { 0, 5 }, slowed_part::BOTH_WAYS), slow("High Street", 0.5, 2880 + 1050, 2880 + 1110, { 0, 5 }, { 5, 5 }) }));
	run(editor, "slowdowns", &said);
	CHECK_EQUAL(said, "1. Day 1 08:00 to day 3 00:00: Lane goes at 0.25 of its usual speed, all along it\n"
		"2. Day 2 00:00 to day 4 00:00: High Street goes at 1 of its usual speed, between 20 5 and 0 5\n"
		"3. Day 3 17:30 to day 3 18:30: High Street goes at 0.5 of its usual speed, from 0 5 to 5 5 only\n");
	run(editor, "show", &said);
	CHECK(contains(said, "3 slowdowns"));
	run(editor, "changes", &said);
	CHECK(contains(said, "slowdowns")); // which are listed apart

	scenario before = editor.town();
	std::string file = harness::temp_file("slowdowns.cvsn");
	CHECK_EQUAL(save_scenario(before, file), "");
	scenario loaded;
	CHECK_EQUAL(load_scenario(loaded, file), "");
	CHECK(loaded == before);

	scenario_editor copy;
	copy.start(scenario());
	std::istringstream script(write_script(before));
	for (std::string line; std::getline(script, line);) CHECK_EQUAL(run(copy, line), "");
	CHECK(copy.town() == before);

	CHECK_EQUAL(run(editor, "remove-slowdown 2"), "");
	CHECK_EQUAL(editor.town().slowdowns.size(), 2u);
	CHECK_EQUAL(run(editor, "undo"), "");
	CHECK(editor.town() == before);
}

TEST("slowdowns: mistakes are explained and change nothing")
{
	scenario_editor editor = crossroads();
	CHECK_EQUAL(run(editor, "road Path footpath 0 9 9 9"), "");
	CHECK_EQUAL(run(editor, "slow-road Lane 0.5 1 08:00 1 09:00"), "");
	scenario before = editor.town();
	for (std::string mistake : { "slow-road", "slow-road Lane", "slow-road Lane 0.5", "slow-road Lane 0.5 1 08:00", "slow-road Lane 0.5 1 08:00 1 08:00", "slow-road Lane 0.5 2 08:00 1 09:00",
		"slow-road Lane 0 1 08:00 1 09:00", "slow-road Lane 1.5 1 08:00 1 09:00", "slow-road Lane -1 1 08:00 1 09:00", "slow-road Lane half 1 08:00 1 09:00", "slow-road Lane nan 1 08:00 1 09:00",
		"slow-road Nowhere 0.5 1 08:00 1 09:00", "slow-road Lane 0.5 0 08:00 1 09:00", "slow-road Lane 0.5 1 08:00 1 09:00 5 0", "slow-road Lane 0.5 1 08:00 1 09:00 5 0 5 0",
		"slow-road Lane 0.5 1 08:00 1 09:00 5 0 5 7", "slow-road Lane 0.5 1 08:00 1 09:00 5 0 0 5", "slow-road Lane 0.5 1 08:00 1 09:00 5 0 5 5 twice", "slow-road Lane 0.5 1 08:00 1 09:00 both",
		"slow-road Path 0.5 1 08:00 1 09:00", "remove-slowdown 0", "remove-slowdown 2", "slowdowns now" })
	{
		std::string problem = run(editor, mistake);
		if (problem.empty() || contains(problem, "no command")) CHECK_EQUAL(mistake, "refused with a reason");
	}
	CHECK(editor.town() == before);
	CHECK(contains(run(editor, "slow-road Lane 0.5 1 08:00 1 09:00 5 0 5 7"), "junction")); // so that somebody knows to add one
}

TEST("slowdowns: they follow their road when it is renamed, moved or taken away")
{
	scenario_editor editor = crossroads();
	CHECK_EQUAL(run(editor, "slow-road \"High Street\" 0.5 1 08:00 1 09:00"), "");
	CHECK_EQUAL(run(editor, "slow-road \"High Street\" 0.4 1 09:00 1 10:00 5 5 20 5"), "");
	CHECK_EQUAL(run(editor, "slow-road Lane 0.3 1 10:00 1 11:00 5 0 5 5"), "");
	scenario before = editor.town();
	CHECK_EQUAL(run(editor, "change-road \"High Street\" name=Broadway speed=30"), "");
	CHECK_EQUAL(editor.town().slowdowns.size(), 3u);
	CHECK_EQUAL(editor.town().slowdowns[0].road, "Broadway");
	CHECK_EQUAL(editor.town().slowdowns[1].road, "Broadway");
	run(editor, "undo");

	CHECK_EQUAL(run(editor, "move-junction 5 5 8 5"), "");
	CHECK_EQUAL(editor.town().slowdowns.size(), 3u);
	CHECK(editor.town().slowdowns[1].from == (road_point{ 8, 5 }));
	CHECK(editor.town().slowdowns[2].to == (road_point{ 8, 5 }));
	run(editor, "undo");

	// a junction that one begins at cannot go
	CHECK_EQUAL(run(editor, "add-junction Lane 5 12"), "");
	CHECK_EQUAL(run(editor, "slow-road Lane 0.3 1 10:00 1 11:00 5 12 5 5"), "");
	CHECK(contains(run(editor, "remove-junction 5 12"), "slow"));
	run(editor, "undo");
	run(editor, "undo");

	// laid elsewhere, the crossing is still there but its far end is not
	CHECK_EQUAL(run(editor, "change-road \"High Street\" 0 5 15 5"), "");
	CHECK_EQUAL(editor.town().slowdowns.size(), 2u);
	CHECK_EQUAL(editor.town().slowdowns[1].road, "Lane");
	run(editor, "undo");

	CHECK_EQUAL(run(editor, "remove-road \"High Street\""), "");
	CHECK_EQUAL(editor.town().slowdowns.size(), 1u);
	run(editor, "undo");
	CHECK(editor.town() == before);
}

TEST("slowdowns: the part of a road from one junction to another is the shorter way between them")
{
	uint32_t begins = 0, ends = 0;
	scenario_road straight = road("Straight", { { 2, 3 }, { 6, 3 }, { 6, 10 } });
	CHECK(part_of_road(straight, { 6, 3 }, { 6, 10 }, begins, ends));
	CHECK(begins == 4 && ends == 11);
	CHECK(part_of_road(straight, { 6, 10 }, { 2, 3 }, begins, ends));
	CHECK(begins == 11 && ends == 0);
	CHECK(!part_of_road(straight, { 5, 3 }, { 6, 10 }, begins, ends)); // it passes there, but nothing joins it
	CHECK(!part_of_road(straight, { 6, 3 }, { 6, 3 }, begins, ends));
	// a road that comes back to where it began
	scenario_road ring = road("Ring", { { 0, 0 }, { 10, 0 }, { 10, 10 }, { 0, 10 }, { 0, 0 } });
	CHECK(part_of_road(ring, { 0, 10 }, { 0, 0 }, begins, ends));
	CHECK(begins == 30 && ends == 40);
	CHECK(part_of_road(ring, { 0, 0 }, { 10, 0 }, begins, ends));
	CHECK(begins == 0 && ends == 10);
}
