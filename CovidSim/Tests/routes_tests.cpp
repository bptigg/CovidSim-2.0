#include <algorithm>
#include <array>
#include <cmath>
#include <queue>
#include <random>

#include "harness.h"

#include "Roads.h"
#include "Routes.h"
#include "TransitNetwork.h"
#include "Simulation.h"

// The one calculation of ways and journey times that everything which travels asks. These pin down how each way of
// getting about measures the ground in a town without roads, because results from before there was one depend on it.

namespace
{
	scenario town_with(travel_settings travel)
	{
		scenario town;
		town.travel = travel;
		return town;
	}
}

TEST("routes: people walk up and across, and lose a little on the way")
{
	Routes wandering(town_with({}));
	CHECK_EQUAL(wandering.walk_minutes(2, 3, 5, 7), 7 * 1.2);
	Routes direct(town_with({ false, false, true, 10, false }));
	CHECK_EQUAL(direct.walk_minutes(2, 3, 5, 7), 8.0); // seven steps and a pause
	Routes never_stopping(town_with({ false, false, true, 0, false }));
	CHECK_EQUAL(never_stopping.walk_minutes(5, 7, 2, 3), 7.0);
}

TEST("routes: at a glance, people judge a walk by the straight line")
{
	for (bool with_purpose : { false, true })
	{
		Routes routes(town_with({ false, false, with_purpose, 10, false }));
		CHECK_EQUAL(routes.walk_at_a_glance(2, 3, 5, 7), 5.0);
		CHECK_EQUAL(routes.how_far(5, 7, 2, 3), 5.0);
		CHECK_EQUAL(routes.how_far_to_meet(2, 3, 5, 7), 5.0);
	}
}

TEST("routes: cars go in a straight line, in whole minutes")
{
	scenario town;
	town.cars.speed = 24;
	town.metres_per_square = 100; // four squares a minute
	Routes routes(town);
	CHECK_EQUAL(routes.drive_minutes(0, 0, 0, 0), 0u);
	CHECK_EQUAL(routes.drive_minutes(0, 0, 0, 8), 2u);
	CHECK_EQUAL(routes.drive_minutes(0, 0, 6, 8), 3u); // two and a half
	CHECK(routes.along_the_drive(0, 0, 6, 8, 0.0) == std::make_pair(0u, 0u));
	CHECK(routes.along_the_drive(6, 8, 0, 0, 0.5) == std::make_pair(3u, 4u));
	CHECK(routes.along_the_drive(0, 0, 6, 8, 1.0) == std::make_pair(6u, 8u));
}

TEST("routes: buses and trains go in a straight line, at the scenario's idea of their speed")
{
	Routes as_it_was(town_with({}));
	CHECK_EQUAL(as_it_was.ride_minutes(transport_type::BUS, 0, 0, 6, 8), 7u);    // at a square and a half a minute
	CHECK_EQUAL(as_it_was.ride_minutes(transport_type::TRAIN, 0, 0, 6, 8), 2u);
	CHECK_EQUAL(as_it_was.ride_minutes(transport_type::BUS, 4, 4, 4, 4), 1u);    // never no time at all
	scenario town = town_with({ false, false, false, 10, true });
	town.metres_per_square = 100;
	Routes real(town);
	CHECK_EQUAL(real.ride_minutes(transport_type::BUS, 0, 0, 6, 8), 3u);         // a kilometre at 20 an hour
	CHECK_EQUAL(real.ride_minutes(transport_type::TRAIN, 0, 0, 30, 40), 4u);     // five at 80, to the nearest minute
	CHECK(real.along_the_line(transport_type::BUS, 6, 8, 0, 0, 0.5) == std::make_pair(3u, 4u));
}

TEST("routes: someone on foot heads straight for where they are going")
{
	Routes routes{ scenario() };
	CHECK(routes.walk_towards(2, 3, 5, 7) == std::make_pair(5u, 7u));
	CHECK(routes.walk_towards(5, 7, 5, 7) == std::make_pair(5u, 7u));
}

