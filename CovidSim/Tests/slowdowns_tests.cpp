#include <algorithm>
#include <cmath>
#include <map>
#include <random>
#include <set>
#include <sstream>

#include "harness.h"

#include "EditorCommands.h"
#include "RoadOrders.h"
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

TEST("slowdowns: a road stays closed until everyone who closed it has opened it again")
{
	scenario town;
	town.roads = { road("A", { { 0, 0 }, { 9, 0 } }), road("B", { { 0, 0 }, { 0, 9 } }) };
	town.changes = { { change_type::ROAD_CLOSES, 10, "A" }, { change_type::ROAD_REOPENS, 20, "A" } };
	RoadOrders orders(town);
	CHECK(!orders.pass_to(0).closures);
	CHECK(orders.closed() == (std::vector<bool>{ false, false }));
	CHECK(orders.pass_to(10).closures);
	CHECK(orders.closed() == (std::vector<bool>{ true, false }));
	CHECK(orders.closed_by(0, road_owner::SCENARIO) && !orders.closed_by(0, road_owner::GOVERNMENT));

	orders.close(0, road_owner::GOVERNMENT);
	orders.close(0, road_owner::GOVERNMENT); // saying it twice is no more than saying it once
	CHECK(!orders.pass_to(11).closures);     // it was closed already
	CHECK(!orders.pass_to(20).closures);     // the scenario opens it, and the government does not
	CHECK(orders.closed()[0]);
	CHECK(!orders.closed_by(0, road_owner::SCENARIO) && orders.closed_by(0, road_owner::GOVERNMENT));
	orders.reopen(0, road_owner::DIRECTOR);  // who never closed it
	CHECK(!orders.pass_to(21).closures);
	CHECK(orders.closed()[0]);
	orders.reopen(0, road_owner::GOVERNMENT);
	CHECK(orders.pass_to(22).closures);
	CHECK(orders.closed() == (std::vector<bool>{ false, false }));
}

TEST("slowdowns: each has a start, an end and an owner, and ending one leaves the others")
{
	scenario town;
	town.roads = { road("A", { { 0, 0 }, { 4, 0 }, { 9, 0 } }), road("B", { { 0, 0 }, { 0, 9 } }) };
	town.slowdowns = { slow("A", 0.5, 10, 30), slow("B", 0.2, 30, 40, { 0, 9 }, { 0, 0 }) };
	RoadOrders orders(town);
	CHECK(!orders.pass_to(9).slowdowns);
	CHECK(orders.slower().empty());
	CHECK(orders.pass_to(10).slowdowns);
	CHECK(orders.slower() == (std::vector<slower_part>{ { 0, 0, 9, 0.5 }, { 0, 9, 0, 0.5 } }));
	CHECK(!orders.pass_to(11).slowdowns);

	uint32_t works = orders.slow(slow("A", 0.3, 5, 25, { 0, 0 }, { 4, 0 }), road_owner::GOVERNMENT), lorry = orders.slow(slow("A", 0.8, 15, 100, { 4, 0 }, { 0, 0 }, slowed_part::BOTH_WAYS), road_owner::DIRECTOR);
	CHECK(works != 0 && lorry != 0 && works != lorry);
	CHECK(orders.pass_to(12).slowdowns);
	CHECK_EQUAL(orders.slower().size(), 3u);
	CHECK(orders.pass_to(15).slowdowns);
	CHECK_EQUAL(orders.slower().size(), 5u);
	CHECK(!orders.lift(works, road_owner::DIRECTOR)); // it is not theirs to lift
	CHECK(!orders.lift(99, road_owner::DIRECTOR));
	CHECK(!orders.pass_to(16).slowdowns);
	CHECK(orders.pass_to(25).slowdowns);              // it ends by itself, and the others go on
	CHECK_EQUAL(orders.slower().size(), 4u);
	CHECK(!orders.lift(works, road_owner::GOVERNMENT)); // over already
	CHECK(orders.pass_to(30).slowdowns);
	CHECK_EQUAL(orders.slower().size(), 3u);
	CHECK(orders.lift(lorry, road_owner::DIRECTOR));
	CHECK(orders.pass_to(31).slowdowns);
	CHECK(orders.slower() == (std::vector<slower_part>{ { 1, 9, 0, 0.2 } }));
	CHECK(orders.pass_to(40).slowdowns);
	CHECK(orders.slower().empty() && orders.slowdowns().empty());

	CHECK_EQUAL(orders.slow(slow("C", 0.5, 50, 60), road_owner::DIRECTOR), 0u);
	CHECK_EQUAL(orders.slow(slow("A", 0.5, 50, 50), road_owner::DIRECTOR), 0u);
	CHECK_EQUAL(orders.slow(slow("A", 0, 50, 60), road_owner::DIRECTOR), 0u);
	CHECK_EQUAL(orders.slow(slow("A", 0.5, 50, 60, { 1, 0 }, { 9, 0 }), road_owner::DIRECTOR), 0u);
}

