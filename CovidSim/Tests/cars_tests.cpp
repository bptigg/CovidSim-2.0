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