// And these, how everyone keeps to the roads in a town that has some.

namespace
{
	scenario_road road(const std::string& name, std::vector<road_point> points, double speed = 0, bool cars = true, bool buses = true, bool walkers = true)
	{
		scenario_road one;
		one.name = name;
		one.points = points;
		one.speed = speed;
		one.on_foot = walkers;
		one.by_car = cars;
		one.by_bus = buses;
		return one;
	}

	scenario_building building_at(uint32_t x, uint32_t y, building_type type = building_type::HOUSE)
	{
		scenario_building one;
		one.type = type;
		one.x = x;
		one.y = y;
		one.capacity = 10;
		return one;
	}

	// Cars do four squares a minute.
	scenario open_town(std::vector<scenario_road> roads)
	{
		scenario town;
		town.metres_per_square = 100;
		town.cars.speed = 24;
		town.cars.owned = 0.5;
		town.roads = roads;
		return town;
	}

	// Walks there one step at a time, taking either turning when both lead on. Returns the steps, or 9999 if they never arrive.
	uint32_t steps_to(const Routes& routes, uint32_t x, uint32_t y, uint32_t to_x, uint32_t to_y, std::mt19937& random, std::vector<road_point>* trail = nullptr)
	{
		for (uint32_t steps = 0; steps < 2000; steps++)
		{
			if (trail) trail->push_back({ x, y });
			if (x == to_x && y == to_y) return steps;
			auto [next_x, next_y] = routes.walk_towards(x, y, to_x, to_y);
			if (next_x == x && next_y == y) return 9999;
			if (next_y == y || (next_x != x && random() % 2)) x < next_x ? x++ : x--;
			else y < next_y ? y++ : y--;
		}
		return 9999;
	}
}

TEST("routes: with roads, a walk goes along them from door to door")
{
	// round three sides of a square, from a house above one end to a house above the other
	scenario town = open_town({ road("Round", { { 0, 5 }, { 0, 0 }, { 10, 0 }, { 10, 5 } }) });
	town.travel.walk_with_purpose = true;
	town.travel.pause_every = 0;
	town.buildings = { building_at(0, 6), building_at(10, 6) };
	Routes routes(town);
	CHECK_EQUAL(routes.walk_minutes(0, 6, 10, 6), 22.0);
	CHECK_EQUAL(routes.walk_at_a_glance(0, 6, 10, 6), 22.0);
	CHECK_EQUAL(routes.how_far(10, 6, 0, 6), 22.0);
	CHECK_EQUAL(routes.how_far_to_meet(10, 6, 0, 6), 22.0);
	CHECK_EQUAL(routes.how_far(3, 1, 3, 2), 1.0); // too near for the road to be any use
	std::mt19937 random(1);
	std::vector<road_point> trail;
	CHECK_EQUAL(steps_to(routes, 0, 6, 10, 6, random, &trail), 22u);
	CHECK(std::count(trail.begin(), trail.end(), road_point{ 5, 0 }) == 1);

	town.travel.walk_with_purpose = false;
	CHECK_EQUAL(Routes(town).walk_minutes(0, 6, 10, 6), 22 * 1.2);
}