namespace
{
	// Cars do four squares a minute, and buses three and a third.
	scenario town_with(std::vector<scenario_road> roads)
	{
		scenario town;
		town.metres_per_square = 100;
		town.cars.speed = 24;
		town.cars.owned = 0.5;
		town.travel.real_speeds = true;
		town.lines = { { "A bus", transport_type::BUS } };
		town.roads = roads;
		return town;
	}
}

TEST("slowdowns: cars and buses take longer, one way or both, and people on foot and trains do not")
{
	Routes routes(town_with({ road("Street", { { 0, 0 }, { 20, 0 } }) }));
	std::shared_ptr<const road_network> on_foot = routes.roads_for(road_user::FOOT);
	uint32_t train = routes.ride_minutes(transport_type::TRAIN, 0, 0, 20, 0);
	CHECK_EQUAL(routes.drive_minutes(0, 0, 20, 0), 5u);
	CHECK_EQUAL(routes.ride_minutes(transport_type::BUS, 0, 0, 20, 0), 6u);
	CHECK(routes.slow_roads({ { 0, 0, 20, 0.5 } }));
	CHECK_EQUAL(routes.drive_minutes(0, 0, 20, 0), 10u);
	CHECK_EQUAL(routes.drive_minutes(20, 0, 0, 0), 5u);
	CHECK_EQUAL(routes.drive_minutes(4, 0, 12, 0), 4u); // and between places along it
	CHECK_EQUAL(routes.drive_minutes(12, 0, 4, 0), 2u);
	CHECK_EQUAL(routes.ride_minutes(transport_type::BUS, 0, 0, 20, 0), 12u);
	CHECK_EQUAL(routes.ride_minutes(transport_type::BUS, 20, 0, 0, 0), 6u);
	CHECK_EQUAL(routes.ride_minutes(transport_type::TRAIN, 0, 0, 20, 0), train);
	CHECK_EQUAL(routes.how_far(0, 0, 20, 0), 20.0);
	CHECK(routes.roads_for(road_user::FOOT) == on_foot); // so that nothing they have worked out is lost
	CHECK(routes.slow_roads({ { 0, 0, 20, 0.5 }, { 0, 20, 0, 0.25 } }));
	CHECK_EQUAL(routes.drive_minutes(20, 0, 0, 0), 20u);
	CHECK(routes.slow_roads({}));
	CHECK_EQUAL(routes.drive_minutes(0, 0, 20, 0), 5u);
	CHECK_EQUAL(routes.drive_minutes(20, 0, 0, 0), 5u);
	CHECK(!routes.slow_roads({}));
}

TEST("slowdowns: the lowest counts, never one on top of another")
{
	Routes routes(town_with({ road("Street", { { 0, 0 }, { 8, 0 }, { 16, 0 } }) }));
	CHECK(routes.slow_roads({ { 0, 0, 16, 0.5 }, { 0, 0, 8, 0.25 }, { 0, 0, 16, 0.8 } }));
	CHECK_EQUAL(routes.drive_minutes(0, 0, 8, 0), 8u);
	CHECK_EQUAL(routes.drive_minutes(8, 0, 16, 0), 4u);
	CHECK(!routes.slow_roads({ { 0, 0, 16, 0.5 }, { 0, 0, 8, 0.25 } })); // the third made no difference
	CHECK(!routes.slow_roads({ { 0, 0, 8, 0.25 }, { 0, 0, 16, 0.5 } }));
	CHECK(routes.slow_roads({ { 0, 0, 16, 0.5 } }));
	CHECK_EQUAL(routes.drive_minutes(0, 0, 8, 0), 4u);
	CHECK(routes.slow_roads({ { 0, 0, 16, 1 } })); // a share of one is no slowdown
	CHECK_EQUAL(routes.drive_minutes(0, 0, 16, 0), 4u);
}

TEST("slowdowns: a speed limit is slowed as well, and where two roads run together the quicker one counts")
{
	// at half the speed of a car, which is four squares a minute
	Routes routes(town_with({ road("Limited", { { 0, 0 }, { 8, 0 } }, 12), road("Other", { { 0, 4 }, { 8, 4 } }), road("Beside", { { 0, 4 }, { 8, 4 } }, 12) }));
	CHECK_EQUAL(routes.drive_minutes(0, 0, 8, 0), 4u);
	CHECK(routes.slow_roads({ { 0, 0, 8, 0.5 }, { 1, 0, 8, 0.25 } }));
	CHECK_EQUAL(routes.drive_minutes(0, 0, 8, 0), 8u);
	CHECK_EQUAL(routes.drive_minutes(0, 4, 8, 4), 4u); // along Beside, at its own limit
	CHECK_EQUAL(routes.drive_minutes(8, 4, 0, 4), 2u);
}

