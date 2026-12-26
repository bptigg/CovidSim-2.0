#include <algorithm>
#include <cmath>
#include <queue>
#include <random>
#include <set>
#include <sstream>

#include "harness.h"

#include "EditorCommands.h"
#include "Roads.h"
#include "Routes.h"
#include "Simulation.h"

// Roads that close and reopen during a run.

namespace
{
	scenario_road road(const std::string& name, std::vector<road_point> points, double speed = 0, bool cars = true, bool buses = true)
	{
		scenario_road one;
		one.name = name;
		one.points = points;
		one.speed = speed;
		one.by_car = cars;
		one.by_bus = buses;
		return one;
	}

	scenario_building building_at(uint32_t x, uint32_t y, building_type type = building_type::HOUSE, uint32_t capacity = 10)
	{
		scenario_building one;
		one.type = type;
		one.x = x;
		one.y = y;
		one.capacity = capacity;
		return one;
	}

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

	std::string run(scenario_editor& editor, const std::string& command, std::string* said = nullptr)
	{
		std::ostringstream out;
		std::string problem = run_command(editor, command, out);
		if (said) *said = out.str();
		return problem;
	}

	bool contains(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

	// Walks there one step at a time as Movement does, and counts the steps along closed roads. 9999 steps if they never arrive.
	uint32_t steps_to(const Routes& routes, uint32_t x, uint32_t y, uint32_t to_x, uint32_t to_y, std::mt19937& random, size_t& along_closed)
	{
		Routes::heading mind;
		for (uint32_t steps = 0; steps < 2000; steps++)
		{
			if (x == to_x && y == to_y) return steps;
			auto [next_x, next_y] = routes.walk_towards(x, y, to_x, to_y, mind);
			if (next_x == x && next_y == y) return 9999;
			uint32_t was_x = x, was_y = y;
			if (next_y == y || (next_x != x && random() % 2)) x < next_x ? x++ : x--;
			else y < next_y ? y++ : y--;
			along_closed += routes.along_a_closed_road(was_x, was_y, x, y);
		}
		return 9999;
	}
}

TEST("closures: they are planned by typing, listed, saved, undone and written as commands")
{
	scenario_editor editor;
	editor.start(scenario());
	std::string said;
	CHECK_EQUAL(run(editor, "changes", &said), "");
	CHECK(contains(said, "Nothing changes"));
	CHECK_EQUAL(run(editor, "road \"High Street\" road 0 5 20 5"), "");
	CHECK_EQUAL(run(editor, "road Lane street 5 0 5 20"), "");
	CHECK_EQUAL(run(editor, "reopen-road \"High Street\" 3 17:30"), "");
	CHECK_EQUAL(run(editor, "close-road \"High Street\" 1 08:00"), "");
	CHECK_EQUAL(run(editor, "close-road Lane 2 24:00"), "");
	const std::vector<scenario_change>& changes = editor.town().changes;
	CHECK(changes == (std::vector<scenario_change>{ { change_type::ROAD_CLOSES, 480, "High Street" }, { change_type::ROAD_CLOSES, 2880, "Lane" },
		{ change_type::ROAD_REOPENS, 2880 + 1050, "High Street" } }));
	run(editor, "changes", &said);
	CHECK_EQUAL(said, "1. Day 1 08:00: High Street closes\n2. Day 3 00:00: Lane closes\n3. Day 3 17:30: High Street reopens\n");

	scenario before = editor.town();
	for (std::string mistake : { "close-road", "close-road Lane", "close-road Lane 1", "close-road Lane 0 08:00", "close-road Lane 1 0800", "close-road Nowhere 1 08:00",
		"close-road Lane 1 08:00 now", "reopen-road \"High Street\" 1 08:00", "remove-change 4", "remove-change 0", "changes now" })
	{
		if (run(editor, mistake).empty()) CHECK_EQUAL(mistake, "refused");
	}
	CHECK(editor.town() == before);

	std::string file = harness::temp_file("closures.cvsn");
	CHECK_EQUAL(save_scenario(before, file), "");
	scenario loaded;
	CHECK_EQUAL(load_scenario(loaded, file), "");
	CHECK(loaded == before);

	scenario_editor copy;
	copy.start(scenario());
	std::istringstream script(write_script(before));
	for (std::string line; std::getline(script, line);) CHECK_EQUAL(run(copy, line), "");
	CHECK(copy.town() == before);

	CHECK_EQUAL(run(editor, "change-road \"High Street\" name=Broadway"), "");
	CHECK_EQUAL(editor.town().changes[0].road, "Broadway");
	CHECK_EQUAL(run(editor, "remove-road Broadway"), "");
	CHECK_EQUAL(editor.town().changes.size(), 1u);
	CHECK_EQUAL(run(editor, "remove-change 1"), "");
	CHECK(editor.town().changes.empty());
	for (int i = 0; i < 3; i++) CHECK_EQUAL(run(editor, "undo"), "");
	CHECK(editor.town() == before);
}

TEST("closures: everyone goes another way, and back again when the road reopens")
{
	// straight across, or round by the long way
	scenario town = town_with({ road("Short", { { 0, 0 }, { 12, 0 } }), road("Long", { { 0, 0 }, { 0, 4 }, { 12, 4 }, { 12, 0 } }) });
	town.grid_size = 20;
	Routes routes(town);
	CHECK_EQUAL(routes.how_far(0, 0, 12, 0), 12.0);
	CHECK_EQUAL(routes.drive_minutes(0, 0, 12, 0), 3u);
	CHECK_EQUAL(routes.ride_minutes(transport_type::BUS, 0, 0, 12, 0), 4u);
	routes.close_roads({ true, false });
	CHECK_EQUAL(routes.how_far(0, 0, 12, 0), 20.0);
	CHECK_EQUAL(routes.drive_minutes(0, 0, 12, 0), 5u);
	CHECK_EQUAL(routes.ride_minutes(transport_type::BUS, 0, 0, 12, 0), 6u);
	CHECK(routes.along_the_drive(0, 0, 12, 0, 0.5) == std::make_pair(6u, 4u));
	CHECK(routes.along_the_line(transport_type::BUS, 0, 0, 12, 0, 0.5) == std::make_pair(6u, 4u));
	routes.close_roads({ true, true });
	CHECK_EQUAL(routes.drive_minutes(0, 0, 12, 0), Routes::NO_WAY);
	CHECK_EQUAL(routes.ride_minutes(transport_type::BUS, 0, 0, 12, 0), Routes::NO_WAY);
	CHECK_EQUAL(routes.ride_minutes(transport_type::TRAIN, 0, 0, 12, 0), Routes(town).ride_minutes(transport_type::TRAIN, 0, 0, 12, 0));
	CHECK_EQUAL(routes.how_far(0, 0, 12, 0), 12.0); // over the grass beside it
	routes.close_roads({ false, false });
	CHECK_EQUAL(routes.how_far(0, 0, 12, 0), 12.0);
	CHECK_EQUAL(routes.drive_minutes(0, 0, 12, 0), 3u);
}

TEST("closures: where two roads run along the same squares, closing one leaves the other")
{
	scenario town = town_with({ road("Fast", { { 0, 0 }, { 12, 0 } }, 0), road("Slow", { { 0, 0 }, { 12, 0 } }, 12) });
	Routes routes(town);
	CHECK_EQUAL(routes.drive_minutes(0, 0, 12, 0), 3u);
	routes.close_roads({ true, false });
	CHECK_EQUAL(routes.drive_minutes(0, 0, 12, 0), 6u);
	CHECK(!routes.along_a_closed_road(3, 0, 4, 0));
	routes.close_roads({ true, true });
	CHECK_EQUAL(routes.drive_minutes(0, 0, 12, 0), Routes::NO_WAY);
	CHECK(routes.along_a_closed_road(3, 0, 4, 0) && routes.along_a_closed_road(4, 0, 3, 0) && !routes.along_a_closed_road(4, 0, 4, 1));
}

TEST("closures: people on foot cross a closed road but do not go along it")
{
	scenario town = town_with({ road("Closed", { { 0, 5 }, { 20, 5 } }), road("Across", { { 10, 0 }, { 10, 10 } }) });
	town.grid_size = 21;
	town.buildings = { building_at(4, 6), building_at(16, 6) };
	Routes routes(town);
	routes.close_roads({ true, false });
	std::mt19937 random(1);
	size_t along = 0;
	CHECK_EQUAL(steps_to(routes, 10, 0, 10, 10, random, along), 10u);  // straight over
	CHECK_EQUAL(steps_to(routes, 4, 6, 16, 6, random, along), 12u);    // over the grass from door to door
	CHECK_EQUAL(steps_to(routes, 4, 5, 16, 5, random, along), 14u);    // off the road, along beside it, and on again
	CHECK_EQUAL(steps_to(routes, 16, 6, 4, 2, random, along), 16u);
	CHECK_EQUAL(along, 0u);
}

TEST("closures: on any roads, with any of them closed, everyone arrives without going along one")
{
	std::mt19937 random(11);
	auto pick = [&](uint32_t limit) { return (uint32_t)(random() % limit); };
	const uint32_t SIZE = 14;
	size_t walks = 0, over_open_ground = 0, hemmed_in = 0;
	for (int round = 0; round < 80; round++)
	{
		scenario town = town_with({});
		town.grid_size = SIZE;
		uint32_t x = pick(SIZE), y = pick(SIZE);
		for (int i = 0; i < 3 + round % 7; i++)
		{
			uint32_t to_x = pick(SIZE), to_y = pick(SIZE);
			std::vector<road_point> points{ { x, y } };
			if (to_x != x) points.push_back({ to_x, y });
			if (to_y != y) points.push_back({ to_x, to_y });
			if (points.size() < 2) continue;
			town.roads.push_back(road(std::to_string(i), points));
			x = to_x;
			y = to_y;
		}
		for (int i = 0; i < 6; i++) town.buildings.push_back(building_at(i * 2 + pick(2), pick(SIZE)));
		if (round % 2) for (int i = 0; i < 3; i++)
		{
			const auto& points = town.roads[pick((uint32_t)town.roads.size())].points;
			town.doors.push_back({ { town.buildings[i].x, town.buildings[i].y }, points[pick((uint32_t)points.size())] });
		}
		Routes routes(town, round % 3 ? route_memory::USUAL_MOST : 1);
		std::vector<bool> closed;
		for (size_t i = 0; i < town.roads.size(); i++) closed.push_back(pick(3) == 0);
		routes.close_roads(closed);

		for (auto& there : town.buildings)
		{
			// who can get there at all without going along a closed road, going anywhere else they like
			std::vector<bool> can(SIZE * SIZE, false);
			std::queue<uint32_t> to_do;
			can[there.y * SIZE + there.x] = true;
			to_do.push(there.y * SIZE + there.x);
			while (!to_do.empty())
			{
				uint32_t here_x = to_do.front() % SIZE, here_y = to_do.front() / SIZE;
				to_do.pop();
				auto reach = [&](uint32_t to_x, uint32_t to_y)
				{
					if (to_x >= SIZE || to_y >= SIZE || can[to_y * SIZE + to_x] || routes.along_a_closed_road(here_x, here_y, to_x, to_y)) return;
					can[to_y * SIZE + to_x] = true;
					to_do.push(to_y * SIZE + to_x);
				};
				reach(here_x - 1, here_y); reach(here_x + 1, here_y); reach(here_x, here_y - 1); reach(here_x, here_y + 1);
			}
			for (uint32_t from = 0; from < SIZE * SIZE; from++)
			{
				size_t along = 0;
				CHECK(steps_to(routes, from % SIZE, from / SIZE, there.x, there.y, random, along) < 9999);
				if (can[from]) CHECK_EQUAL(along, 0u);
				else hemmed_in += along;
				Routes::heading mind;
				routes.walk_towards(from % SIZE, from / SIZE, there.x, there.y, mind);
				over_open_ground += mind.has_left_the_roads();
				CHECK(!mind.has_left_the_roads());
				walks++;
			}
		}
		routes.close_roads(std::vector<bool>(town.roads.size(), false));
		Routes fresh(town);
		for (uint32_t from = 0; from < SIZE * SIZE; from += 5) for (auto& there : town.buildings)
		{
			CHECK_EQUAL(routes.how_far(from % SIZE, from / SIZE, there.x, there.y), fresh.how_far(from % SIZE, from / SIZE, there.x, there.y));
			CHECK_EQUAL(routes.drive_minutes(from % SIZE, from / SIZE, there.x, there.y), fresh.drive_minutes(from % SIZE, from / SIZE, there.x, there.y));
		}
	}
	CHECK(over_open_ground > 1000 && over_open_ground < walks);
	CHECK(hemmed_in > 0); // at a crossroads of two closed roads, say, and then as little of it as will do
}

TEST("closures: the roads as they were are kept for as long as somebody holds them, and no longer")
{
	Routes routes(town_with({ road("A", { { 0, 0 }, { 12, 0 } }), road("B", { { 0, 0 }, { 0, 9 } }) }));
	std::shared_ptr<const road_network> held = routes.roads_for(road_user::FOOT);
	std::weak_ptr<const road_network> as_laid = held, second;
	CHECK_EQUAL(held->version(), 0u);
	routes.close_roads({ true, false });
	second = routes.roads_for(road_user::FOOT);
	std::set<uint32_t> versions{ 0, second.lock()->version() };
	routes.close_roads({ false, false });
	CHECK(second.expired());
	CHECK(!as_laid.expired());
	CHECK(held->all_open());
	held = nullptr;
	CHECK(as_laid.expired());
	versions.insert(routes.roads_for(road_user::FOOT)->version());
	CHECK_EQUAL(versions.size(), 3u);
}

namespace
{
	// A ring of streets with one across the middle, houses round it, work and a pub, buses round part of it and cars.
	scenario busy_town()
	{
		scenario town = town_with({ road("North", { { 4, 4 }, { 34, 4 } }), road("South", { { 4, 34 }, { 34, 34 } }), road("West", { { 4, 4 }, { 4, 34 } }),
			road("East", { { 34, 4 }, { 34, 34 } }), road("Middle", { { 4, 19 }, { 34, 19 } }), road("Spine", { { 19, 4 }, { 19, 34 } }) });
		town.people = 200;
		town.cars.owned = 0.8;
		town.travel.walk_with_purpose = true;
		town.travel.leave_early_for_work = town.travel.leave_in_time = true;
		for (uint32_t i = 0; i < 26; i++)
		{
			town.buildings.push_back(building_at(6 + i, 5, building_type::HOUSE, 4));
			town.buildings.push_back(building_at(6 + i, 20, building_type::HOUSE, 4));
		}
		town.buildings.push_back(building_at(30, 33, building_type::GENERIC_WORK, 120));
		town.buildings.back().staff = 100;
		town.buildings.push_back(building_at(8, 33, building_type::PUB, 60));
		town.buildings.push_back(building_at(33, 12, building_type::SUPERMARKET, 60));
		town.stations = { { { transport_type::BUS }, 7, 3, 0, 100 }, { { transport_type::BUS }, 28, 3, 0, 100 }, { { transport_type::BUS }, 35, 28, 0, 100 },
			{ { transport_type::BUS }, 24, 35, 0, 100 }, { { transport_type::BUS }, 9, 18, 0, 100 } };
		town.lines = { { "Circle", transport_type::BUS, 0, 0, 0, true, { 0, 1, 2, 3, 4 } }, { "There and back", transport_type::BUS, 0, 0, 0, false, { 1, 2, 3 } } };
		join_roads(town);
		return town;
	}