TEST("routes: each road is only for those who may use it")
{
	// a footpath straight across, and a road the long way round, with a busway between them
	scenario town = open_town({ road("Long way", { { 0, 0 }, { 0, 12 }, { 12, 12 }, { 12, 0 } }),
		road("Path", { { 0, 0 }, { 12, 0 } }, 0, false, false), road("Busway", { { 0, 4 }, { 12, 4 } }, 0, false, true, false) });
	town.travel.real_speeds = true;
	town.lines = { { "A bus", transport_type::BUS } };
	Routes routes(town);
	CHECK_EQUAL(routes.how_far(0, 0, 12, 0), 12.0);
	CHECK_EQUAL(routes.drive_minutes(0, 0, 12, 0), 9u);                               // 36 squares at four a minute
	CHECK_EQUAL(routes.ride_minutes(transport_type::BUS, 0, 0, 12, 0), 6u);           // 20 at 20 kilometres an hour
	CHECK_EQUAL(routes.ride_minutes(transport_type::TRAIN, 0, 0, 12, 0), 1u);         // on tracks of its own
	CHECK(routes.along_the_drive(0, 0, 12, 0, 0.5) == std::make_pair(6u, 12u));
	CHECK(routes.along_the_drive(0, 0, 12, 0, 0.0) == std::make_pair(0u, 0u));
	CHECK(routes.along_the_drive(0, 0, 12, 0, 1.0) == std::make_pair(12u, 0u));
	CHECK(routes.along_the_line(transport_type::BUS, 0, 0, 12, 0, 0.5) == std::make_pair(6u, 4u));
	CHECK(routes.along_the_line(transport_type::TRAIN, 0, 0, 12, 0, 0.5) == std::make_pair(6u, 0u));
}

TEST("routes: cars take the quickest way rather than the shortest")
{
	scenario town = open_town({ road("Lane", { { 0, 0 }, { 12, 0 } }, 6), road("Main road", { { 0, 0 }, { 0, 3 }, { 12, 3 }, { 12, 0 } }, 50) });
	Routes routes(town);
	CHECK_EQUAL(routes.drive_minutes(0, 0, 12, 0), 5u); // 18 at four a minute, not 12 at one
	CHECK(routes.along_the_drive(0, 0, 12, 0, 0.5) == std::make_pair(6u, 3u));
	CHECK_EQUAL(routes.how_far(0, 0, 12, 0), 12.0);
	CHECK_EQUAL(routes.drive_minutes(2, 0, 3, 0), 1u);
}

TEST("routes: people use the door that was chosen")
{
	scenario town = open_town({ road("Front", { { 0, 0 }, { 10, 0 }, { 10, 6 }, { 0, 6 } }) });
	town.buildings = { building_at(2, 2) };
	CHECK_EQUAL(Routes(town).how_far(8, 0, 2, 2), 8.0);
	town.doors = { { { 2, 2 }, { 2, 6 } } };
	Routes routes(town);
	CHECK_EQUAL(routes.how_far(8, 0, 2, 2), 2.0 + 6 + 8 + 4);
	CHECK_EQUAL(routes.how_far(2, 2, 8, 0), 2.0 + 6 + 8 + 4);
	std::mt19937 random(1);
	CHECK_EQUAL(steps_to(routes, 8, 0, 2, 2, random), 20u);
	CHECK_EQUAL(steps_to(routes, 2, 2, 8, 0, random), 20u);
}

TEST("routes: places no road leads to are reached over open ground")
{
	scenario town = open_town({ road("Here", { { 0, 0 }, { 5, 0 } }), road("There", { { 20, 0 }, { 25, 0 } }) });
	Routes routes(town);
	CHECK_EQUAL(routes.how_far(0, 0, 25, 0), 25.0);
	CHECK_EQUAL(routes.drive_minutes(0, 0, 24, 0), 6u);
	std::mt19937 random(1);
	CHECK_EQUAL(steps_to(routes, 0, 0, 25, 0, random), 25u);

	Routes no_cars(open_town({ road("Path", { { 0, 0 }, { 0, 9 }, { 9, 9 } }, 0, false, false) }));
	CHECK_EQUAL(no_cars.drive_minutes(0, 0, 9, 9), 4u);
	CHECK_EQUAL(no_cars.how_far(0, 0, 9, 9), 18.0);
}