TEST("slowdowns: people drive round one when that is quicker, one way only if it is only one way")
{
	Routes routes(town_with({ road("Short", { { 0, 0 }, { 12, 0 } }), road("Long", { { 0, 0 }, { 0, 4 }, { 12, 4 }, { 12, 0 } }) }));
	CHECK(routes.slow_roads({ { 0, 0, 12, 0.5 } }));
	CHECK_EQUAL(routes.drive_minutes(0, 0, 12, 0), 5u);
	CHECK_EQUAL(routes.drive_minutes(12, 0, 0, 0), 3u);
	CHECK(routes.along_the_drive(0, 0, 12, 0, 0.5) == std::make_pair(6u, 4u));
	CHECK(routes.along_the_drive(12, 0, 0, 0, 0.5) == std::make_pair(6u, 0u));
	CHECK(routes.along_the_line(transport_type::BUS, 0, 0, 12, 0, 0.5) == std::make_pair(6u, 4u));
	CHECK(routes.slow_roads({ { 0, 0, 12, 0.75 } })); // which is not worth going round for
	CHECK_EQUAL(routes.drive_minutes(0, 0, 12, 0), 4u);
	CHECK(routes.along_the_drive(0, 0, 12, 0, 0.5) == std::make_pair(6u, 0u));
	// a closed road stays closed whatever happens to its speed, and the other way about
	routes.close_roads({ true, false });
	CHECK_EQUAL(routes.drive_minutes(12, 0, 0, 0), 5u);
	CHECK(!routes.slow_roads({}));
	CHECK(routes.slow_roads({ { 1, 0, 20, 0.5 } }));
	CHECK_EQUAL(routes.drive_minutes(0, 0, 12, 0), 10u);
	routes.close_roads({ false, false });
	CHECK_EQUAL(routes.drive_minutes(0, 0, 12, 0), 3u);
	CHECK_EQUAL(routes.with_all_open().drive_minutes(0, 0, 0, 4), 2u); // as Long is still slow
	CHECK_EQUAL(routes.as_laid().drive_minutes(0, 0, 0, 4), 1u);
}

TEST("slowdowns: a vehicle goes at the pace of each stretch while it is on it")
{
	Routes routes(town_with({ road("Street", { { 0, 0 }, { 8, 0 }, { 16, 0 } }) }));
	CHECK(routes.slow_roads({ { 0, 8, 16, 0.25 } })); // two minutes for the first half and eight for the second
	CHECK(routes.along_the_drive(0, 0, 16, 0, 0.1) == std::make_pair(4u, 0u));
	CHECK(routes.along_the_drive(0, 0, 16, 0, 0.2) == std::make_pair(8u, 0u));
	CHECK(routes.along_the_drive(0, 0, 16, 0, 0.6) == std::make_pair(12u, 0u));
}

