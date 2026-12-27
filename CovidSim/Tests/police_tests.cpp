#include <algorithm>
#include <cmath>
#include <set>

#include "harness.h"

#include "../Tools/fingerprint.h"
#include "../Tools/setting_kind.h"
#include "Crime.h"
#include "Harm.h"
#include "Governance.h"
#include "Parking.h"
#include "Random.h"
#include "Editor.h"
#include "EditorCommands.h"
#include "Scenario.h"
#include "Simulation.h"
#include "crime_towns.h"

using harness::temp_file;

namespace
{
	// The town of a_town with a police station in it.
	simulation_options a_policed_town(const std::string& station = "place police 3 9")
	{
		simulation_options options = a_town({ measure::MASKS, measure::NO_MIXING, measure::SHUT_HOSPITALITY });
		scenario_editor editor;
		editor.start(options.town);
		std::ostringstream out;
		std::string problem = run_command(editor, station, out);
		if (!problem.empty()) CHECK_EQUAL(station + (": " + problem), "");
		options.town = editor.town();
		return options;
	}

	// Numbers for everything that everyone does over some days.
	uint64_t run_of(const simulation_options& options, int days = 3)
	{
		Simulation simulation(options);
		fingerprint so_far;
		for (int hour = 0; hour < days * 24; hour++)
		{
			for (int minute = 0; minute < 60; minute++) simulation.step();
			so_far.add_everyone(simulation);
		}
		so_far.add_next_draw();
		return so_far.value();
	}
}

TEST("police: a station is placed with two officers and two cells, and is saved, scripted and undone like any place")
{
	scenario_editor editor;
	editor.start(scenario());
	std::ostringstream out;
	CHECK_EQUAL(run_command(editor, "place police 3 3", out), "");
	CHECK_EQUAL(run_command(editor, "place police 5 5 size=small", out), "");
	CHECK_EQUAL(run_command(editor, "place police 7 7 size=large", out), "");
	CHECK_EQUAL(editor.town().buildings.size(), 3u);
	if (editor.town().buildings.size() != 3) return;
	const uint32_t cells[] = { 2, 1, 4 };
	for (size_t i = 0; i < 3; i++)
	{
		const scenario_building& station = editor.town().buildings[i];
		CHECK_EQUAL((int)station.type, 24);
		CHECK_EQUAL(station.capacity, cells[i]);
		CHECK_EQUAL(station.staff, 2u);
	}

	std::string path = temp_file("covidsim_police.cvsn");
	CHECK_EQUAL(save_scenario(editor.town(), path), "");
	scenario loaded;
	CHECK_EQUAL(load_scenario(loaded, path), "");
	CHECK(loaded == editor.town());
	std::filesystem::remove(path);

	scenario_editor copy;
	copy.start(scenario());
	std::istringstream script(write_script(editor.town()));
	for (std::string line; std::getline(script, line);) CHECK_EQUAL(run_command(copy, line, out), "");
	CHECK(copy.town() == editor.town());

	for (int i = 0; i < 3; i++) CHECK_EQUAL(run_command(editor, "undo", out), "");
	CHECK(editor.town() == scenario());
}

TEST("police: a station is always open, never shut, and takes its officers with the cells full")
{
	scenario_editor editor;
	editor.start(scenario());
	std::ostringstream out;
	CHECK_EQUAL(run_command(editor, "place police 3 3 hours=09:00-17:00 staff=2 capacity=2", out), "");
	Places places(editor.town());
	const Places::building& station = places.at(0);
	CHECK(station.always_open());
	CHECK_EQUAL(station.shifts, 3u);
	CHECK_EQUAL(station.built_for, 4u);
	CHECK(station.air.volume_each == air_in(building_type::GENERIC_WORK).volume_each && station.air.air_changes == air_in(building_type::GENERIC_WORK).air_changes);
	CHECK(station.shared_air > 0);
	CHECK(shut_by(station.type) == measure::COUNT);
	CHECK(!masks_worn_in(station));
	CHECK_EQUAL((int)kind_of(places, 0), (int)setting_kind::WORK);

	std::vector<std::shared_ptr<Agent>> people;
	for (int i = 0; i < 6; i++)
	{
		people.push_back(std::make_shared<Agent>());
		people.back()->set_number((uint32_t)i);
		CHECK(places.enter(0, *people.back(), i >= 4));
	}

	Cars cars;
	places.note_who_moves();
	Harm harm(crime_settings(), population_plan(), 1, 1);
	harm.burn(0, 0, 3, places, cars);
	CHECK(!places.at(0).damaged);
	CHECK_EQUAL(places.at(0).inside.size(), 6u);
}