TEST("routes: on any roads, everyone arrives, by the shortest way there is")
{
	std::mt19937 random(3);
	auto pick = [&](uint32_t limit) { return (uint32_t)(random() % limit); };
	const uint32_t SIZE = 16;
	int by_road = 0, chosen_doors = 0;
	for (int round = 0; round < 30; round++)
	{
		scenario town = open_town({});
		town.grid_size = SIZE;
		uint32_t x = pick(SIZE), y = pick(SIZE);
		for (int i = 0; i < 2 + round % 7; i++)
		{
			//mostly joined to the last one, and now and then somewhere else
			if (pick(6) == 0) { x = pick(SIZE); y = pick(SIZE); }
			uint32_t to_x = pick(SIZE), to_y = pick(SIZE);
			std::vector<road_point> points{ { x, y } };
			if (to_x != x) points.push_back({ to_x, y });
			if (to_y != y) points.push_back({ to_x, to_y });
			if (points.size() < 2) continue;
			town.roads.push_back(road(std::to_string(i), points));
			x = to_x;
			y = to_y;
		}
		if (town.roads.empty()) continue;
		std::vector<road_point> squares;
		std::vector<std::vector<uint32_t>> beside(SIZE * SIZE);
		for (auto& one : town.roads)
		{
			uint32_t last = UINT32_MAX;
			for_each_square(one, [&](uint32_t x, uint32_t y)
			{
				squares.push_back({ x, y });
				if (last != UINT32_MAX) { beside[last].push_back(y * SIZE + x); beside[y * SIZE + x].push_back(last); }
				last = y * SIZE + x;
			});
		}
		for (int i = 0; i < 8; i++) town.buildings.push_back(building_at(i * 2 + pick(2), pick(SIZE)));
		if (round % 2) for (int i = 0; i < 4; i++)
		{
			town.doors.push_back({ { town.buildings[i].x, town.buildings[i].y }, squares[pick((uint32_t)squares.size())] });
			chosen_doors++;
		}
		Routes routes(town);

		//between squares of road, against the slowest and surest way to work it out
		road_point goal = squares[pick((uint32_t)squares.size())];
		std::vector<uint32_t> shortest(SIZE * SIZE, UINT32_MAX);
		std::queue<uint32_t> to_do;
		shortest[goal.y * SIZE + goal.x] = 0;
		to_do.push(goal.y * SIZE + goal.x);
		while (!to_do.empty())
		{
			uint32_t here = to_do.front();
			to_do.pop();
			for (uint32_t next : beside[here]) if (shortest[next] == UINT32_MAX) { shortest[next] = shortest[here] + 1; to_do.push(next); }
		}
		bool a_building = std::any_of(town.buildings.begin(), town.buildings.end(), [&](auto& one) { return road_point{ one.x, one.y } == goal; });
		for (auto& from : squares)
		{
			if (a_building) break; //which may have its door somewhere else
			uint32_t expected = shortest[from.y * SIZE + from.x];
			if (expected == UINT32_MAX) continue;
			CHECK_EQUAL(routes.how_far(from.x, from.y, goal.x, goal.y), (double)expected);
			by_road++;
		}

		bool all_joined = road_map(town, road_user::FOOT).parts() == 1;
		for (uint32_t from = 0; from < SIZE * SIZE; from++)
		{
			for (auto& there : town.buildings)
			{
				uint32_t steps = steps_to(routes, from % SIZE, from / SIZE, there.x, there.y, random);
				CHECK(steps < 9999);
				if (all_joined && town.doors.empty()) CHECK(steps <= routes.how_far(from % SIZE, from / SIZE, there.x, there.y));
			}
		}
	}
	CHECK(by_road > 500);
	CHECK(chosen_doors > 30);
}

// The rest remember what was worked out before, which saves a great deal of time and must never change an answer.

