#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <sstream>

#include "harness.h"

#include "Editor.h"
#include "EditorCommands.h"
#include "Scenario.h"

using harness::temp_file;

TEST("crime: every setting survives being saved, opened, scripted and undone")
{
	const std::vector<std::pair<std::string, std::string>> changes = {
		{ "crime.rates", "0.1,0.11,0.12,0.13,0.14,0.15,0.16,0.17" }, { "crime.reports", "0.21,0.22,0.23,0.24,0.25,0.26,0.27,0.28" },
		{ "crime.writes_down", "0.31,0.32,0.33,0.34,0.35,0.36,0.37,0.38" }, { "crime.reports_arson", "0.41" }, { "crime.uneven", "0.42" },
		{ "crime.by_approval", "43" }, { "crime.by_hardship", "44" }, { "crime.by_friends", "45" }, { "crime.hardship_at", "46" },
		{ "crime.friends_for", "47" }, { "crime.reach", "48" }, { "crime.near", "49" }, { "crime.someone_in", "0.51" },
		{ "crime.about_halves", "52" }, { "crime.staff_halve", "53" }, { "crime.staff_notice", "0.54" }, { "crime.victim_sees", "0.55" },
		{ "crime.other_sees", "0.56" }, { "crime.gathering", "57" }, { "crime.arson", "0.58" }, { "crime.sleeps_from", "59" },
		{ "crime.sleeps_until", "61" }, { "crime.offences", "on" },
	};
	scenario_editor editor;
	editor.start(scenario());
	std::ostringstream out;
	for (auto& [name, value] : changes) CHECK_EQUAL(run_command(editor, "set " + name + " " + value, out), "");

	std::string path = temp_file("covidsim_crime.cvsn");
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

	for (size_t i = 0; i < changes.size(); i++) CHECK_EQUAL(run_command(editor, "undo", out), "");
	CHECK(editor.town() == scenario());
}

TEST("crime: a town that says nothing about it has the file it always had")
{
	std::string path = temp_file("covidsim_crime_layout.cvsn");
	auto bytes = [&](const scenario& town)
	{
		CHECK_EQUAL(save_scenario(town, path), "");
		std::ifstream file(path, std::ios::binary);
		return std::string{ std::istreambuf_iterator<char>(file), {} };
	};
	scenario town;
	std::string without = bytes(town);
	CHECK(without.find("CRIM") == std::string::npos);
	town.crime.offences = true;
	std::string with = bytes(town);
	CHECK(with.find("CRIM") != std::string::npos);
	//tag and length, one switch and how many, three lists of eight and how long, nineteen numbers and how many
	CHECK_EQUAL(with.size() - without.size(), 8u + 2u + 1u + 3u * 8u * 8u + 1u + 19u * 8u);
	std::filesystem::remove(path);
}

TEST("crime: settings that make no sense are refused")
{
	scenario_editor editor;
	editor.start(scenario());
	std::ostringstream out;
	for (const char* nonsense : { "set crime.offences maybe", "set crime.rates 2,0,0,0,0,0,0,0", "set crime.rates 0,0,0,0,0,0,0",
		"set crime.reports 0,0,0,0,0,0,0,-1", "set crime.reach -1", "set crime.gathering 1", "set crime.uneven nan", "set crime.uneven 0.95",
		"set crime.by_friends -1", "set crime.hardship_at 0", "set crime.sleeps_from 1440", "set crime.arson 1.5" })
	{
		if (run_command(editor, nonsense, out).empty()) CHECK_EQUAL(nonsense, "refused");
	}
	CHECK(editor.town() == scenario());
}