TEST("police: two officers cover eighty hours and every day of the week, and other shifts are as they were")
{
	using DAY = CONSTANTS::DAY_OF_THE_WEEK;
	for (auto [officers, hours] : { std::pair<int, int>{ 2, 80 }, { 4, 128 }, { 6, 144 } })
	{
		scenario_editor editor;
		editor.start(scenario());
		std::ostringstream out;
		for (const std::string& command : { std::string("fill house 0 0 5 9"), std::string("place hospital 15 5 staff=12"),
			std::string("place shop 7 3 staff=6"), "place police 3 9 staff=" + std::to_string(officers) })
		{
			CHECK_EQUAL(run_command(editor, command, out), "");
		}
		scenario town = editor.town();
		town.people = 200;
		rng::set_seed(4);
		Places places(town);
		population_plan population = plan_population(town, places);

		std::vector<const person_plan*> police;
		std::map<size_t, std::multiset<std::pair<uint32_t, int>>> shifts; // those of the workers at each other place
		for (const person_plan& person : population.people)
		{
			if (!person.staff || person.daily_place == NOWHERE) continue;
			if (places.at((size_t)person.daily_place).type == building_type::POLICE) police.push_back(&person);
			else shifts[(size_t)person.daily_place].insert({ person.shift_starts, (int)person.rest_days });
		}
		for (auto& [place, found] : shifts)
		{
			//as it has always been: shifts in turn, and the same two days off for the first of each
			const Places::building& work = places.at(place);
			std::multiset<std::pair<uint32_t, int>> usual;
			for (size_t which = 0; which < found.size(); which++)
			{
				uint32_t starts, ends;
				places.shift_times(place, (uint32_t)(which % work.shifts), starts, ends);
				uint32_t first = (uint32_t)((which / work.shifts) % 7);
				usual.insert({ starts, (1 << first) | (1 << ((first + 1) % 7)) });
			}
			CHECK(found == usual);
		}
		CHECK_EQUAL(police.size(), (size_t)officers);
		int covered = 0;
		std::set<int> days;
		for (int hour = 0; hour < 7 * 24; hour++)
		{
			bool anyone = false;
			for (const person_plan* officer : police)
			{
				anyone = anyone || (!officer->rests_on((DAY)(hour / 24))
					&& between_times(hour % 24 * 60, officer->shift_starts, officer->shift_ends));
			}
			covered += anyone;
			if (anyone) days.insert(hour / 24);
		}
		CHECK_EQUAL(covered, hours);
		CHECK_EQUAL(days.size(), 7u);
	}
}

TEST("police: a station has a staff car park")
{
	std::vector<size_t> spaces;
	for (const char* station : { "place police 3 9", "place police 3 9 staff=4" })
	{
		simulation_options options = a_policed_town(station);
		options.town.parking.limits = true;
		Places places(options.town);
		Parking parking(options.town, places);
		size_t here = 0;
		for (const auto& one : parking.groups()) if (one.kind == parking_kind::STAFF && places.at((size_t)one.place).type == building_type::POLICE) here += one.spaces;
		spaces.push_back(here);
	}
	CHECK(spaces[0] > 0);
	CHECK(spaces[1] > spaces[0]);
}

TEST("police: with police off, a town with a station runs the same with offences on and off")
{
	simulation_options options = a_policed_town();
	simulation_options counted = options;
	crime_settings& crime = counted.town.crime;
	crime.offences = true;
	for (double& rate : crime.rates) rate = 0.125;
	CHECK_EQUAL(run_of(counted), run_of(options));
}