namespace
{
	// Streets all over a small town, a dead end, a loop that touches itself, and a road that joins none of them. Some doors
	// are on roads that are not the nearest, with other roads in between.
	scenario tangled_town()
	{
		scenario town = open_town({ road("A", { { 2, 2 }, { 26, 2 }, { 26, 20 }, { 2, 20 }, { 2, 2 } }, 40), road("B", { { 8, 2 }, { 8, 20 } }, 20),
			road("C", { { 2, 11 }, { 26, 11 } }), road("D", { { 14, 11 }, { 14, 16 }, { 20, 16 }, { 20, 11 } }), road("E", { { 26, 6 }, { 30, 6 } }),
			road("Cut", { { 11, 2 }, { 11, 11 } }, 0, false, false), road("Apart", { { 2, 28 }, { 20, 28 } }) });
		town.grid_size = 32;
		for (auto [x, y] : { road_point{ 0, 0 }, { 5, 6 }, { 9, 5 }, { 17, 13 }, { 14, 14 }, { 23, 18 }, { 30, 7 }, { 10, 27 }, { 12, 24 }, { 28, 14 } })
		{
			town.buildings.push_back(building_at(x, y));
		}
		town.doors = { { { 5, 6 }, { 11, 9 } }, { { 9, 5 }, { 2, 8 } }, { { 23, 18 }, { 14, 13 } } };
		return town;
	}
}

TEST("routes: someone who remembers where they are heading takes the same way as someone who asks at every step")
{
	std::mt19937 random(5);
	Routes routes(tangled_town());
	std::vector<scenario_building> places = tangled_town().buildings;
	size_t remembered = 0, steps = 0, different = 0;
	Routes::heading mind; // one for everybody, so that it is often about another journey altogether
	for (int journey = 0; journey < 3000; journey++)
	{
		uint32_t x = random() % 32, y = random() % 32;
		size_t where = random() % places.size();
		for (int minute = 0; minute < 150; minute++)
		{
			if (minute % 40 == 39) where = random() % places.size(); // they think of somewhere else to be
			const scenario_building& there = places[where];
			if (x == there.x && y == there.y) break;
			steps++;
			remembered += mind.still_leads_to(x, y, there.x, there.y);
			auto next = routes.walk_towards(x, y, there.x, there.y, mind);
			different += next != routes.walk_towards(x, y, there.x, there.y);
			if (journey % 2 && random() % 6 == 0) // half of them wander off now and then
			{
				uint32_t which = random() % 4;
				if (which == 0 && x > 0) x--;
				else if (which == 1 && x < 31) x++;
				else if (which == 2 && y > 0) y--;
				else if (which == 3 && y < 31) y++;
			}
			else if (next.first != x && (next.second == y || random() % 2)) x < next.first ? x++ : x--;
			else if (next.second != y) y < next.second ? y++ : y--;
		}
	}
	CHECK_EQUAL(different, 0u);
	CHECK(remembered > steps / 3); // or there would be no point in it
}

TEST("routes: asking about the same journeys again and again gives the same answers as asking once")
{
	scenario town = tangled_town();
	Routes asked_often(town);
	std::mt19937 random(7);
	size_t different = 0, part_way = 0;
	auto check = [&](uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, const Routes& fresh)
	{
		different += asked_often.how_far(x1, y1, x2, y2) != fresh.how_far(x1, y1, x2, y2);
		different += asked_often.walk_minutes(x1, y1, x2, y2) != fresh.walk_minutes(x1, y1, x2, y2);
		different += asked_often.drive_minutes(x1, y1, x2, y2) != fresh.drive_minutes(x1, y1, x2, y2);
		double share = (random() % 11) / 10.0;
		auto where = asked_often.along_the_drive(x1, y1, x2, y2, share);
		different += where != fresh.along_the_drive(x1, y1, x2, y2, share);
		part_way += share > 0 && share < 1;
	};
	// Every square to every building and back, which is thousands of journeys, and then a mixture of them again
	std::vector<std::array<uint32_t, 4>> all;
	for (uint32_t square = 0; square < 32 * 32; square++) for (auto& there : town.buildings)
	{
		all.push_back({ square % 32, square / 32, there.x, there.y });
		all.push_back({ there.x, there.y, square % 32, square / 32 });
	}
	for (int round = 0; round < 3; round++)
	{
		std::shuffle(all.begin(), all.end(), random);
		size_t i = 0;
		while (i < all.size())
		{
			Routes fresh(town);
			for (size_t end = std::min(all.size(), i + 2000); i < end; i++) check(all[i][0], all[i][1], all[i][2], all[i][3], fresh);
		}
	}
	CHECK_EQUAL(different, 0u);
	CHECK(part_way > 1000);
}

