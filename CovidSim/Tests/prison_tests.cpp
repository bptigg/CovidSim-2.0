#include <fstream>
#include <iterator>
#include <sstream>

#include "harness.h"

#include "Editor.h"
#include "EditorCommands.h"
#include "Places.h"
#include "Scenario.h"
#include "Simulation.h"

using harness::temp_file;

TEST("prison: every setting survives being saved, opened, scripted and undone")
{
	const std::vector<std::pair<std::string, std::string>> changes = {
		{ "prison.on", "off" }, { "prison.sentence", "1,2,3,4,5,6,7,8" }, { "prison.sentence_arson", "9" },
		{ "prison.sentence_injury", "11" }, { "prison.speed", "12" }, { "prison.shortest", "13" }, { "prison.job_lost", "0.14" },
		{ "prison.places", "150" }, { "prison.outsiders", "16" }, { "prison.staff", "17" }, { "prison.start_infected", "3" },
		{ "prison.cell", "4" }, { "prison.spread", "18" }, { "prison.airing", "19" }, { "prison.close", "21" },
		{ "prison.age_from", "70" }, { "prison.age_to", "80" }, { "prison.pay_after", "0" },
	};
	scenario_editor editor;
	editor.start(scenario());
	std::ostringstream out;
	for (auto& [name, value] : changes)
	{
		if (name == "prison.age_from") CHECK_EQUAL(run_command(editor, "set prison.age_to 80", out), ""); // never above it
		CHECK_EQUAL(run_command(editor, "set " + name + " " + value, out), "");
	}

	std::string path = temp_file("covidsim_prison.cvsn");
	CHECK_EQUAL(save_scenario(editor.town(), path), "");
	scenario loaded;
	CHECK_EQUAL(load_scenario(loaded, path), "");
	CHECK(loaded == editor.town());
	std::filesystem::remove(path);
	//by name as well, so that no two settings share a place
	for (auto& [name, value] : changes)
	{
		if (describe_scenario(loaded).find(name + " = " + value + "\n") == std::string::npos) CHECK_EQUAL(name, value);
	}

	scenario_editor copy;
	copy.start(scenario());
	std::istringstream script(write_script(editor.town()));
	for (std::string line; std::getline(script, line);) CHECK_EQUAL(run_command(copy, line, out), "");
	CHECK(copy.town() == editor.town());

	for (size_t i = 0; i < changes.size() + 1; i++) CHECK_EQUAL(run_command(editor, "undo", out), "");
	CHECK(editor.town() == scenario());
}

TEST("prison: a town that says nothing about it has its usual settings, and switching it off is saved")
{
	scenario town;
	const std::string settings = describe_scenario(town);
	for (const char* line : { "prison.on = on", "prison.sentence = 0,200,20,70,70,70,70,70", "prison.sentence_arson = 210",
		"prison.sentence_injury = 140", "prison.speed = 10", "prison.shortest = 2", "prison.job_lost = 0.67", "prison.places = -1",
		"prison.outsiders = -1", "prison.staff = -1", "prison.start_infected = 0", "prison.cell = 2", "prison.spread = 1",
		"prison.airing = 1", "prison.close = 1", "prison.age_from = 25", "prison.age_to = 64", "prison.pay_after = 1" })
	{
		if (settings.find(line + std::string("\n")) == std::string::npos) CHECK_EQUAL(line, "listed");
	}

	std::string path = temp_file("covidsim_prison_off.cvsn");
	town.crime.prison_on = false;
	CHECK_EQUAL(save_scenario(town, path), "");
	scenario loaded;
	CHECK_EQUAL(load_scenario(loaded, path), "");
	CHECK(!loaded.crime.prison_on);
	std::filesystem::remove(path);
}

TEST("prison: settings that make no sense are refused")
{
	scenario_editor editor;
	editor.start(scenario());
	std::ostringstream out;
	for (const char* nonsense : { "set prison.on maybe", "set prison.sentence 0,0,0,0,0,0,0,-1", "set prison.sentence 0,36501,0,0,0,0,0,0",
		"set prison.sentence_arson -1", "set prison.sentence_injury 36501", "set prison.speed 0", "set prison.speed 1001",
		"set prison.speed nan", "set prison.shortest 0", "set prison.shortest 1.5", "set prison.shortest 366", "set prison.job_lost 1.5",
		"set prison.job_lost -0.1", "set prison.places -2", "set prison.places 1.5", "set prison.outsiders -0.5", "set prison.staff 2.5",
		"set prison.staff nan", "set prison.start_infected -1", "set prison.start_infected 0.5", "set prison.cell 0", "set prison.cell 101",
		"set prison.cell 1.5", "set prison.spread -1", "set prison.spread 1001", "set prison.airing 101", "set prison.close -1",
		"set prison.age_from 65", "set prison.age_to 24", "set prison.age_to 121", "set prison.age_from 25.5", "set prison.pay_after 2",
		"set prison.pay_after 0.5" })
	{
		if (run_command(editor, nonsense, out).empty()) CHECK_EQUAL(nonsense, "refused");
	}
	CHECK(editor.town() == scenario());
	//what the town holds is checked against itself, when both are said
	CHECK_EQUAL(run_command(editor, "set prison.places 10", out), "");
	CHECK(!run_command(editor, "set prison.outsiders 11", out).empty());
	CHECK_EQUAL(run_command(editor, "set prison.outsiders 10", out), "");
	CHECK(!run_command(editor, "set prison.start_infected 11", out).empty());
}

