#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <sstream>

#include "harness.h"

#include "Editor.h"
#include "EditorCommands.h"
#include "Scenario.h"
#include "Simulation.h"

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

namespace
{
	struct Says : Government //the same thing every day
	{
		orders what;
		explicit Says(const orders& all) : what(all) {}
		orders decide(const situation&) override { return what; }
	};

	// Somewhere with an office, a pub, shops, a school, a park, a hospital and some cars.
	simulation_options a_town(const std::vector<measure>& ordered)
	{
		scenario_editor editor;
		editor.start(scenario());
		std::ostringstream out;
		for (const char* command : { "fill house 0 0 5 9", "place pub 12 5 capacity=60 staff=20", "place supermarket 13 9 capacity=60 staff=9",
			"place shop 7 3 staff=3", "place primary-school 9 9 hours=09:00-15:00", "place work 9 5 staff=40 capacity=40", "place park 11 2",
			"place hospital 15 5 staff=9 capacity=2", "set cars.owned 0.8", "set government rules", "set government.cases_for_level 0,0,0" })
		{
			std::string problem = run_command(editor, command, out);
			if (!problem.empty()) CHECK_EQUAL(command + (": " + problem), "");
		}
		simulation_options options;
		options.seed = 17;
		options.town = editor.town();
		options.town.people = 200;
		orders what;
		for (measure each : ordered) what.in_force[(size_t)each] = true;
		options.government = [what](const government_settings&) { return std::make_unique<Says>(what); };
		return options;
	}
}

TEST("crime: lost pay is counted when crime needs it, with or without approval")
{
	simulation_options options = a_town({ measure::SHUT_HOSPITALITY });
	CHECK(Simulation(options).money == nullptr); //nothing asks for it
	options.town.crime.offences = true;
	Simulation simulation(options);
	CHECK(simulation.money != nullptr);
	CHECK(simulation.approval == nullptr);
	if (simulation.money == nullptr) return;
	for (int minute = 0; minute <= 2 * 1440; minute++) simulation.step();
	size_t staff = 0, pressed = 0;
	for (size_t i = 0; i < simulation.population.people.size(); i++)
	{
		const person_plan& plan = simulation.population.people[i];
		if (!plan.staff || plan.daily_place == NOWHERE || simulation.places.at((size_t)plan.daily_place).type != building_type::PUB) continue;
		staff++;
		pressed += simulation.money->hardship(i) > 0;
	}
	CHECK(staff > 0);
	CHECK(pressed > 0);
}