TEST("routes: a vehicle goes the same way whether it is followed minute by minute or looked for once")
{
	scenario town = tangled_town();
	town.lines.resize(1); // so that there are buses
	Routes followed(town);
	for (auto& from : town.buildings) for (auto& to : town.buildings)
	{
		for (int i = 0; i <= 20; i++)
		{
			Routes once(town);
			CHECK(followed.along_the_drive(from.x, from.y, to.x, to.y, i / 20.0) == once.along_the_drive(from.x, from.y, to.x, to.y, i / 20.0));
			CHECK(followed.along_the_line(transport_type::BUS, from.x, from.y, to.x, to.y, i / 20.0)
				== once.along_the_line(transport_type::BUS, from.x, from.y, to.x, to.y, i / 20.0));
		}
	}
}

TEST("routes: with hardly any room to remember, the answers are the same")
{
	scenario town = tangled_town();
	town.lines.resize(1); // so that there are buses, which share the room
	Routes roomy(town), cramped(town, 1);
	size_t different = 0;
	for (uint32_t square = 0; square < 32 * 32; square += 3) for (auto& there : town.buildings)
	{
		uint32_t x = square % 32, y = square / 32;
		different += roomy.how_far(x, y, there.x, there.y) != cramped.how_far(x, y, there.x, there.y);
		different += roomy.walk_towards(x, y, there.x, there.y) != cramped.walk_towards(x, y, there.x, there.y);
		different += roomy.drive_minutes(x, y, there.x, there.y) != cramped.drive_minutes(x, y, there.x, there.y);
		different += roomy.along_the_drive(there.x, there.y, x, y, 0.4) != cramped.along_the_drive(there.x, there.y, x, y, 0.4);
		different += roomy.ride_minutes(transport_type::BUS, x, y, there.x, there.y) != cramped.ride_minutes(transport_type::BUS, x, y, there.x, there.y);
	}
	CHECK_EQUAL(different, 0u);
}

TEST("routes: the search finds the quickest way, whatever is one way or cannot be reached")
{
	route_graph graph(5, { { 0, 1, true }, { 1, 2, true }, { 0, 2, false }, { 3, 0, false } });
	std::vector<uint32_t> totals, from(5, 99);
	auto came = [&](uint32_t to, uint32_t here, uint32_t) { from[to] = here; };
	graph.quickest_from(0, std::vector<uint32_t>{ 2, 3, 9, 1 }, 1000u, totals, came);
	CHECK(totals == (std::vector<uint32_t>{ 0, 2, 5, 1000, 1000 }));
	CHECK_EQUAL(from[2], 1u);
	graph.quickest_from(0, std::vector<uint32_t>{ 2, 9, 9, 1 }, 1000u, totals, came);
	CHECK_EQUAL(from[2], 0u);
	graph.quickest_from(2, std::vector<uint32_t>{ 2, 9, 1, 1 }, 1000u, totals, came);
	CHECK(totals == (std::vector<uint32_t>{ 11, 9, 0, 1000, 1000 }));
}

TEST("routes: people change lines where that is quickest")
{
	// a slow line past every stop, and a quick one from the first to the third
	std::vector<transit_network::line> lines{ { { { 0, 10 }, { 1, 10 }, { 2, 10 }, { 3, 0 } }, false, 4 }, { { { 0, 5 }, { 2, 0 } }, false, 1 } };
	for (bool with_waits : { false, true })
	{
		transit_network ways(5, lines, 1, with_waits);
		CHECK_EQUAL(ways.first_line(0, 3), 1);
		CHECK_EQUAL(ways.first_stop(0, 3), 2);
		CHECK_EQUAL(ways.minutes(0, 3), with_waits ? 7u + 15 : 6u + 11);
		CHECK_EQUAL(ways.first_line(0, 1), 0);
		CHECK_EQUAL(ways.minutes(0, 4), transit_network::NEVER);
		CHECK_EQUAL(ways.first_line(0, 4), -1);
	}
}

