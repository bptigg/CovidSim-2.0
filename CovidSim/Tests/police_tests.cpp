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

namespace
{
	// The street's Crime again, for a town that has police and perhaps a station of theirs.
	void start_policed(street& town, bool station)
	{
		scenario whole = street::options({}).town;
		if (station)
		{
			scenario_building house;
			house.type = building_type::POLICE;
			house.x = house.y = 20;
			house.capacity = house.staff = 2;
			whole.buildings.push_back(house);
		}
		whole.crime = town.settings;
		town.crime = std::make_unique<Crime>(whole, town.simulation.places, town.population, town.seed);
	}

	// Two who do not know one another, or two who do, out of doors together.
	std::pair<size_t, size_t> a_pair(street& town, bool friends)
	{
		std::pair<size_t, size_t> found{ 20, 20 };
		for (size_t me = 0; me < 20 && found.first == 20; me++)
		{
			for (size_t you = 0; you < 20; you++)
			{
				if (you != me && town.friends(me, you) == friends && town.friends(you, me) == friends) { found = { me, you }; break; }
			}
		}
		CHECK(found.first < 20);
		town.outside(found.first, 9, 9);
		town.outside(found.second, 9, 9);
		return found;
	}
}

TEST("police: how often victims drop it and suspects are found is as the chances say, and asking again changes nothing")
{
	struct asked { offence what; bool friends, seen; double withdraws, found; };
	for (const asked& each : { asked{ offence::THEFT, false, false, 0.2, 0.3 }, { offence::ASSAULT, false, true, 0.4, 0.6 },
		{ offence::THEFT, true, true, 0.4, 0.6 } })
	{
		street town;
		town.settings.near = 1000;
		town.settings.injury = 0;
		town.settings.withdraw_known = 2;
		town.settings.found_stranger = 0.6;
		town.settings.found_unseen = 0.3;
		town.settings.victim_sees = each.seen ? 1 : 0;
		town.settings.reports[(size_t)offence::THEFT] = town.settings.reports[(size_t)offence::ASSAULT] = 1;
		auto [me, you] = a_pair(town, each.friends);
		town.start();
		for (uint32_t minute = 0; minute < 20000; minute++) CHECK(town.tries(me, each.what, minute).has_value());
		CHECK_EQUAL(town.crime->records().size(), 20000u);
		if (town.crime->records().size() != 20000) continue;
		size_t withdrawn = 0, found = 0, wrong = 0;
		for (size_t i = 0; i < 20000; i++)
		{
			withdrawn += town.crime->withdraws(i);
			std::optional<uint32_t> suspect = town.crime->identify(i);
			found += suspect.has_value();
			wrong += suspect && *suspect != me;
			wrong += town.crime->identify(i) != suspect || town.crime->withdraws(i) != town.crime->withdraws(i);
		}
		CHECK(std::abs(withdrawn / 20000.0 - each.withdraws) < 0.015);
		CHECK(std::abs(found / 20000.0 - each.found) < 0.015);
		CHECK_EQUAL(wrong, 0u);
	}
}

TEST("police: nobody drops an arson or a theft from a shop, and a record says whether anyone was hurt")
{
	street town;
	town.settings.withdraw = town.settings.withdraw_assault = 1;
	town.settings.arson = 1;
	town.settings.about_halves = 0;
	town.settings.staff_halve = 0;
	town.settings.staff_notice = 1;
	town.settings.effects = true;
	town.settings.injury = 1;
	town.settings.near = 1000;
	town.settings.other_sees = 1;
	town.settings.reports_arson = 1;
	town.settings.reach = 0;
	for (double& chance : town.settings.reports) chance = 1;
	std::vector<size_t> who = town.strangers(3);
	town.lives(who[0], HOME);
	town.lives(who[1], NEXT_DOOR);
	town.inside(who[0], SHOP);
	town.inside(who[1], SHOP, true);
	town.inside(who[2], SHOP);
	town.start();
	CHECK(town.tries(who[0], offence::SHOPLIFTING).has_value());
	CHECK(town.tries(who[0], offence::ASSAULT).has_value());
	town.outside(who[0], 1, 0); //next door's house is all that is within reach of there
	town.outside(who[2], 1, 0); //and somebody to see the fire
	CHECK(town.tries(who[0], offence::DAMAGE).has_value());
	const std::vector<police_record>& records = town.crime->records();
	CHECK_EQUAL(records.size(), 3u);
	if (records.size() != 3) return;
	CHECK(!records[0].injury && records[1].injury);
	CHECK(records[2].arson);
	CHECK(!town.crime->withdraws(0));
	CHECK(town.crime->withdraws(1));
	CHECK(!town.crime->withdraws(2));
}

TEST("police: who really did it changes nothing that the police have of it until they find them")
{
	std::vector<police_record> records[2];
	std::vector<bool> answers[2];
	std::vector<uint32_t> suspects[2];
	for (int other : { 0, 1 })
	{
		street town;
		town.settings.near = 1000;
		town.settings.reports[(size_t)offence::THEFT] = 1;
		town.settings.found_unseen = 0.3;
		std::vector<size_t> who = town.strangers(3);
		for (size_t each : who) town.outside(each, 9, 9);
		size_t offender = who[(size_t)other], victim = who[2];
		town.dead(who[(size_t)(1 - other)]); //so that there is only the one to steal from
		town.start();
		for (uint32_t minute = 0; minute < 500; minute++) CHECK(town.tries(offender, offence::THEFT, minute).has_value());
		CHECK_EQUAL(town.crime->all().back().victim, (int)victim);
		records[other] = town.crime->records();
		for (size_t i = 0; i < records[other].size(); i++)
		{
			std::optional<uint32_t> found = town.crime->identify(i);
			answers[other].push_back(town.crime->withdraws(i));
			answers[other].push_back(found.has_value());
			if (found) suspects[other].push_back(*found);
		}
	}
	CHECK_EQUAL(records[0].size(), 500u);
	CHECK(records[0] == records[1]);
	CHECK(answers[0] == answers[1]);
	CHECK(!suspects[0].empty() && suspects[0] != suspects[1]); //only once found does it show
}

TEST("police: with police on, crime is recorded where there is a station and not where there is none")
{
	for (bool police : { false, true })
	{
		for (bool station : { false, true })
		{
			for (bool governed : { false, true })
			{
				street town;
				town.settings.police = police;
				town.settings.near = 1000;
				town.settings.reports[(size_t)offence::THEFT] = 1;
				auto [me, you] = a_pair(town, false);
				start_policed(town, station);
				crime_view view = town.view();
				const Governance* governance = governed ? view.governance : nullptr;
				crime_view seen{ view.places, view.world, view.cars, view.behaviour, governance, view.approval, view.money, view.agents };
				CHECK(town.crime->attempt(me, offence::THEFT, street::at(NOON), seen).has_value());
				bool recorded = police ? station : governed;
				CHECK_EQUAL(town.crime->anyone_to_tell(governance), recorded);
				CHECK_EQUAL(town.crime->records().size(), recorded ? 1u : 0u);
				CHECK_EQUAL(town.last().reported >= 0, recorded);
			}
		}
	}
}
