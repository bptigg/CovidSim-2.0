#include <fstream>
#include <iterator>
#include <sstream>

#include "harness.h"

#include "Editor.h"
#include "EditorCommands.h"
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