TEST("routes: places that are cut off are reported")
{
	scenario town = open_town({ road("Here", { { 0, 0 }, { 9, 0 } }), road("There", { { 20, 0 }, { 25, 0 } }) });
	town.buildings = { building_at(1, 1), building_at(5, 1), building_at(22, 1, building_type::PUB) };
	town.cars.owned = 0;
	CHECK_EQUAL(cut_off_places(town).size(), 1u);
	if (cut_off_places(town).empty()) return;
	CHECK_EQUAL(cut_off_places(town)[0], "No way on foot by road to the rest of the town from 1 place: pub 22 1.");
	town.cars.owned = 0.5;
	CHECK_EQUAL(cut_off_places(town).size(), 2u);
	town.roads.push_back(road("Path", { { 9, 0 }, { 20, 0 } }, 0, false, false));
	CHECK_EQUAL(cut_off_places(town).size(), 1u); // still no way for cars
	town.roads.back().by_car = town.roads.back().by_bus = true;
	CHECK(cut_off_places(town).empty());

	town.roads.back().by_bus = false;
	for (uint32_t x : { 2u, 24u }) town.stations.push_back({ { transport_type::BUS, transport_type::TRAIN }, x, 2, 0, 100 });
	town.lines.push_back({ "Express", transport_type::TRAIN, 0, 0, 0, false, { 0, 1 } });
	CHECK(cut_off_places(town).empty()); // trains need no road
	town.lines.push_back({ "Number 7", transport_type::BUS, 0, 0, 0, false, { 0, 1 } });
	CHECK_EQUAL(cut_off_places(town).size(), 1u);
	CHECK_EQUAL(cut_off_places(town)[0], "No way for buses on Number 7 by road from 2 2 to 24 2.");
	CHECK(cut_off_places(scenario()).empty()); // no roads, so nobody needs one
}

TEST("routes: in a running town, walkers and buses keep to the roads and people get to work")
{
	simulation_options options;
	options.seed = 1;
	scenario& town = options.town;
	town.people = 60;
	town.travel.walk_with_purpose = true;
	town.behaviour = behaviour_model::TIMETABLE;
	town.roads = { road("Ring", { { 5, 5 }, { 30, 5 }, { 30, 30 }, { 5, 30 }, { 5, 5 } }) };
	for (uint32_t x = 6; x < 26; x++) { town.buildings.push_back(building_at(x, 5)); town.buildings.back().capacity = 4; }
	town.buildings.push_back(building_at(15, 30, building_type::GENERIC_WORK));
	town.buildings.back().staff = town.buildings.back().capacity = 60;
	town.stations = { { { transport_type::BUS }, 5, 12, 0, 100 }, { { transport_type::BUS }, 12, 30, 0, 100 } };
	town.lines = { { "7", transport_type::BUS, 0, 0, 0, false, { 0, 1 } } };
	CHECK_EQUAL(check_scenario(town), "");
	join_roads(town);
	Simulation simulation(options);
	size_t off_the_road = 0, walking = 0, at_work = 0;
	auto on_a_road = [&](uint32_t x, uint32_t y) { return road_at(town, { x, y }, road_user::FOOT) != nullptr; };
	for (int minute = 0; minute < 720; minute++)
	{
		simulation.step();
		for (size_t vehicle : simulation.transport.vehicles()) off_the_road += !on_a_road(simulation.places.at(vehicle).x, simulation.places.at(vehicle).y);
		for (auto& agent : simulation.agents)
		{
			if (agent->get_inside() != NOWHERE || agent->get_task_state() != Agent::task_state::TRANSIT) continue;
			walking++;
			off_the_road += !on_a_road(agent->get_location().first, agent->get_location().second);
		}
	}
	for (auto& agent : simulation.agents) at_work += agent->get_inside() == 20;
	CHECK_EQUAL(off_the_road, 0u);
	CHECK(walking > 100);
	CHECK(at_work > 5);
}
