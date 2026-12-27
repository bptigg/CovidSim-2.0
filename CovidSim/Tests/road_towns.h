#pragma once

// Small towns with roads, and ways to follow what goes on in them minute by minute, for the tests of roads that change.

#include <algorithm>
#include <cstdlib>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "Roads.h"
#include "Simulation.h"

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

	// One long street with a house at one end and work at the other, and people who drive there every weekday. The street is
	// in three parts, so that either end can be closed.
	scenario commuters(uint32_t people = 4)
	{
		scenario town = town_with({ road("Home End", { { 2, 5 }, { 12, 5 } }), road("Middle", { { 12, 5 }, { 60, 5 } }), road("Work End", { { 60, 5 }, { 70, 5 } }) });
		town.grid_size = 72;
		town.people = people;
		town.lines.clear();
		town.behaviour = behaviour_model::TIMETABLE;
		town.travel.walk_with_purpose = town.travel.leave_early_for_work = town.travel.leave_in_time = true;
		town.cars.owned = town.cars.drivers = 1;
		town.cars.second_car = 0;
		town.parking.limits = false; // parking_tests.cpp has those
		town.buildings = { building_at(2, 6, building_type::HOUSE, 10), building_at(70, 6, building_type::GENERIC_WORK, 20) };
		town.buildings.back().staff = 20;
		join_roads(town);
		return town;
	}

	// Follows the cars of a town: every one that stands still has one space, where it is, and none ever jumps.
	struct cars_watched
	{
		Simulation simulation;
		std::vector<std::pair<uint32_t, uint32_t>> were;
		size_t jumps = 0, wrong_spaces = 0, moved_while_parked = 0;

		cars_watched(const simulation_options& options) : simulation(options) { look(); }
		std::pair<uint32_t, uint32_t> car(size_t which = 0) const
		{
			const Places::building& here = simulation.places.at(simulation.cars.all()[which].place);
			return { here.x, here.y };
		}
		void look()
		{
			std::map<std::pair<uint32_t, uint32_t>, uint32_t> standing;
			for (size_t i = 0; i < simulation.cars.all().size(); i++)
			{
				auto now = car(i);
				if (!simulation.cars.all()[i].moving) standing[now]++;
				if (were.size() <= i) were.push_back(now);
				could_be_moved.resize(simulation.cars.all().size());
				bool cleared_away = could_be_moved[i] && minute_was == 4 * 60;
				could_be_moved[i] = simulation.cars.all()[i].no_space; // and then it is moved in the night
				if (!cleared_away) jumps += std::abs((int)were[i].first - (int)now.first) + std::abs((int)were[i].second - (int)now.second) > 6;
				were[i] = now;
			}
			for (uint32_t x = 0; x < 72; x++) for (uint32_t y = 0; y < 72; y++)
			{
				auto here = standing.find({ x, y });
				wrong_spaces += simulation.cars.parking().parked_at(x, y) != (here == standing.end() ? 0 : here->second);
			}
		}
		void step() { minute_was = simulation.minute_of_day(); simulation.step(); look(); }
		std::vector<bool> could_be_moved;
		int minute_was = 0;
		void run_to(int day, int minute) { while (minutes < (day - 1) * 1440 + minute) { step(); minutes++; } }
		int minutes = 0;
	};
}
