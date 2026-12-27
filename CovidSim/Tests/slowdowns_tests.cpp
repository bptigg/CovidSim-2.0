#include <algorithm>
#include <cmath>
#include <map>
#include <random>
#include <set>
#include <sstream>

#include "harness.h"
#include "road_towns.h"

#include "EditorCommands.h"
#include "RoadOrders.h"
#include "Roads.h"
#include "Routes.h"
#include "Simulation.h"

// Roads that are slower than usual for a while, and who asked for that or for a road to be closed.

namespace
{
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

TEST("slowdowns: what is remembered from before a change gives the same answers as working everything out again")
{
	std::mt19937 random(31);
	auto pick = [&](uint32_t limit) { return (uint32_t)(random() % limit); };
	const uint32_t SIZE = 21;
	size_t kept = 0, changes = 0;
	for (int round = 0; round < 24; round++)
	{
		// a grid, where many ways are as quick as one another, with some roads that are not
		scenario town = town_with({});
		town.grid_size = SIZE;
		for (uint32_t i = 0; i < SIZE; i += 4)
		{
			double speed = round % 3 == 0 ? 0 : round % 3 == 1 ? (i % 8 ? 0 : 15) : 8 + pick(20);
			if (round % 4 == 0 || pick(6)) town.roads.push_back(road("A" + std::to_string(i), { { 0, i }, { SIZE - 1, i } }, speed));
			if (round % 4 == 0 || pick(6)) town.roads.push_back(road("U" + std::to_string(i), { { i, 0 }, { i, SIZE - 1 } }, speed));
		}
		join_roads(town);
		std::vector<bool> closed;
		for (size_t i = 0; i < town.roads.size(); i++) closed.push_back(round % 5 == 4 && pick(6) == 0);
		Routes warm(town), cramped(town, 2000);
		for (Routes* one : { &warm, &cramped }) one->close_roads(closed);
		std::vector<slower_part> slower;
		for (int change = 0; change < 12; change++)
		{
			for (uint32_t x = 0; x < SIZE; x += 4) for (uint32_t y = 0; y < SIZE; y += 4) for (int i = 0; i < 3; i++)
			{
				uint32_t to_x = pick(SIZE), to_y = pick(SIZE);
				for (Routes* one : { &warm, &cramped }) { one->way_by_car(x, y, to_x, to_y); one->drive_minutes(x, y, to_x, to_y); one->ride_minutes(transport_type::BUS, x, y, to_x, to_y); }
			}
			if (!slower.empty() && pick(2)) slower.erase(slower.begin() + pick((uint32_t)slower.size()));
			if (change < 10 && (slower.empty() || pick(3)))
			{
				uint32_t which = pick((uint32_t)town.roads.size()), begins, ends;
				const auto& points = town.roads[which].points;
				double speed = pick(3) ? 0.5 : 0.1 + pick(90) / 100.0;
				if (part_of_road(town.roads[which], points[pick((uint32_t)points.size())], points[pick((uint32_t)points.size())], begins, ends))
				{
					slower.push_back({ which, begins, ends, speed });
					if (pick(2)) slower.push_back({ which, ends, begins, speed });
				}
			}
			else if (change >= 10) slower.clear();
			cramped.slow_roads(slower);
			if (warm.slow_roads(slower))
			{
				kept += warm.ways_remembered();
				changes++;
			}
			Routes fresh(town);
			fresh.close_roads(closed);
			fresh.slow_roads(slower);
			size_t different = 0;
			for (int i = 0; i < 500; i++)
			{
				uint32_t x = pick(SIZE), y = pick(SIZE), to_x = pick(SIZE), to_y = pick(SIZE);
				for (Routes* one : { &warm, &cramped })
				{
					different += !(one->way_by_car(x, y, to_x, to_y).legs == fresh.way_by_car(x, y, to_x, to_y).legs);
					different += !(one->way_by_bus(x, y, to_x, to_y).legs == fresh.way_by_bus(x, y, to_x, to_y).legs);
					different += one->drive_minutes(x, y, to_x, to_y) != fresh.drive_minutes(x, y, to_x, to_y);
					different += one->ride_minutes(transport_type::BUS, x, y, to_x, to_y) != fresh.ride_minutes(transport_type::BUS, x, y, to_x, to_y);
				}
			}
			CHECK_EQUAL(different, 0u);
		}
	}
	std::cout << "    " << kept / changes << " remembered after each change, on average\n";
	CHECK(kept / changes > 10); // or there would be no point
}

namespace
{
	// The first drive to work of a town: when it sets off and gets there, and where the car is at the end of each minute.
	struct first_drive
	{
		int set_off = 0, arrived = 0;
		std::vector<uint32_t> across; // from when it set off
		size_t jumps = 0;
		int minutes() const { return arrived - set_off; }
	};
	first_drive watch_first_drive(const scenario& town, unsigned int seed)
	{
		simulation_options options;
		options.seed = seed;
		options.town = town;
		cars_watched watched(options);
		first_drive drive;
		while (watched.simulation.cars.journeys() == 0 && watched.minutes < 1440) watched.run_to(1, watched.minutes + 1);
		drive.set_off = watched.minutes;
		drive.across.push_back(watched.car().first);
		while (watched.simulation.cars.all()[0].moving && watched.minutes < 2000)
		{
			watched.run_to(1, watched.minutes + 1);
			drive.across.push_back(watched.car().first);
		}
		drive.arrived = watched.minutes;
		drive.jumps = watched.jumps + watched.wrong_spaces;
		CHECK(watched.car() == std::make_pair(70u, 6u));
		return drive;
	}
}

TEST("slowdowns: one that starts or ends during a drive counts for what is left of it, and only that way along the road")
{
	const uint32_t FAR_OFF = 5 * 1440;
	for (unsigned int seed = 1; seed <= 3; seed++)
	{
		scenario town = commuters();
		const first_drive usual = watch_first_drive(town, seed);
		CHECK_EQUAL(usual.minutes(), 19); // 68 squares at four a minute and one off the road, in whole minutes, and one to park
		for (int after : { 0, 2, 5, 9, 12, 17, 40 })
		{
			uint32_t starts = (uint32_t)(usual.set_off + after);
			town.slowdowns = { slow("Middle", 0.5, starts, FAR_OFF, { 12, 5 }, { 60, 5 }) };
			first_drive slowed = watch_first_drive(town, seed);
			CHECK_EQUAL(slowed.set_off, usual.set_off);
			CHECK_EQUAL(slowed.jumps, 0u);
			uint32_t was_at = std::clamp(after < (int)usual.across.size() ? usual.across[(size_t)after] : 70u, 12u, 60u);
			double expected = usual.minutes() + (60 - was_at) / 4.0; // as each square of it takes as long again
			CHECK(std::abs(slowed.minutes() - expected) <= 2);

			town.slowdowns = { slow("Middle", 0.5, starts, FAR_OFF, { 60, 5 }, { 12, 5 }) };
			first_drive other_way = watch_first_drive(town, seed);
			CHECK(other_way.across == usual.across);
		}
		// what happens behind it is nothing to it
		town.slowdowns = { slow("Home End", 0.1, (uint32_t)(usual.set_off + 9), FAR_OFF) };
		first_drive past_it = watch_first_drive(town, seed);
		CHECK_EQUAL(past_it.jumps, 0u);
		CHECK(std::abs(past_it.minutes() - usual.minutes()) <= 1);
		for (size_t i = 0; i < std::min(usual.across.size(), past_it.across.size()); i++) CHECK(std::abs((int)usual.across[i] - (int)past_it.across[i]) <= 4);
		for (int lasts : { 6, 15, 30 })
		{
			uint32_t starts = (uint32_t)usual.set_off;
			town.slowdowns = { slow("Middle", 0.25, starts, starts + (uint32_t)lasts) };
			first_drive slowed = watch_first_drive(town, seed);
			CHECK_EQUAL(slowed.jumps, 0u);
			double expected = lasts + (70 - slowed.across[(size_t)lasts]) / 4.0 + 1.25;
			CHECK(std::abs(slowed.minutes() - expected) <= 2);
			CHECK(slowed.minutes() > usual.minutes());
		}
	}
}

TEST("slowdowns: people who mean to be on time leave earlier while the way there is slow")
{
	scenario town = commuters();
	first_drive usual = watch_first_drive(town, 2);
	town.slowdowns = { slow("Middle", 0.25, 0, 1440, { 12, 5 }, { 60, 5 }) }; // 36 minutes more
	first_drive slowed = watch_first_drive(town, 2);
	CHECK(usual.set_off - slowed.set_off >= 33 && usual.set_off - slowed.set_off <= 39);
	CHECK(slowed.arrived <= usual.arrived + 3);
	CHECK_EQUAL(slowed.minutes(), 19 + 36);
	town.slowdowns = { slow("Middle", 0.25, 0, 1440, { 60, 5 }, { 12, 5 }) }; // and none for the way home
	CHECK_EQUAL(watch_first_drive(town, 2).set_off, usual.set_off);
}

TEST("slowdowns: a town where none makes a difference runs exactly as before")
{
	simulation_options options;
	options.seed = 4;
	auto everywhere = [&]
	{
		CHECK_EQUAL(check_scenario(options.town), "");
		Simulation simulation(options);
		std::vector<std::pair<unsigned int, unsigned int>> seen;
		for (int minute = 0; minute < 1000; minute++)
		{
			simulation.step();
			for (auto& agent : simulation.agents) seen.push_back(agent->get_location());
		}
		return seen;
	};
	options.town = busy_town();
	auto plain = everywhere();
	options.town.slowdowns = { slow("Middle", 0.5, 100000000, 100000001), slow("North", 1, 300, 900) };
	CHECK(plain == everywhere());
	options.town.slowdowns = { slow("Middle", 0.2, 450, 900), slow("North", 0.2, 450, 900) };
	CHECK(plain != everywhere());

	// nor where everybody walks
	options.town.slowdowns.clear();
	options.town.cars.owned = 0;
	options.town.lines.clear();
	plain = everywhere();
	options.town.slowdowns = { slow("Middle", 0.2, 0, 900), slow("North", 0.2, 450, 700), slow("Spine", 0.2, 450, 700) };
	CHECK(plain == everywhere());
}

TEST("slowdowns: a bus that goes there and back takes longer one way than the other, and people count on that")
{
	for (bool real_speeds : { true, false })
	{
		simulation_options options;
		options.seed = 3;
		scenario& town = options.town;
		town = town_with({ road("Street", { { 0, 5 }, { 70, 5 } }) });
		town.grid_size = 72;
		town.people = 10;
		town.cars.owned = 0;
		town.travel.real_speeds = real_speeds;
		town.travel.leave_in_time = true;
		town.buildings = { building_at(3, 6), building_at(67, 6, building_type::PUB, 50) };
		town.stations = { { { transport_type::BUS }, 5, 4, 0, 100 }, { { transport_type::BUS }, 35, 4, 0, 100 }, { { transport_type::BUS }, 65, 4, 0, 100 } };
		town.lines = { { "There and back", transport_type::BUS, 0, 0, 0, false, { 0, 1, 2 } } };
		town.slowdowns = { slow("Street", 0.5, 200, 1000, { 0, 5 }, { 70, 5 }) };
		watched watch(options);
		const Simulation& simulation = watch.simulation;
		// the longest that any bus takes to get from one end of the line to the other, whichever it is at
		std::map<size_t, std::pair<uint32_t, int>> left; // which end each bus was at last, and when
		int longest[2] = { 0, 0 };
		auto follow = [&](int minutes)
		{
			left.clear();
			longest[0] = longest[1] = 0;
			for (int minute = 0; minute < minutes; minute++)
			{
				watch.minute(true);
				for (size_t bus = 0; bus < simulation.transport.vehicles().size(); bus++)
				{
					auto [x, y] = watch.vehicles[bus];
					if (y != 4 || (x != 5 && x != 65)) continue;
					if (left.count(bus) && left[bus].first != x) longest[x == 5] = std::max(longest[x == 5], minute - left[bus].second);
					left[bus] = { x, minute };
				}
			}
		};
		auto reckoned = [&](uint32_t from_x, int to) { return simulation.transport.minutes_by(from_x, 6, to, simulation.places); };
		follow(200);
		CHECK_EQUAL(longest[0], longest[1]);
		int usual = longest[0];
		double there = reckoned(3, 1), back = reckoned(67, 0);
		CHECK_EQUAL(there, back);
		watch.run(100);
		int one_way = (int)std::lround(60 / (real_speeds ? 10 / 3.0 : 1.5));
		follow(400);
		CHECK_EQUAL(longest[1], usual);
		CHECK(std::abs(longest[0] - (usual + one_way)) <= 2);
		CHECK_EQUAL(simulation.transport.minutes_by(3, 6, 1, simulation.places) >= 0, real_speeds); // or it is as quick to walk
		if (real_speeds) CHECK(std::abs((reckoned(3, 1) - reckoned(67, 0)) - one_way) <= 2);
		CHECK_EQUAL(simulation.transport.disrupted().lines_diverted, 0u); // it goes the way it always did
		watch.run(400);
		follow(200);
		CHECK_EQUAL(longest[0], usual);
		CHECK_EQUAL(longest[1], usual);
		CHECK_EQUAL(watch.jumps + watch.off_the_road, 0u);
	}
}

TEST("slowdowns: a government or a director can ask for them during a run, and nobody undoes what another asked for")
{
	simulation_options options;
	options.seed = 1;
	options.town = commuters();
	options.town.slowdowns = { slow("Middle", 0.5, 10, 100) };
	options.town.changes = { { change_type::ROAD_CLOSES, 200, "Middle" }, { change_type::ROAD_REOPENS, 300, "Middle" } };
	Simulation simulation(options);
	auto run_to = [&, minutes = 0](int minute) mutable { for (; minutes < minute; minutes++) simulation.step(); };
	auto takes = [&] { return simulation.routes.drive_minutes(12, 5, 60, 5); };
	run_to(10);
	CHECK_EQUAL(takes(), 12u);
	run_to(11);
	CHECK_EQUAL(takes(), 24u);
	uint32_t number = simulation.roads.slow(slow("Middle", 0.25, 20, 1000), road_owner::DIRECTOR);
	run_to(21);
	CHECK_EQUAL(takes(), 48u);
	run_to(120); // the scenario's is over
	CHECK_EQUAL(takes(), 48u);
	CHECK(simulation.roads.lift(number, road_owner::DIRECTOR));
	run_to(121);
	CHECK_EQUAL(takes(), 12u);
	run_to(201);
	CHECK_EQUAL(takes(), Routes::NO_WAY);
	simulation.roads.close(1, road_owner::GOVERNMENT);
	run_to(301);
	CHECK_EQUAL(takes(), Routes::NO_WAY);
	simulation.roads.reopen(1, road_owner::GOVERNMENT);
	run_to(302);
	CHECK_EQUAL(takes(), 12u);
}

TEST("slowdowns: in a busy town with roads slowing for a week, some of them closed as well, nothing is lost, stuck or jumps")
{
	std::mt19937 random(17);
	size_t went_round = 0;
	for (unsigned int seed = 1; seed <= 4; seed++)
	{
		bool closures = seed % 2 == 0;
		simulation_options options;
		options.seed = seed;
		options.town = busy_town();
		options.town.cars.furthest_walk = 6;
		options.town.parking.limits = seed > 2;
		const uint32_t OVER = 7 * 1440;
		for (int i = 0; i < 60; i++)
		{
			const scenario_road& road = options.town.roads[random() % options.town.roads.size()];
			uint32_t starts = 300 + random() % (6 * 1440), lasts = 20 + random() % 600;
			double speed = 0.2 + (random() % 80) / 100.0;
			road_point from = road.points[random() % road.points.size()], to = road.points[random() % road.points.size()];
			if (from == to) options.town.slowdowns.push_back(slow(road.name, speed, starts, starts + lasts));
			else options.town.slowdowns.push_back(slow(road.name, speed, starts, starts + lasts, from, to, random() % 2 ? slowed_part::ONE_WAY : slowed_part::BOTH_WAYS));
			if (!closures || i % 4) continue;
			options.town.changes.push_back({ change_type::ROAD_CLOSES, starts + i, road.name });
			options.town.changes.push_back({ change_type::ROAD_REOPENS, starts + i + lasts, road.name });
		}
		for (const scenario_road& road : options.town.roads) if (closures) options.town.changes.push_back({ change_type::ROAD_REOPENS, OVER, road.name });
		CHECK_EQUAL(check_scenario(options.town), "");

		cars_watched town(options);
		size_t two_drivers = 0, stuck = 0;
		std::vector<int> still(options.town.people, 0);
		std::vector<std::pair<unsigned int, unsigned int>> at(options.town.people);
		for (int minute = 0; minute < 9 * 1440; minute++)
		{
			town.step();
			std::map<int, int> keepers;
			for (auto& car : town.simulation.cars.all()) if (car.taken_by != NOWHERE && keepers[car.taken_by]++) two_drivers++;
			for (size_t i = 0; i < still.size(); i++)
			{
				const Agent& agent = *town.simulation.agents[i];
				bool idle = agent.get_inside() == NOWHERE && agent.get_location() == at[i] && agent.get_infection_state() != Agent::infection_state::DEAD;
				still[i] = idle ? still[i] + 1 : 0;
				at[i] = agent.get_location();
				stuck += still[i] == 120;
			}
		}
		CHECK_EQUAL(two_drivers + stuck + town.jumps + town.wrong_spaces, 0u);
		went_round += town.simulation.cars.sent_round();
		std::cout << "    seed " << seed << ": " << town.simulation.cars.journeys() << " journeys, " << town.simulation.cars.sent_round() << " sent round\n";
		const Transport::disruption& buses = town.simulation.transport.disrupted();
		if (!closures) CHECK_EQUAL(buses.stops_missed + buses.lines_suspended + buses.put_down_early + town.simulation.cars.parked_short() + town.simulation.cars.not_driven(), 0u);

		watched buses_watched(options);
		buses_watched.run((int)OVER + 600);
		CHECK_EQUAL(buses_watched.jumps + buses_watched.off_the_road, 0u);
		CHECK_EQUAL(buses_watched.simulation.transport.stops_served(0), 5u);
		std::vector<std::pair<uint32_t, uint32_t>> were = buses_watched.vehicles;
		std::set<std::pair<uint32_t, uint32_t>> stops_seen;
		size_t standing = 0;
		for (int i = 0; i < 120; i++)
		{
			buses_watched.minute(true);
			size_t count = buses_watched.simulation.transport.vehicles().size();
			for (size_t bus = 0; bus < count; bus++) stops_seen.insert(buses_watched.vehicles[bus]);
			if (i == 7) for (size_t bus = 0; bus < count; bus++) standing += were[bus] == buses_watched.vehicles[bus];
		}
		CHECK_EQUAL(standing, 0u);
		for (auto& stop : options.town.stations) CHECK(stops_seen.count({ stop.x, stop.y }) == 1);
	}
	CHECK(went_round > 0);
}
