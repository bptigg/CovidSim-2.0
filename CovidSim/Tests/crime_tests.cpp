#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <sstream>

#include "harness.h"

#include "Crime.h"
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

namespace
{
	// A town made for its traits only, with everybody this age and in this house or none.
	Crime traits_town(uint32_t age, int house, double uneven)
	{
		scenario town;
		town.crime.uneven = uneven;
		population_plan population;
		population.houses = { 0 };
		person_plan person;
		person.age = age;
		person.house = house;
		population.people.assign(20000, person);
		return Crime(town, Places(), population, 5);
	}
}

TEST("crime: pressure only adds to what people would have done anyway")
{
	double rates[crime_settings::DRAWN] = { 0.02, 0.03, 0.01, 0.01, 0.01, 0.02, 0.01, 0.01 };
	double pushed[crime_settings::DRAWN] = { 0.05, 0.02, 0, 0.04, 0, 0, 0.03, 0.01 };
	double none[crime_settings::DRAWN] = {};
	size_t baseline = 0, lost = 0, added = 0, nothing = 0;
	for (uint32_t person = 0; person < 1000; person++)
	{
		for (uint32_t day = 0; day < 100; day++)
		{
			auto alone = crime_today(rates, none, 3, person, day), both = crime_today(rates, pushed, 3, person, day);
			nothing += crime_today(none, none, 3, person, day).has_value();
			if (alone)
			{
				baseline++;
				lost += !both || both->what != alone->what || both->minute_of_day != alone->minute_of_day || both->pressed;
				CHECK(!alone->pressed && alone->minute_of_day < 1440);
			}
			else added += both.has_value() && both->pressed;
		}
	}
	CHECK(baseline > 11000 && baseline < 13000);
	CHECK(added > 12000);
	CHECK_EQUAL(lost, 0u);
	CHECK_EQUAL(nothing, 0u);
}

TEST("crime: who is inclined to offend comes from the seed alone, and averages out")
{
	for (double uneven : { 0.0, 0.5 })
	{
		double baseline = 0, hardship = 0;
		size_t willing = 0;
		for (uint32_t person = 0; person < 100000; person++)
		{
			crime_traits traits = traits_of(9, person, uneven);
			baseline += traits.baseline;
			hardship += traits.minds_hardship;
			willing += traits.willingness > 0.67;
			if (uneven == 0) CHECK_EQUAL(traits.baseline, 1.0);
		}
		CHECK(std::abs(baseline / 100000 - 1) < 0.02);
		CHECK(std::abs(hardship / 100000 - 0.5) < 0.01);
		CHECK(willing > 11500 && willing < 13500); //one in eight
	}
	Crime housed = traits_town(40, 0, 0.5), homeless = traits_town(70, NOWHERE, 0.5), children = traits_town(12, 0, 0.5);
	for (size_t i = 0; i < 20000; i++)
	{
		CHECK_EQUAL(housed.willingness(i), homeless.willingness(i));
		CHECK_EQUAL(housed.baseline_of(i), homeless.baseline_of(i));
		CHECK_EQUAL(children.willingness(i), 0.0);
		CHECK_EQUAL(children.baseline_of(i), 0.0);
	}
}

TEST("crime: a burglar chooses a home first, and only then is put off by someone being in")
{
	auto goes = [](int occupied, int homes)
	{
		std::vector<crime_target> there;
		for (uint32_t id = 0; id < (uint32_t)homes; id++) there.push_back({ id, 1, (int)id < occupied ? 0.3 : 1 });
		double went = 0;
		for (uint32_t offender = 0; offender < 40000; offender++)
		{
			auto chosen = choose_target(there, offender * 7919, 2);
			CHECK(chosen.has_value());
			went += chosen && goes_ahead(4, offender, 2, chosen->go);
			//neither the order of the list nor another home leaving changes the choice
			std::vector<crime_target> turned(there.rbegin(), there.rend());
			CHECK_EQUAL(choose_target(turned, offender * 7919, 2)->id, chosen->id);
			turned.erase(turned.begin() + (turned.front().id == chosen->id ? 1 : 0));
			CHECK_EQUAL(choose_target(turned, offender * 7919, 2)->id, chosen->id);
		}
		return went / 40000;
	};
	CHECK_EQUAL(goes(0, 4), 1.0);
	CHECK(std::abs(goes(2, 4) - 0.65) < 0.02);
	CHECK(std::abs(goes(4, 4) - 0.3) < 0.02);
	CHECK(!choose_target({}, 1, 1).has_value());
	CHECK_EQUAL(put_off_by(0, 2), 1.0);
	CHECK_EQUAL(put_off_by(2, 2), 0.5);
	CHECK_EQUAL(put_off_by(50, 0), 1.0);
}

TEST("crime: a report is drawn once, so reporting less never adds one, and with nobody to tell it stops")
{
	size_t recorded = 0;
	for (uint32_t offender = 0; offender < 10000; offender++)
	{
		crime_stage low = how_far(true, 1, offender, 3, 0.3, 0.8, true), high = how_far(true, 1, offender, 3, 0.6, 0.8, true);
		CHECK(low <= high);
		recorded += low == crime_stage::RECORDED;
		CHECK(how_far(true, 1, offender, 3, 1, 1, false) == crime_stage::DISCOVERED);
		CHECK(how_far(false, 1, offender, 3, 1, 1, true) == crime_stage::HIDDEN);
	}
	CHECK(recorded > 2200 && recorded < 2600); //0.3 x 0.8
}

TEST("crime: only a rule that someone otherwise keeps, and fear does not keep for them, can be broken")
{
	const uint8_t MASKS = 1 << (int)choice::MASKS, MIXING = 1 << (int)choice::NO_MIXING, HOME = 1 << (int)choice::STAY_AT_HOME;
	const uint8_t ALL = MASKS | MIXING | HOME;
	size_t broke[3] = {};
	for (uint32_t person = 0; person < 3000; person++)
	{
		CHECK(!rule_to_break(1, person, 2, 0, ALL, 0));
		CHECK(!rule_to_break(1, person, 2, ALL, 0, 0));
		CHECK(!rule_to_break(1, person, 2, ALL, ALL, ALL));
		CHECK(!rule_to_break(1, person, 2, MIXING, ALL, MIXING));
		auto rule = rule_to_break(1, person, 2, ALL, ALL, 0);
		CHECK(rule && *rule != choice::NO_MIXING); //they would still be at home
		if (rule) broke[(size_t)*rule]++;
		CHECK(rule_to_break(1, person, 2, ALL, MIXING, 0) == choice::NO_MIXING);
	}
	CHECK(broke[(size_t)choice::MASKS] > 1300 && broke[(size_t)choice::STAY_AT_HOME] > 1300);
}