TEST("prison: nobody can put one on the map, or open a file that has one there")
{
	scenario_editor editor;
	editor.start(scenario());
	std::ostringstream out;
	CHECK(!run_command(editor, "place prison 1 1", out).empty());
	CHECK(!run_command(editor, "fill prison 0 0 2 2", out).empty());
	CHECK(editor.town() == scenario());
	CHECK_EQUAL(command_help().find("prison,"), std::string::npos);
	CHECK_EQUAL(command_help().find(", prison"), std::string::npos);
	std::ostringstream key;
	run_command(editor, "key", key);
	CHECK_EQUAL(key.str().find("prison"), std::string::npos);

	//a file with one in: the type byte of a house changed, and the checksum put right
	scenario town;
	town.buildings.push_back(scenario_building());
	std::string path = temp_file("covidsim_prison_placed.cvsn");
	CHECK_EQUAL(save_scenario(town, path), "");
	std::string bytes;
	{
		std::ifstream file(path, std::ios::binary);
		bytes.assign(std::istreambuf_iterator<char>(file), {});
	}
	size_t tag = bytes.find("BLDG");
	CHECK(tag != std::string::npos);
	if (tag == std::string::npos) return;
	CHECK_EQUAL((int)bytes[tag + 12], (int)building_type::HOUSE);
	bytes[tag + 12] = (char)building_type::PRISON;
	uint32_t crc = 0xFFFFFFFFu;
	for (size_t i = 0; i < bytes.size(); i++)
	{
		crc ^= i >= 12 && i < 16 ? 0 : (uint8_t)bytes[i];
		for (int bit = 0; bit < 8; bit++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1)));
	}
	for (int i = 0; i < 4; i++) bytes[12 + i] = (char)(~crc >> (8 * i) & 255);
	std::ofstream(path, std::ios::binary) << bytes;
	scenario loaded;
	std::string problem = load_scenario(loaded, path);
	CHECK(problem.find("prison") != std::string::npos);
	std::filesystem::remove(path);
}

TEST("prison: it is added after every other place, so none changes its number")
{
	scenario_editor editor;
	editor.start(scenario());
	std::ostringstream out;
	for (const char* command : { "place house 0 0", "place police 3 4", "place shop 5 5 staff=2" }) CHECK_EQUAL(run_command(editor, command, out), "");
	Places places(editor.town());
	const std::vector<Places::building> before = places.all();

	size_t prison = places.add_prison(20, 5, 3, 2.0, 0.5, 3, 4);
	CHECK_EQUAL(prison, before.size());
	CHECK_EQUAL(places.count(), before.size() + 1);
	for (size_t i = 0; i < before.size(); i++)
	{
		CHECK_EQUAL((int)places.at(i).type, (int)before[i].type);
		CHECK_EQUAL(places.at(i).x, before[i].x);
		CHECK(!places.at(i).is_a_prison());
	}
	const Places::building& built = places.at(prison);
	CHECK(built.is_a_prison());
	CHECK(!built.is_a_home() && !built.is_a_police_station() && !built.station && !built.vehicle);
	CHECK_EQUAL(built.capacity, 25u);
	CHECK_EQUAL(built.built_for, 20u);
	CHECK_EQUAL(built.x, 3u);
	CHECK_EQUAL(built.y, 4u);
	CHECK(built.always_open());
	CHECK(built.has_room(false));
	CHECK_EQUAL(built.air.volume_each, 15.0);
	CHECK_EQUAL(built.air.air_changes, 6.0);
	CHECK_EQUAL(built.air.close, 0.2);
	CHECK_EQUAL(built.air.one_room_holds, 3u);
	CHECK_EQUAL(built.shared_air, shared_air_of(built.air, 20));
	CHECK_EQUAL(air_in(building_type::PRISON).one_room_holds, 2u);
	CHECK_EQUAL(air_in(building_type::PRISON).air_changes, air_in(building_type::HOSPITAL).air_changes);
	//nothing shuts it
	places.order_shut(prison, true);
	places.damage(prison, true);
	CHECK(!places.at(prison).shut());
}