	// Follows a town minute by minute, checking that nothing jumps, buses stay on the roads, and nobody sets out along a
	// closed road. Whoever was on one when it closed has a little time to get off it.
	struct watched
	{
		Simulation simulation;
		scenario town;
		std::vector<std::pair<uint32_t, uint32_t>> people, vehicles;
		size_t jumps = 0, off_the_road = 0, along_closed = 0, bus_along_closed = 0, walked = 0;

		watched(const simulation_options& options) : simulation(options), town(options.town) {}

		static uint32_t moved(std::pair<uint32_t, uint32_t> from, std::pair<uint32_t, uint32_t> to)
		{
			return (uint32_t)(std::abs((int)from.first - (int)to.first) + std::abs((int)from.second - (int)to.second));
		}

		void minute(bool settled)
		{
			simulation.step();
			std::vector<size_t> all = simulation.transport.vehicles();
			size_t buses = all.size();
			for (auto& car : simulation.cars.all()) all.push_back(car.place);
			for (size_t i = 0; i < all.size(); i++)
			{
				const Places::building& here = simulation.places.at(all[i]);
				std::pair<uint32_t, uint32_t> now(here.x, here.y);
				if (vehicles.size() <= i) vehicles.push_back(now);
				bool fetched_home = i >= buses && simulation.minute_of_day() == 4 * 60 + 1;
				//a vehicle does at most four squares a minute, and turning a corner between two squares can add one each way
				if (!fetched_home) jumps += moved(vehicles[i], now) > 6;
				if (i < buses)
				{
					//each stop is one square from its road
					bool at_a_stop = std::any_of(town.stations.begin(), town.stations.end(), [&](auto& stop) { return stop.x == now.first && stop.y == now.second; });
					off_the_road += !at_a_stop && road_at(town, { now.first, now.second }, road_user::BUS) == nullptr;
					bool straight = now.first == vehicles[i].first || now.second == vehicles[i].second;
					if (settled && straight && now != vehicles[i])
					{
						auto [x, y] = vehicles[i];
						uint32_t to_x = x < now.first ? x + 1 : x > now.first ? x - 1 : x, to_y = y < now.second ? y + 1 : y > now.second ? y - 1 : y;
						bus_along_closed += simulation.routes.along_a_closed_road(x, y, to_x, to_y);
					}
				}
				vehicles[i] = now;
			}
			people.resize(simulation.agents.size(), { 0, 0 });
			for (size_t i = 0; i < people.size(); i++)
			{
				std::pair<uint32_t, uint32_t> now = simulation.agents[i]->get_location();
				if (simulation.agents[i]->get_task_state() == Agent::task_state::TRANSIT && moved(people[i], now) == 1 && simulation.agents[i]->get_inside() == NOWHERE)
				{
					walked++;
					if (settled) along_closed += simulation.routes.along_a_closed_road(people[i].first, people[i].second, now.first, now.second);
				}
				people[i] = now;
			}
		}
		void run(int minutes, int settling = 0) { for (int i = 0; i < minutes; i++) minute(i >= settling); }
	};
}

TEST("closures: a town with none planned, or none that ever comes, runs exactly as before")
{
	simulation_options options;
	options.seed = 4;
	options.town = busy_town();
	//one after the other, as they share the random numbers
	auto everywhere = [&]
	{
		Simulation simulation(options);
		std::vector<std::pair<unsigned int, unsigned int>> seen;
		for (int minute = 0; minute < 1000; minute++)
		{
			simulation.step();
			for (auto& agent : simulation.agents) seen.push_back(agent->get_location());
		}
		return seen;
	};
	auto plain = everywhere();
	options.town.changes = { { change_type::ROAD_CLOSES, 100000000, "Middle" }, { change_type::ROAD_REOPENS, 300, "North" } }; // which is open already
	CHECK_EQUAL(check_scenario(options.town), "");
	CHECK(plain == everywhere());
}

TEST("closures: roads close and reopen in a running town, and nobody is stranded, jumps or breaks the rule")
{
	for (bool purposeful : { true, false })
	{
		simulation_options options;
		options.seed = 9;
		options.town = busy_town();
		options.town.travel.walk_with_purpose = purposeful;
		//in the rush hour, so that people are walking, driving, waiting and riding at the time
		options.town.changes = { { change_type::ROAD_REOPENS, 1440 + 600, "East" }, { change_type::ROAD_CLOSES, 520, "East" }, { change_type::ROAD_CLOSES, 520, "Middle" },
			{ change_type::ROAD_REOPENS, 1440 + 600, "Middle" } };
		CHECK_EQUAL(check_scenario(options.town), "");
		watched town(options);
		town.run(520);
		size_t journeys = town.simulation.cars.journeys();
		CHECK_EQUAL(town.simulation.transport.stops_served(0), 5u);
		town.run(1440 + 600 - 520, 60);
		CHECK_EQUAL(town.along_closed, 0u);
		CHECK_EQUAL(town.bus_along_closed, 0u);
		CHECK_EQUAL(town.off_the_road, 0u);
		CHECK_EQUAL(town.jumps, 0u);
		CHECK(town.walked > 500);
		CHECK(town.simulation.cars.journeys() > journeys);
		CHECK(town.simulation.movement().walks_over_open_ground() > 0); // from the houses on Middle
		CHECK(town.simulation.cars.not_driven() > 0);
		CHECK_EQUAL(town.simulation.transport.disrupted().stops_missed, 3u); // the one on East by each line, and the one on Middle
		CHECK_EQUAL(town.simulation.transport.stops_served(0), 3u);
		CHECK(town.simulation.transport.running(1));

		town.run(600);
		CHECK_EQUAL(town.jumps, 0u);
		CHECK_EQUAL(town.off_the_road, 0u);
		CHECK_EQUAL(town.simulation.transport.stops_served(0), 5u);
		CHECK_EQUAL(town.simulation.transport.stops_served(1), 3u);
		std::set<std::pair<uint32_t, uint32_t>> stops_seen;
		size_t still = 0;
		std::vector<std::pair<uint32_t, uint32_t>> were = town.vehicles;
		for (int i = 0; i < 120; i++)
		{
			town.minute(true);
			for (size_t bus = 0; bus < town.simulation.transport.vehicles().size(); bus++) stops_seen.insert(town.vehicles[bus]);
			if (i == 7) for (size_t bus = 0; bus < town.simulation.transport.vehicles().size(); bus++) still += were[bus] == town.vehicles[bus];
		}
		CHECK_EQUAL(still, 0u); // every bus is running again
		for (auto& stop : options.town.stations) CHECK(stops_seen.count({ stop.x, stop.y }) == 1);
	}
}

TEST("closures: a line whose stops are cut off from one another stops running, and its riders get off")
{
	simulation_options options;
	options.seed = 2;
	options.town = busy_town();
	options.town.cars.owned = 0;
	options.town.stations = { { { transport_type::BUS }, 7, 3, 0, 100 }, { { transport_type::BUS }, 28, 35, 0, 100 } };
	options.town.lines = { { "Across", transport_type::BUS, 0, 0, 0, false, { 0, 1 } } };
	for (std::string name : { "West", "East", "Spine" })
	{
		options.town.changes.push_back({ change_type::ROAD_CLOSES, 525, name });
		options.town.changes.push_back({ change_type::ROAD_REOPENS, 900, name });
	}
	watched town(options);
	auto aboard = [&]
	{
		size_t count = 0;
		for (size_t bus : town.simulation.transport.vehicles()) count += town.simulation.places.at(bus).inside.size();
		return count;
	};
	size_t riders = 0;
	for (int i = 0; i < 525; i++) { town.minute(true); riders += aboard(); }
	CHECK(riders > 0);
	CHECK(town.simulation.transport.running(0));
	town.run(60);
	CHECK(!town.simulation.transport.running(0));
	CHECK_EQUAL(town.simulation.transport.disrupted().lines_suspended, 1u);
	CHECK_EQUAL(aboard(), 0u);
	town.run(315);
	CHECK_EQUAL(aboard(), 0u);
	CHECK_EQUAL(town.jumps, 0u);
	CHECK_EQUAL(town.off_the_road, 0u);
	town.run(1440);
	CHECK(town.simulation.transport.running(0));
	CHECK_EQUAL(town.jumps, 0u);
	CHECK_EQUAL(town.off_the_road, 0u);
	size_t riding_again = 0;
	for (int i = 0; i < 1440; i++) { town.minute(true); riding_again += aboard(); }
	CHECK(riding_again > 0);
}

TEST("closures: someone part of the way along a road when it closes finishes the stretch before turning")
{
	simulation_options options;
	options.town = town_with({ road("Closing", { { 2, 5 }, { 22, 5 } }), road("Up", { { 12, 5 }, { 12, 0 }, { 30, 0 }, { 30, 5 } }), road("On", { { 22, 5 }, { 30, 5 } }) });
	options.town.people = 10;
	options.town.lines.clear();
	options.town.behaviour = behaviour_model::TIMETABLE;
	options.town.travel.walk_with_purpose = true;
	options.town.travel.pause_every = 0;
	options.town.buildings = { building_at(2, 6, building_type::HOUSE, 10), building_at(30, 6, building_type::GENERIC_WORK, 20) };
	options.town.buildings.back().staff = 20;
	options.town.cars.owned = 0;
	join_roads(options.town);

	//first to see when somebody is part of the way along, and then the same again with it closing then
	Simulation before(options);
	int when = -1;
	size_t who = 0;
	for (int minute = 0; minute < 1440 && when < 0; minute++)
	{
		before.step();
		for (size_t i = 0; i < before.agents.size(); i++)
		{
			if (before.agents[i]->get_location() == std::make_pair(7u, 5u) && before.agents[i]->get_target_location().first == 30) { when = minute + 1; who = i; }
		}
	}
	CHECK(when > 0);
	options.town.changes = { { change_type::ROAD_CLOSES, (uint32_t)when, "Closing" } };
	Simulation simulation(options);
	for (int minute = 0; minute < when; minute++) simulation.step();
	CHECK(simulation.agents[who]->get_location() == std::make_pair(7u, 5u));
	size_t along = 0, up = 0;
	for (int minute = 0; minute < 40; minute++)
	{
		auto [x, y] = simulation.agents[who]->get_location();
		simulation.step();
		auto [now_x, now_y] = simulation.agents[who]->get_location();
		bool closed = simulation.routes.along_a_closed_road(x, y, now_x, now_y);
		along += closed;
		if (closed) CHECK(now_x <= 12);
		up += now_y == 0;
	}
	CHECK_EQUAL(along, 5u); // to the junction, which was the end of it
	CHECK(up > 10);
	CHECK(simulation.agents[who]->get_inside() == 1);
}