TEST("slowdowns: on any roads, with any of them slowed or closed, every drive is the quickest there is")
{
	std::mt19937 random(21);
	auto pick = [&](uint32_t limit) { return (uint32_t)(random() % limit); };
	const uint32_t SIZE = 14;
	size_t drives = 0, differ_by_direction = 0, slowed = 0;
	for (int round = 0; round < 60; round++)
	{
		scenario town = town_with({});
		town.grid_size = SIZE;
		uint32_t x = pick(SIZE), y = pick(SIZE);
		for (int i = 0; i < 4 + round % 6; i++)
		{
			std::vector<road_point> points{ { x, y } };
			for (int corner = 0; corner < 2; corner++)
			{
				uint32_t to_x = corner ? x : pick(SIZE), to_y = corner ? pick(SIZE) : y;
				if (to_x == x && to_y == y) continue;
				points.push_back({ x = to_x, y = to_y });
			}
			if (points.size() >= 2) town.roads.push_back(road(std::to_string(i), points, pick(3) ? 0 : 6 + pick(20)));
		}
		join_roads(town);
		std::vector<bool> closed;
		std::vector<slower_part> slower;
		for (uint32_t i = 0; i < town.roads.size(); i++)
		{
			closed.push_back(round % 2 && pick(5) == 0);
			for (uint32_t left = pick(4); left > 0; left--)
			{
				const auto& points = town.roads[i].points;
				uint32_t begins, ends;
				if (!part_of_road(town.roads[i], points[pick((uint32_t)points.size())], points[pick((uint32_t)points.size())], begins, ends)) continue;
				slower.push_back({ i, begins, ends, 0.05 + pick(95) / 100.0 });
			}
		}
		Routes routes(town), cramped(town, 1), fresh(town);
		for (Routes* one : { &routes, &cramped }) { one->close_roads(closed); one->slow_roads(slower); }

		// Every step from a square of road to the next, and how long it takes a car
		std::map<std::pair<uint32_t, uint32_t>, double> steps;
		for (uint32_t i = 0; i < town.roads.size(); i++)
		{
			if (closed[i]) continue;
			uint32_t along = 0, was = 0;
			double usual = town.roads[i].speed == 0 ? 4 : std::min(4.0, town.roads[i].speed / 6);
			bool first = true;
			for_each_square(town.roads[i], [&](uint32_t x, uint32_t y)
			{
				uint32_t here = y * SIZE + x;
				if (!first) for (bool forwards : { true, false })
				{
					double share = 1;
					for (auto& part : slower)
					{
						bool covers = part.road == i && (part.begins < part.ends) == forwards && std::min(part.begins, part.ends) <= along && std::max(part.begins, part.ends) > along;
						if (covers) share = std::min(share, part.speed);
					}
					double& minutes = steps.try_emplace(forwards ? std::make_pair(was, here) : std::make_pair(here, was), 1e9).first->second;
					minutes = std::min(minutes, 1 / (usual * share));
				}
				along += !first;
				first = false;
				was = here;
			});
		}
		std::vector<uint32_t> squares;
		for (auto& road : town.roads) for (auto& point : road.points) squares.push_back(point.y * SIZE + point.x);
		for (int i = 0; i < 12; i++)
		{
			const auto& points = town.roads[pick((uint32_t)town.roads.size())].points;
			uint32_t which = 1 + pick((uint32_t)points.size() - 1);
			squares.push_back((points[which - 1].y + points[which].y) / 2 * SIZE + (points[which - 1].x + points[which].x) / 2);
		}
		for (int i = 0; i < 10; i++)
		{
			uint32_t from = squares[pick((uint32_t)squares.size())];
			std::vector<double> least(SIZE * SIZE, 1e9);
			least[from] = 0;
			for (bool better = true; better;)
			{
				better = false;
				for (auto& [step, minutes] : steps)
				{
					if (least[step.first] + minutes >= least[step.second] - 1e-9) continue;
					least[step.second] = least[step.first] + minutes;
					better = true;
				}
			}
			for (uint32_t to : squares)
			{
				if (to == from) continue;
				vehicle_way way = routes.way_by_car(from % SIZE, from / SIZE, to % SIZE, to / SIZE);
				if (least[to] == 1e9)
				{
					uint32_t minutes = routes.drive_minutes(from % SIZE, from / SIZE, to % SIZE, to / SIZE);
					CHECK(minutes == Routes::NO_WAY || fresh.roads_for(road_user::CAR)->roads().parts() > 1);
					continue;
				}
				CHECK(std::abs(way.minutes() - least[to]) < 0.001);
				CHECK(way.at(1) == std::make_pair(to % SIZE, to / SIZE));
				CHECK(way.legs == cramped.way_by_car(from % SIZE, from / SIZE, to % SIZE, to / SIZE).legs);
				CHECK_EQUAL(routes.drive_minutes(from % SIZE, from / SIZE, to % SIZE, to / SIZE), (uint32_t)std::ceil(least[to] - 0.001));
				CHECK_EQUAL(routes.how_far(from % SIZE, from / SIZE, to % SIZE, to / SIZE), cramped.how_far(from % SIZE, from / SIZE, to % SIZE, to / SIZE));
				drives++;
				differ_by_direction += std::abs(way.minutes() - routes.way_by_car(to % SIZE, to / SIZE, from % SIZE, from / SIZE).minutes()) > 0.01;
				slowed += least[to] > fresh.way_by_car(from % SIZE, from / SIZE, to % SIZE, to / SIZE).minutes() + 0.01;
			}
		}
		routes.close_roads(std::vector<bool>(town.roads.size(), false));
		routes.slow_roads({});
		for (uint32_t from : squares) for (uint32_t to : squares)
		{
			CHECK(routes.way_by_car(from % SIZE, from / SIZE, to % SIZE, to / SIZE).legs == fresh.way_by_car(from % SIZE, from / SIZE, to % SIZE, to / SIZE).legs);
		}
	}
	CHECK(drives > 1000 && differ_by_direction > 200 && slowed > 500);
}
