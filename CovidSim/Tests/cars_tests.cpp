#include "harness.h"

#include "Editor.h"
#include "EditorCommands.h"
#include "Scenario.h"
#include "Simulation.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <functional>
#include <set>
#include <sstream>

// Cars, and the lifts people give one another. A car keeps whoever is in it away from the people in the street, so
// driving alone is the safest way there is to get about; and it is the smallest and stuffiest room in the model, so
// sharing one is the most dangerous minute for minute. Lifts are the only way a car spreads anything.

namespace
{
	using B = building_type;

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
		return town;
	}

	std::string read_bytes(const std::string& path)
	{
		std::ifstream file(path, std::ios::binary);
		return { std::istreambuf_iterator<char>(file), {} };
	}

	void put_number(std::string& bytes, size_t at, uint32_t value)
	{
		for (int i = 0; i < 4; i++) bytes[at + i] = (char)(uint8_t)(value >> (8 * i));
	}

	uint32_t get_number(const std::string& bytes, size_t at)
	{
		uint32_t value = 0;
		for (int i = 0; i < 4; i++) value |= (uint32_t)(uint8_t)bytes[at + i] << (8 * i);
		return value;
	}

	// The same file without one of its sections, as a version that had never heard of it would have written it.
	std::string without_section(std::string bytes, const std::string& tag)
	{
		const size_t HEADER = 16, LENGTH_AT = 8, CHECKSUM_AT = 12;
		for (size_t at = HEADER; at < bytes.size();)
		{
			size_t whole = 8 + get_number(bytes, at + 4);
			if (bytes.compare(at, 4, tag) == 0) bytes.erase(at, whole);
			else at += whole;
		}
		put_number(bytes, LENGTH_AT, (uint32_t)(bytes.size() - HEADER));
		put_number(bytes, CHECKSUM_AT, 0);
		uint32_t crc = 0xFFFFFFFFu;
		for (unsigned char byte : bytes)
		{
			crc ^= byte;
			for (int bit = 0; bit < 8; bit++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1)));
		}
		put_number(bytes, CHECKSUM_AT, ~crc);
		return bytes;
	}
}

TEST("cars: how many there are and how they are used can be set and saved")
{
	scenario town;
	const std::vector<std::pair<std::string, std::string>> SETTINGS = {
		{ "cars.owned", "0.6" }, { "cars.second_car", "0.3" }, { "cars.drivers", "0.7" }, { "cars.seats", "4" },
		{ "cars.speed", "30" }, { "cars.furthest_walk", "15" }, { "cars.family_lifts", "0.4" },
		{ "cars.friend_lifts", "0.1" }, { "cars.out_of_their_way", "25" } };
	for (auto& [name, value] : SETTINGS)
	{
		CHECK_EQUAL(change_scenario(town, name, value), "");
		CHECK(describe_scenario(town).find(name + " = " + value + "\n") != std::string::npos);
	}

	std::string path = harness::temp_file("covidsim_cars.cvsn");
	CHECK_EQUAL(save_scenario(town, path), "");
	scenario loaded;
	CHECK_EQUAL(load_scenario(loaded, path), "");
	CHECK(loaded == town);
	CHECK_EQUAL(loaded.cars.owned, 0.6);
	CHECK_EQUAL(loaded.cars.seats, 4u);
	CHECK_EQUAL(loaded.cars.out_of_their_way, 25u);
	std::filesystem::remove(path);
}

TEST("cars: a file from before there were cars still loads, and has none")
{
	std::string path = harness::temp_file("covidsim_before_cars.cvsn");
	scenario town;
	town.cars.owned = 0.6;
	CHECK_EQUAL(save_scenario(town, path), "");
	std::string bytes = read_bytes(path);
	std::string older = without_section(bytes, "CARS");
	CHECK(older.size() < bytes.size()); // there was such a section to take out
	std::ofstream(path, std::ios::binary) << older;

	scenario loaded;
	CHECK_EQUAL(load_scenario(loaded, path), "");
	CHECK_EQUAL(loaded.cars.owned, 0.0);
	CHECK_EQUAL(loaded.name, town.name);
	std::filesystem::remove(path);
}

TEST("cars: settings that make no sense are refused")
{
	const std::vector<std::function<void(scenario&)>> mistakes = {
		[](scenario& t) { t.cars.owned = 1.1; },
		[](scenario& t) { t.cars.owned = std::nan(""); },
		[](scenario& t) { t.cars.second_car = -0.1; },
		[](scenario& t) { t.cars.drivers = 2; },
		[](scenario& t) { t.cars.seats = 0; },
		[](scenario& t) { t.cars.seats = 100; },
		[](scenario& t) { t.cars.speed = 0; },
		[](scenario& t) { t.cars.speed = std::nan(""); },
		[](scenario& t) { t.cars.furthest_walk = 100000; },
		[](scenario& t) { t.cars.family_lifts = -1; },
		[](scenario& t) { t.cars.friend_lifts = 1.5; },
		[](scenario& t) { t.cars.out_of_their_way = 100000; },
	};
	for (size_t i = 0; i < mistakes.size(); i++)
	{
		scenario town;
		mistakes[i](town);
		if (check_scenario(town).empty()) CHECK_EQUAL("mistake " + std::to_string(i), "refused");
	}
}

namespace
{
	// Sits people two by two, the first of each pair infectious, in places of the kind asked for, and counts how many
	// of the others have caught it half an hour later. Each pair is on its own, so nobody can catch it from anyone else.
	unsigned int caught_in_pairs(const std::function<size_t(Places&, size_t)>& where_a_pair_sits,
		const std::function<void(disease_profile&)>& change_disease, bool keeping_apart = false)
	{
		const size_t PAIRS = 100;
		scenario town = town_from({ "fill house 0 0 19 19" }, 2 * PAIRS);
		change_scenario(town, "ages", "0,0,100,0,0");
		town.disease.infection_chance = 0.01; // very catching, so that half an hour is enough to show it
		change_disease(town.disease);
		simulation_options options;
		options.seed = 81;
		options.town = town;
		Simulation simulation(options);

		std::vector<std::shared_ptr<Agent>> ill;
		for (auto& agent : simulation.agents) simulation.places.leave(*agent);
		for (size_t pair = 0; pair < PAIRS; pair++)
		{
			size_t where = where_a_pair_sits(simulation.places, pair);
			for (size_t i : { 2 * pair, 2 * pair + 1 }) CHECK(simulation.places.enter(where, *simulation.agents[i], false));
			ill.push_back(simulation.agents[2 * pair]);
			ill.back()->set_keeping_apart(keeping_apart);
		}
		simulation.infection->start_them_off(ill);
		for (int minute = 0; minute < 30; minute++) simulation.infection->run_infection(Infection::infection_type::EVERYWHERE);
		return simulation.infection->num_latent();
	}

	size_t in_a_car(Places& places, size_t) { return places.add_car(5); }
	size_t on_a_bus(Places& places, size_t) { return places.add_vehicle(100); }
	size_t at_home(Places&, size_t pair) { return pair; }
}

TEST("cars: no room in the town has worse air than a car")
{
	double in_the_car = shared_air_of(air_in_a_car(), car_settings().seats);
	for (int type = 0; type < (int)B::COUNT; type++)
	{
		for (building_size size : { building_size::SMALL, building_size::MEDIUM, building_size::LARGE })
		{
			double here = shared_air_of(air_in((B)type), usual_capacity((B)type, size));
			if (here >= in_the_car) CHECK_EQUAL(type_name(size) + " " + type_name((B)type), "better aired than a car");
		}
	}
	CHECK(in_the_car > shared_air_of(air_in_a_vehicle(), 100));
}

TEST("cars: half an hour in a car with someone infectious is worse than half an hour at home with them")
{
	auto as_it_is = [](disease_profile&) {};
	unsigned int car = caught_in_pairs(in_a_car, as_it_is), home = caught_in_pairs(at_home, as_it_is);
	std::cout << "    of a hundred people shut in with a case, " << car << " caught it in a car and " << home << " at home\n";
	CHECK(car > 10);
	CHECK(car > 2 * home);
}

TEST("cars: what a car spreads is not scaled up for contacts the model leaves out")
{
	// Everyone in a car is there in the model, so nothing is missing from it that would need making up for. With the
	// scaling taken away altogether a bus spreads nothing, and a car goes on spreading it as before.
	auto unscaled = [](disease_profile& disease) { disease.outside_the_home = 0; };
	CHECK_EQUAL(caught_in_pairs(on_a_bus, unscaled), 0u);
	CHECK(caught_in_pairs(in_a_car, unscaled) > 10);
}

TEST("cars: keeping apart from someone works in a house and not in a car")
{
	auto apart_means_apart = [](disease_profile& disease) { disease.isolation_spread = 0; };
	CHECK_EQUAL(caught_in_pairs(at_home, apart_means_apart, true), 0u);
	CHECK(caught_in_pairs(in_a_car, apart_means_apart, true) > 10);
}
