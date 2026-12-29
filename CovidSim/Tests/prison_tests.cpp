#include <bit>
#include <fstream>
#include <iterator>
#include <sstream>

#include "../Tools/fingerprint.h"
#include "harness.h"
#include "crime_towns.h"

#include "Air.h"
#include "Editor.h"
#include "EditorCommands.h"
#include "Places.h"
#include "Scenario.h"
#include "Simulation.h"

using harness::temp_file;

namespace
{
	// The town the tests of crime use, with a police station, offences, police and so a prison.
	simulation_options prison_town(const std::vector<measure>& ordered = {})
	{
		simulation_options options = a_town(ordered);
		scenario_building station;
		station.type = building_type::POLICE;
		station.x = 1;
		station.y = 12;
		station.staff = station.capacity = 2;
		options.town.buildings.push_back(station);
		options.town.crime.offences = options.town.crime.police = true;
		return options;
	}

	void set_reports(crime_settings& crime, double chance)
	{
		for (double& report : crime.reports) report = chance;
		crime.reports_arson = chance;
	}

	// Stepped to this hour of the first day, when the hospital's day staff are in.
	void step(Simulation& simulation, uint32_t minutes)
	{
		for (uint32_t i = 0; i < minutes; i++) simulation.step();
	}

	// Has them need a bed from now on, whatever they are ill with.
	void needs_a_bed(Agent& agent, bool needs = true)
	{
		agent.set_needs_care(needs);
		agent.set_ready_for_care(needs);
	}

	size_t the_hospital(const Simulation& simulation)
	{
		for (size_t i = 0; i < simulation.places.count(); i++)
		{
			const Places::building& place = simulation.places.at(i);
			if (place.type == building_type::HOSPITAL && !place.station && !place.vehicle) return i;
		}
		return 0;
	}
}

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

TEST("prison: a town with police has one, with outsiders for its size, inside from the start")
{
	simulation_options options = prison_town();
	Simulation simulation(options);
	CHECK(simulation.prison != nullptr);
	if (simulation.prison == nullptr) return;
	CHECK_EQUAL(simulation.prison->outsiders().size(), 16u);
	const Places::building& building = simulation.places.at(simulation.prison->place());
	CHECK(building.is_a_prison());
	CHECK_EQUAL(building.inside.size(), 16u);
	CHECK_EQUAL(building.built_for, 20u);
	CHECK_EQUAL(building.x, 1u); // at the police station's square
	CHECK_EQUAL(building.y, 12u);
	for (size_t k = 0; k < simulation.prison->outsiders().size(); k++)
	{
		const Agent& outsider = *simulation.prison->outsiders()[k];
		CHECK(outsider.outsider());
		CHECK_EQUAL((size_t)outsider.number(), 200 + k);
		CHECK(outsider.age >= 25 && outsider.age <= 64);
		CHECK(outsider.get_infection_state() == Agent::infection_state::SUCEPTIBLE);
		CHECK_EQUAL(outsider.takes_in(), 1.0);
	}
	CHECK(!simulation.agents[0]->outsider());
	CHECK(simulation.prison->warnings().empty());

	for (int which : { 0, 1, 2 })
	{
		simulation_options none = prison_town();
		if (which == 0) none.town.crime.prison_on = false;
		if (which == 1) none.town.crime.police = false;
		if (which == 2) none.town.crime.offences = false;
		CHECK(Simulation(none).prison == nullptr);
	}
	//1,300 people are two lots of 600, and a scenario may say for itself
	CHECK_EQUAL(size_of_prison(crime_settings(), 1300).places, 40u);
	CHECK_EQUAL(size_of_prison(crime_settings(), 1300).outsiders, 32u);
	CHECK_EQUAL(size_of_prison(crime_settings(), 1300).staff, 10u);
	CHECK_EQUAL(size_of_prison(crime_settings(), 50).places, 20u);
	crime_settings said;
	said.prison_outsiders = 36;
	said.prison_start_infected = 30;
	std::vector<std::string> warnings;
	CHECK_EQUAL(size_of_prison(said, 200, &warnings).outsiders, 20u); // no more than the places
	CHECK_EQUAL(size_of_prison(said, 200).start_infected, 20u);
	CHECK_EQUAL(warnings.size(), 1u);
	simulation_options no_way_in = prison_town();
	no_way_in.town.buildings.pop_back();
	Simulation alone(no_way_in);
	CHECK(alone.prison != nullptr && !alone.prison->warnings().empty());
}

TEST("prison: with no guards and nobody sentenced, the run is the same as with no prison")
{
	for (bool approval : { false, true })
	{
		std::vector<uint64_t> hours[2];
		for (bool on : { false, true })
		{
			simulation_options options = prison_town();
			options.town.approval.on = approval;
			for (double& rate : options.town.crime.rates) rate = 0.1;
			options.town.crime.rates[(size_t)offence::DAMAGE] = 1;
			options.town.crime.about_halves = 0;
			options.town.crime.arson = 0.3;
			options.town.crime.effects = options.town.crime.breaches = true;
			set_reports(options.town.crime, 0);
			options.town.crime.prison_on = on;
			options.town.crime.prison_staff = 0;
			Simulation simulation(options);
			CHECK_EQUAL(simulation.prison != nullptr, on);
			fingerprint so_far;
			for (int hour = 0; hour < 5 * 24; hour++)
			{
				step(simulation, 60);
				so_far.add_everyone(simulation);
				hours[on].push_back(so_far.value());
			}
			//and what was done to whom, and where, which may not show in anyone for days
			for (const true_offence& one : simulation.crime->all())
			{
				for (int part : { (int)one.what, (int)one.offender, one.place, one.victim }) so_far.add((uint64_t)(int64_t)part);
			}
			so_far.add_next_draw();
			hours[on].push_back(so_far.value());
		}
		size_t same = 0;
		while (same < hours[0].size() && hours[0][same] == hours[1][same]) same++;
		CHECK_EQUAL(same, hours[0].size());
	}
}

TEST("prison: the town's counts leave outsiders out")
{
	simulation_options options = prison_town();
	options.town.crime.prison_start_infected = 16;
	for (double& chance : options.town.disease.death_chance.chance) chance = 0.5;
	Simulation simulation(options);
	if (simulation.prison == nullptr) return CHECK(simulation.prison != nullptr);
	Infection& infection = *simulation.infection;
	CHECK_EQUAL(infection.num_infected(), 1u); // the town's first case alone
	size_t wrong = 0;
	for (int minute = 0; minute < 20 * 1440; minute++)
	{
		simulation.step();
		unsigned int well = infection.num_sucept();
		wrong += well > 200 || well + infection.num_latent() + infection.num_infected() + infection.num_recovered() + infection.num_dead() != 200;
	}
	CHECK_EQUAL(wrong, 0u);
	size_t dead = 0, inside_dead = 0, counted = 0;
	for (const auto& outsider : simulation.prison->outsiders())
	{
		if (outsider->get_infection_state() != Agent::infection_state::DEAD) continue;
		dead++;
		inside_dead += outsider->get_inside() != NOWHERE;
	}
	for (const auto& agent : simulation.agents) counted += agent->get_infection_state() == Agent::infection_state::DEAD;
	CHECK(dead > 0);
	CHECK_EQUAL(inside_dead, 0u); // taken away
	CHECK_EQUAL((size_t)infection.num_dead(), counted);
	//and whoever starts the run again keeps the outsiders who are ill
	options.town.disease = disease_profile();
	Simulation again(options);
	again.infection->start_them_off({ again.agents.begin(), again.agents.begin() + 5 });
	CHECK_EQUAL(again.infection->num_infected(), 5u);
	step(again, 60 * 1440 / 2);
	size_t still = 0;
	for (const auto& outsider : again.prison->outsiders()) still += outsider->get_infection_state() == Agent::infection_state::INFECTED;
	CHECK_EQUAL(still, 0u); // they have all got over it, or not, rather than stayed ill for ever
}

TEST("prison: an outsider who needs a bed takes one, with masks, equipment and vaccines about")
{
	simulation_options options = prison_town({ measure::MASKS, measure::HOSPITAL_PPE });
	options.town.government.vaccine_ready = 0;
	options.town.government.vaccine_a_day = 0.5;
	Simulation simulation(options);
	if (simulation.prison == nullptr) return CHECK(simulation.prison != nullptr);
	step(simulation, NOON);
	Agent& outsider = *simulation.prison->outsiders()[0];
	needs_a_bed(outsider);
	step(simulation, 2);
	const size_t hospital = the_hospital(simulation);
	CHECK_EQUAL(outsider.get_inside(), (int)hospital);
	CHECK(outsider.in_hospital());
	CHECK_EQUAL(simulation.infection->num_in_hospital(), 0u);
	step(simulation, 2 * A_DAY);
	CHECK_EQUAL(outsider.get_inside(), (int)hospital);
	needs_a_bed(outsider, false);
	step(simulation, 2);
	CHECK_EQUAL(outsider.get_inside(), (int)simulation.prison->place());
	CHECK(!outsider.in_hospital());
}

TEST("prison: outsiders and townspeople take each other's beds")
{
	simulation_options options = prison_town();
	for (scenario_building& building : options.town.buildings) if (building.type == building_type::HOSPITAL) building.beds = 1;
	Simulation simulation(options);
	if (simulation.prison == nullptr) return CHECK(simulation.prison != nullptr);
	step(simulation, NOON);
	const size_t hospital = the_hospital(simulation), prison = simulation.prison->place();
	Agent& first = *simulation.prison->outsiders()[0];
	Agent& townsperson = *simulation.agents[1];
	needs_a_bed(first);
	step(simulation, 2);
	CHECK_EQUAL(first.get_inside(), (int)hospital);
	CHECK(simulation.places.at(hospital).staff_inside > 0); // who still get in
	needs_a_bed(townsperson);
	step(simulation, 6 * 60);
	CHECK(townsperson.get_inside() != (int)hospital);
	CHECK(simulation.behaviour.had_no_bed(1, 0));
	CHECK(simulation.governance->what_it_knows().in_hospital == 0);
	step(simulation, A_DAY);
	CHECK_EQUAL(simulation.governance->what_it_knows().in_hospital, 0u);
	//a dead outsider frees it
	first.set_infection_state(Agent::infection_state::DEAD);
	needs_a_bed(first, false);
	step(simulation, 1);
	CHECK_EQUAL(first.get_inside(), NOWHERE);
	step(simulation, A_DAY);
	CHECK_EQUAL(townsperson.get_inside(), (int)hospital);
	//and now the townsperson keeps the next outsider out
	Agent& second = *simulation.prison->outsiders()[1];
	needs_a_bed(second);
	step(simulation, 60);
	CHECK_EQUAL(second.get_inside(), (int)prison);
	CHECK_EQUAL(simulation.prison->turned_away(), 1u);
}

namespace
{
	// Homes and an office at one end of a long town and the police station at the other, so that guards have a way to go.
	simulation_options long_town(bool by_bus, bool by_car, bool early)
	{
		scenario_editor editor;
		editor.start(scenario());
		std::ostringstream out;
		std::vector<std::string> commands = { "set grid_size 120", "fill house 0 0 9 4", "place work 5 8 staff=100 capacity=100",
			"place police 115 2 staff=2 capacity=2", "set ages 0,0,100,0,0", "set behaviour timetable",
			std::string("set cars.owned ") + (by_car ? "1" : "0"), std::string("set travel.leave_early_for_work ") + (early ? "on" : "off"),
			"set disease.infection_chance 0", "set crime.offences on", "set crime.police on", "set crime.rates 0,0.001,0,0,0,0,0,0" };
		if (by_bus)
		{
			commands.insert(commands.end(), { "station 5 5 bus staff=0 capacity=200", "station 113 4 bus staff=0 capacity=200",
				"line Long bus colour=2e8b57", "stop Long 5 5", "stop Long 113 4" });
		}
		for (const std::string& command : commands)
		{
			std::string problem = run_command(editor, command, out);
			if (!problem.empty()) CHECK_EQUAL(command + ": " + problem, "");
		}
		simulation_options options;
		options.seed = 5;
		options.town = editor.town();
		options.town.people = 100;
		return options;
	}

	const person_plan& plan_of(const Simulation& simulation, size_t person) { return simulation.population.people[person]; }
}

TEST("prison: five townspeople guard it, and are otherwise the same town")
{
	for (uint32_t seed : { 17u, 18u })
	{
		simulation_options options = prison_town();
		options.seed = seed;
		Simulation with(options);
		options.town.crime.prison_on = false;
		Simulation without(options);
		CHECK_EQUAL(with.population.guards.size(), 5u);
		CHECK_EQUAL(without.population.guards.size(), 0u);
		size_t different = 0, jobs = 0;
		for (size_t i = 0; i < 200; i++)
		{
			const person_plan& now = plan_of(with, i), & before = plan_of(without, i);
			different += now.age != before.age || now.house != before.house || with.behaviour.friends_of(i) != without.behaviour.friends_of(i);
			bool guard = std::binary_search(with.population.guards.begin(), with.population.guards.end(), (uint32_t)i);
			if (!guard) jobs += now.daily_place != before.daily_place || now.staff != before.staff || now.shift_starts != before.shift_starts;
			else
			{
				CHECK(now.staff && now.age >= 18 && now.age <= 64);
				CHECK(with.places.at((size_t)now.daily_place).is_a_police_station());
				CHECK_EQUAL((int)with.places.at((size_t)before.daily_place).type, (int)building_type::GENERIC_WORK);
				CHECK(with.prison->guard(i));
				CHECK_EQUAL(with.prison->gate(i), (size_t)now.daily_place);
			}
		}
		CHECK_EQUAL(different, 0u);
		CHECK_EQUAL(jobs, 0u);
		//nobody counts them as police
		CHECK_EQUAL(with.police->officers().size(), without.police->officers().size());
		CHECK_EQUAL(with.police->deterrence_strength(), without.police->deterrence_strength());
		CHECK_EQUAL(with.police->officer_hours_a_week(), without.police->officer_hours_a_week());
		for (const officer& one : with.police->officers()) CHECK(!with.prison->guard(one.person));
	}
}

TEST("prison: guards take the week's shifts strictly in turn")
{
	for (uint32_t guards : { 1u, 2u, 4u, 5u, 12u, 40u })
	{
		const uint32_t seats = std::max(5u, guards), at_once = std::max(1u, seats / 5);
		std::vector<int> turns(guards);
		size_t wrong = 0;
		std::vector<bool> was(guards);
		for (uint64_t slot = 0; slot < 21 * (uint64_t)seats; slot++)
		{
			uint32_t on = 0;
			for (uint32_t which = 0; which < guards; which++)
			{
				bool now = guard_on_duty(which, guards, slot);
				on += now;
				turns[which] += now;
				wrong += now && was[which]; // twice running
				was[which] = now;
			}
			wrong += guards >= 5 ? on != at_once : on > 1;
		}
		CHECK_EQUAL(wrong, 0u);
		//the empty seats of a town with fewer than five are empty, and everyone does as much as anyone
		for (int each : turns) CHECK_EQUAL(each, turns[0]);
		if (guards < 5) CHECK_EQUAL(turns[0], 21);
	}
	CHECK(!guard_on_duty(0, 0, 0));
	simulation_options none = prison_town();
	none.town.crime.prison_staff = 0;
	Simulation simulation(none);
	step(simulation, A_DAY);
	CHECK(simulation.population.guards.empty());
	//a town with too few to take on has those there are, and says so
	simulation_options many = prison_town();
	many.town.crime.prison_staff = 150;
	Simulation short_of_them(many);
	CHECK(short_of_them.population.guards.size() < 150 && short_of_them.population.guards.size() > 5);
	CHECK(!short_of_them.prison->warnings().empty());
}

TEST("prison: with staff leaving early no hour is empty, and without it the gaps are counted")
{
	for (bool early : { true, false })
	{
		Simulation simulation(long_town(false, false, early));
		if (simulation.prison == nullptr) return CHECK(simulation.prison != nullptr);
		const int prison = (int)simulation.prison->place();
		size_t empty_hours = 0;
		for (int hour = 0; hour < 14 * 24; hour++)
		{
			bool any = false;
			for (int minute = 0; minute < 60; minute++)
			{
				simulation.step();
				for (uint32_t guard : simulation.population.guards)
				{
					const Agent& agent = *simulation.agents[guard];
					any = any || (agent.get_inside() == prison && agent.working_here());
				}
			}
			if (hour >= 8 && !any) empty_hours++;
		}
		if (early) CHECK_EQUAL(empty_hours, 0u);
		else CHECK(simulation.prison->minutes_unguarded() > 8 * 60);
		CHECK(simulation.prison->guard_minutes() > 0);
	}
}

TEST("prison: every guard gets to work and home again, on foot, by bus and by car")
{
	for (int how : { 0, 1, 2 })
	{
		Simulation simulation(long_town(how == 1, how == 2, true));
		if (simulation.prison == nullptr) return CHECK(simulation.prison != nullptr);
		const int prison = (int)simulation.prison->place();
		const std::vector<uint32_t> guards = simulation.population.guards;
		CHECK_EQUAL(guards.size(), 5u);
		std::vector<bool> inside(100), due_home(100);
		std::vector<int> shifts(100), left(100);
		size_t never_got_home = 0, rode_the_bus = 0, drove = 0;
		for (int minute = 0; minute < 10 * 1440; minute++)
		{
			simulation.step();
			for (uint32_t guard : guards)
			{
				const Agent& agent = *simulation.agents[guard];
				const int in = agent.get_inside();
				if (in != NOWHERE && simulation.places.at((size_t)in).car) drove++;
				else if (in != NOWHERE && simulation.places.at((size_t)in).vehicle) rode_the_bus++;
				if (in == prison && !inside[guard])
				{
					never_got_home += due_home[guard];
					due_home[guard] = false;
					shifts[guard]++;
				}
				if (in != prison && inside[guard])
				{
					due_home[guard] = true;
					left[guard] = minute;
				}
				inside[guard] = in == prison;
				if (due_home[guard] && in == (int)simulation.population.houses[(size_t)plan_of(simulation, guard).house]) due_home[guard] = false;
				if (due_home[guard] && minute - left[guard] > 8 * 60)
				{
					never_got_home++;
					due_home[guard] = false;
				}
			}
		}
		CHECK_EQUAL(never_got_home, 0u);
		for (uint32_t guard : guards) CHECK(shifts[guard] >= 5); // a turn every fifth shift
		CHECK_EQUAL(rode_the_bus > 0, how == 1);
		CHECK_EQUAL(drove > 0, how == 2);
	}
}

TEST("prison: a guard with no home does not stay inside when the shift is over")
{
	simulation_options options = long_town(false, false, true);
	options.town.people = 120; // more than the fifty houses, of four, would hold
	options.town.crime.prison_staff = 40;
	for (scenario_building& building : options.town.buildings) if (building.type == building_type::HOUSE) building.capacity = 1;
	Simulation simulation(options);
	if (simulation.prison == nullptr) return CHECK(simulation.prison != nullptr);
	std::vector<uint32_t> homeless;
	for (uint32_t guard : simulation.population.guards) if (plan_of(simulation, guard).house == NOWHERE) homeless.push_back(guard);
	CHECK(!homeless.empty());
	const int prison = (int)simulation.prison->place();
	std::vector<int> running(120);
	int longest = 0;
	for (int minute = 0; minute < 5 * 1440; minute++)
	{
		simulation.step();
		for (uint32_t guard : homeless)
		{
			running[guard] = simulation.agents[guard]->get_inside() == prison ? running[guard] + 1 : 0;
			longest = std::max(longest, running[guard]);
		}
	}
	CHECK(longest > 0);
	CHECK(longest <= 10 * 60);
}

TEST("prison: a guard held at their own station is not at work")
{
	Simulation simulation(long_town(false, false, true));
	if (simulation.prison == nullptr || simulation.population.guards.empty()) return CHECK(false);
	const size_t guard = simulation.population.guards.front(), gate = simulation.prison->gate(guard);
	size_t on_duty = 0;
	for (int minute = 0; minute < 3 * 1440; minute++)
	{
		simulation.step();
		if (!simulation.behaviour.working_now(guard, (int)gate, simulation.minute_of_day(), simulation.day())) continue;
		on_duty++;
		simulation.behaviour.hold(guard, gate);
		CHECK(!simulation.behaviour.working_now(guard, (int)gate, simulation.minute_of_day(), simulation.day()));
		break;
	}
	CHECK(on_duty > 0);
}

namespace
{
	// The town of 200 with its prison, this much infection inside, and nobody ill but those the test says.
	std::unique_ptr<Simulation> a_prison_with(uint32_t seed, double spread, uint32_t outsiders_ill, uint32_t guards = 5, uint32_t cell = 2)
	{
		simulation_options options = prison_town();
		options.seed = seed;
		options.town.crime.prison_spread = spread;
		options.town.crime.prison_start_infected = outsiders_ill;
		options.town.crime.prison_staff = guards;
		options.town.crime.prison_cell = cell;
		auto simulation = std::make_unique<Simulation>(options);
		simulation->infection->start_them_off({});
		return simulation;
	}

	// Outsiders who caught it from the one who started ill, over ten days with no guards, added up over these runs.
	uint32_t caught_among_outsiders(double spread, uint32_t cell, uint32_t runs)
	{
		uint32_t caught = 0;
		for (uint32_t seed = 1; seed <= runs; seed++)
		{
			auto simulation = a_prison_with(seed, spread, 1, 0, cell);
			step(*simulation, 10 * A_DAY);
			caught += simulation->prison->caught_by_outsiders();
		}
		return caught;
	}
}

TEST("prison: an infected guard brings it in, and an infected outsider gives it to a guard")
{
	if (a_prison_with(1, 28, 0)->prison == nullptr) return CHECK(false);
	bool brought_in = false, taken_out = false;
	for (uint32_t seed = 1; seed <= 50 && !brought_in; seed++)
	{
		auto simulation = a_prison_with(seed, 28, 0);
		simulation->infection->start_them_off({ simulation->agents[simulation->population.guards[seed % 5]] });
		for (int day = 0; day < 8 && !brought_in; day++)
		{
			step(*simulation, A_DAY);
			brought_in = simulation->prison->caught_by_outsiders() > 0;
		}
	}
	for (uint32_t seed = 1; seed <= 50 && !taken_out; seed++)
	{
		auto simulation = a_prison_with(seed, 28, 1);
		for (int day = 0; day < 8 && !taken_out; day++)
		{
			step(*simulation, A_DAY);
			taken_out = simulation->prison->caught_by_guards() > 0;
		}
	}
	CHECK(brought_in);
	CHECK(taken_out);
}

TEST("prison: with no guards and nobody sentenced, the outsiders are never ill")
{
	auto simulation = a_prison_with(3, 28, 0, 0);
	if (simulation->prison == nullptr) return CHECK(false);
	simulation->infection->start_them_off({ simulation->agents.begin(), simulation->agents.begin() + 40 });
	step(*simulation, 10 * A_DAY);
	CHECK(simulation->infection->num_sucept() < 160); // it did get about the town
	size_t ill = 0;
	for (const auto& outsider : simulation->prison->outsiders()) ill += outsider->get_infection_state() != Agent::infection_state::SUCEPTIBLE;
	CHECK_EQUAL(ill, 0u);
	CHECK_EQUAL(simulation->prison->caught_by_outsiders(), 0u);
}

TEST("prison: how much spreads inside is the scenario's figure, in place of the one for indoors")
{
	if (a_prison_with(1, 1, 0)->prison == nullptr) return CHECK(false);
	CHECK_EQUAL(caught_among_outsiders(0, 2, 2), 0u);
	uint32_t little = caught_among_outsiders(1, 2, 6), much = caught_among_outsiders(28, 2, 6);
	CHECK(much > little + 6);
}

TEST("prison: a cellmate's breath counts for much more than anyone else's")
{
	air_space air = air_in(building_type::PRISON);
	std::vector<double> mates_together; // what the rest of a full cell gives, by the size of the cell
	for (uint32_t cell = 1; cell <= 10; cell++)
	{
		air.one_room_holds = cell;
		cell_sharing sharing = share_cell(air, 20, shared_air_of(air, 20), 16);
		if (cell >= 2) CHECK(sharing.mate > sharing.other);
		mates_together.push_back((cell - 1) * sharing.mate);
	}
	CHECK_EQUAL(mates_together[0], 0.0);
	CHECK(mates_together[1] > 0);
	CHECK(mates_together[2] > mates_together[1]);
	//a cell bigger than the prison is no safer than the prison
	air.one_room_holds = 20;
	cell_sharing whole = share_cell(air, 20, shared_air_of(air, 20), 16);
	air.one_room_holds = 100;
	cell_sharing bigger = share_cell(air, 20, shared_air_of(air, 20), 16);
	CHECK_EQUAL(bigger.mate, whole.mate);
	CHECK_EQUAL(bigger.other, whole.other);
}

TEST("prison: each outsider has a fixed cell, and the spare bunks are spread about")
{
	for (uint32_t cell : { 1u, 2u, 3u })
	{
		auto simulation = a_prison_with(1, 1, 0, 5, cell);
		if (simulation->prison == nullptr) return CHECK(false);
		const uint32_t cells = (20 + cell - 1) / cell;
		std::vector<uint32_t> held(cells);
		const auto& outsiders = simulation->prison->outsiders();
		for (size_t k = 0; k < outsiders.size(); k++)
		{
			CHECK_EQUAL(outsiders[k]->cell(), (int)(k % cells));
			if (outsiders[k]->cell() >= 0 && outsiders[k]->cell() < (int)cells) held[outsiders[k]->cell()]++;
		}
		for (uint32_t each : held) CHECK(each <= cell);
		if (cell == 1) CHECK_EQUAL(std::count(held.begin(), held.end(), 1u), 16);
		if (cell == 2)
		{
			CHECK_EQUAL(std::count(held.begin(), held.end(), 2u), 6);
			CHECK_EQUAL(std::count(held.begin(), held.end(), 1u), 4);
		}
		for (const auto& agent : simulation->agents) CHECK_EQUAL(agent->cell(), -1);
	}
}

TEST("prison: the infection inside goes by cells")
{
	//so catching that a minute in the cell of one who is ill is certain, and a minute elsewhere is about 1 in 18
	simulation_options options = prison_town();
	options.town.disease.infection_chance = 2.4;
	options.town.disease.indoor_multiplier = 1;
	options.town.crime.prison_start_infected = 1;
	options.town.crime.prison_staff = 0;
	Simulation simulation(options);
	if (simulation.prison == nullptr) return CHECK(false);
	simulation.infection->start_them_off({});
	const auto& outsiders = simulation.prison->outsiders();
	outsiders[0]->set_gives_off(1.0);
	step(simulation, 1);
	CHECK(outsiders[10]->get_infection_state() == Agent::infection_state::LATENT);
	size_t others = 0;
	for (size_t k = 1; k < outsiders.size(); k++) others += k != 10 && outsiders[k]->get_infection_state() == Agent::infection_state::LATENT;
	CHECK(others < 8);
}


namespace
{
	police_view view_of(Simulation& simulation)
	{
		police_view view{ simulation.places, *simulation.world, simulation.cars, simulation.behaviour, simulation.agents,
			simulation.money.get(), simulation.approval.get(), simulation.governance.get() };
		return view;
	}

	size_t the_station(const Simulation& simulation)
	{
		for (size_t i = 0; i < simulation.places.count(); i++) if (simulation.places.at(i).is_a_police_station()) return i;
		return 0;
	}

	// As the police would have them when they are sentenced: held, at the station.
	void to_the_station(Simulation& simulation, size_t person)
	{
		const size_t station = the_station(simulation);
		const Places::building& place = simulation.places.at(station);
		Agent& agent = *simulation.agents[person];
		simulation.behaviour.give_up(person);
		simulation.places.leave(agent);
		simulation.world->edit_agent_location({ place.x, place.y }, agent);
		simulation.places.enter(station, agent, false);
		simulation.behaviour.hold(person, station);
	}

	void send(Simulation& simulation, size_t person, uint32_t now, uint32_t days)
	{
		to_the_station(simulation, person);
		simulation.prison->sentence(person, the_station(simulation), now, days, false, view_of(simulation));
	}

	// Grown-ups who are alive, and are not guards.
	std::vector<size_t> townspeople(const Simulation& simulation, size_t many, bool with_jobs = false)
	{
		std::vector<size_t> found;
		for (size_t i = 0; i < simulation.agents.size() && found.size() < many; i++)
		{
			const person_plan& plan = simulation.population.people[i];
			if (plan.age >= 18 && !simulation.prison->guard(i) && (!with_jobs || (plan.staff && plan.daily_place != NOWHERE)))
			{
				found.push_back(i);
			}
		}
		return found;
	}

	// Everyone alive is on the list of the square they are on, once, and on no other.
	size_t astray_on_the_squares(const Simulation& simulation, int grid)
	{
		std::vector<int> found(simulation.agents.size());
		size_t astray = 0;
		for (int x = 0; x < grid; x++)
		{
			for (int y = 0; y < grid; y++)
			{
				for (const agent_body* body = simulation.world->pass_grid(x, y).first; body != nullptr; body = body->next_on_square)
				{
					found[body->agent->number()]++;
					astray += body->agent->get_location() != std::make_pair((unsigned int)x, (unsigned int)y);
				}
			}
		}
		for (size_t i = 0; i < simulation.agents.size(); i++)
		{
			astray += simulation.agents[i]->get_infection_state() != Agent::infection_state::DEAD && found[i] != 1;
		}
		return astray;
	}

	police_record a_record(offence what, bool arson = false, bool injury = false)
	{
		police_record record;
		record.what = what;
		record.arson = arson;
		record.injury = injury;
		return record;
	}
}

TEST("prison: how long a sentence is, for each offence and the speed of sentences")
{
	crime_settings settings;
	const std::vector<std::pair<police_record, std::pair<uint32_t, uint32_t>>> each = { // days inside at speeds 10 and 1
		{ a_record(offence::RULE_BREAKING), { 2, 2 } }, { a_record(offence::BURGLARY), { 20, 200 } },
		{ a_record(offence::SHOPLIFTING), { 2, 20 } }, { a_record(offence::THEFT), { 7, 70 } },
		{ a_record(offence::CAR_THEFT), { 7, 70 } }, { a_record(offence::ASSAULT), { 7, 70 } },
		{ a_record(offence::DAMAGE), { 7, 70 } }, { a_record(offence::DISORDER), { 7, 70 } },
		{ a_record(offence::DAMAGE, true), { 21, 210 } }, { a_record(offence::ASSAULT, false, true), { 14, 140 } },
	};
	for (const auto& [record, days] : each)
	{
		settings.prison_speed = 10;
		CHECK_EQUAL(days_inside(settings, { record }), days.first);
		settings.prison_speed = 1;
		CHECK_EQUAL(days_inside(settings, { record }), days.second);
	}
	settings.prison_speed = 10;
	CHECK_EQUAL(days_inside(settings, { a_record(offence::SHOPLIFTING), a_record(offence::DAMAGE, true), a_record(offence::THEFT) }), 21u);
	settings.prison_shortest = 7;
	CHECK_EQUAL(days_inside(settings, { a_record(offence::SHOPLIFTING) }), 7u);
}

TEST("prison: whoever is sentenced goes in, serves and is let out at the gate")
{
	Simulation simulation(prison_town());
	if (simulation.prison == nullptr) return CHECK(false);
	step(simulation, NOON);
	const std::vector<size_t> two = townspeople(simulation, 2);
	const size_t prison = simulation.prison->place(), station = the_station(simulation);
	for (size_t person : two) send(simulation, person, NOON, 2);
	CHECK_EQUAL(simulation.prison->sentences().size(), 2u);
	for (size_t k = 0; k < two.size(); k++)
	{
		CHECK(simulation.prison->holds(two[k]));
		CHECK_EQUAL(simulation.agents[two[k]]->get_inside(), (int)prison);
		CHECK_EQUAL(simulation.agents[two[k]]->cell(), (int)((16 + k) % 10));
	}
	size_t out = 0;
	for (uint32_t minute = 0; minute < 2 * A_DAY; minute++)
	{
		simulation.step();
		for (size_t person : two) out += simulation.agents[person]->get_inside() != (int)prison || !simulation.behaviour.held(person);
	}
	CHECK_EQUAL(out, 0u);
	simulation.step();
	const Places::building& gate = simulation.places.at(station);
	for (size_t k = 0; k < two.size() && k < simulation.prison->sentences().size(); k++)
	{
		const prisoner& one = simulation.prison->sentences()[k];
		CHECK(!simulation.prison->holds(two[k]));
		CHECK(!simulation.behaviour.held(two[k]));
		CHECK(simulation.agents[two[k]]->get_inside() != (int)prison);
		CHECK_EQUAL(simulation.agents[two[k]]->cell(), -1);
		CHECK_EQUAL((int)one.how, (int)sentence_end::SERVED);
		CHECK_EQUAL(one.freed, (int)(NOON + 2 * A_DAY));
		CHECK_EQUAL(one.gate, station);
		CHECK(std::abs((int)simulation.agents[two[k]]->get_location().first - (int)gate.x) <= 1);
	}
}

TEST("prison: the speed of sentences changes nobody's job draw")
{
	std::vector<bool> drawn[2];
	for (int which : { 0, 1 })
	{
		simulation_options options = prison_town();
		options.town.crime.prison_speed = which == 0 ? 10 : 1;
		Simulation simulation(options);
		if (simulation.prison == nullptr) return CHECK(false);
		uint32_t days = which == 0 ? 2 : 20;
		for (size_t person : townspeople(simulation, 30, true)) send(simulation, person, 0, days);
		for (const prisoner& one : simulation.prison->sentences()) drawn[which].push_back(one.lost_job);
	}
	CHECK_EQUAL(drawn[0].size(), 30u);
	CHECK(drawn[0] == drawn[1]);
	CHECK(std::count(drawn[0].begin(), drawn[0].end(), true) > 0);
	CHECK(std::count(drawn[0].begin(), drawn[0].end(), false) > 0);
}

namespace
{
	// So much crime, all of it reported, and police who find everyone and send every one of them to prison.
	simulation_options a_town_that_jails(uint32_t seed)
	{
		simulation_options options = prison_town();
		options.seed = seed;
		options.town.buildings.back().staff = options.town.buildings.back().capacity = 6;
		crime_settings& crime = options.town.crime;
		for (double& rate : crime.rates) rate = 0.02;
		crime.rates[0] = 0;
		set_reports(crime, 1);
		crime.found_stranger = 1;
		crime.police_level = 1;
		crime.punished = 1;
		crime.prison = 1;
		return options;
	}
}

TEST("prison: the police send people there, and without a prison let them go")
{
	Simulation simulation(a_town_that_jails(4));
	if (simulation.prison == nullptr) return CHECK(false);
	step(simulation, 20 * A_DAY);
	CHECK(!simulation.prison->sentences().empty());
	for (const prisoner& one : simulation.prison->sentences()) CHECK(one.until >= one.since + 2 * A_DAY);
	for (const detainee& one : simulation.police->held()) CHECK(!simulation.prison->holds(one.person));

	simulation_options off = a_town_that_jails(4);
	off.town.crime.prison_on = false;
	Simulation without(off);
	step(without, 20 * A_DAY);
	CHECK(without.prison == nullptr);
	size_t to_prison = 0, held = 0;
	for (const police_case& one : without.police->cases()) to_prison += one.end == case_end::PRISON;
	for (size_t i = 0; i < without.agents.size(); i++) held += without.behaviour.held(i);
	CHECK(to_prison > 0);
	CHECK_EQUAL(held, without.police->held().size());
}

TEST("prison: freed at the gate, with a car left behind, no home or a shift to get to, nobody is stuck")
{
	simulation_options options = long_town(false, true, true);
	options.town.people = 120; // more than the houses, of one, would hold
	options.town.crime.prison_staff = 5;
	for (scenario_building& building : options.town.buildings) if (building.type == building_type::HOUSE) building.capacity = 2;
	scenario_building far_off; // so that some who are not guards drive to work, and leave their cars there
	far_off.type = building_type::GENERIC_WORK;
	far_off.x = 110;
	far_off.y = 110;
	far_off.staff = far_off.capacity = 60;
	options.town.buildings.push_back(far_off);
	Simulation simulation(options);
	if (simulation.prison == nullptr) return CHECK(false);
	uint32_t now = NOON;
	step(simulation, now);
	std::vector<size_t> sent;
	for (const Cars::car& car : simulation.cars.all())
	{
		if (car.taken_by == NOWHERE || car.moving || simulation.prison->guard((size_t)car.taken_by)) continue;
		sent.push_back((size_t)car.taken_by);
		break;
	}
	CHECK_EQUAL(sent.size(), 1u);
	for (size_t i = 0; i < 120; i++)
	{
		if (plan_of(simulation, i).house == NOWHERE && plan_of(simulation, i).age >= 18 && !simulation.prison->guard(i))
		{
			sent.push_back(i);
			break;
		}
	}
	CHECK_EQUAL(sent.size(), 2u);
	sent.push_back(simulation.population.guards.front());
	for (size_t person : sent) send(simulation, person, now, 2);
	step(simulation, 2 * A_DAY + 1);
	std::vector<bool> got_about(sent.size()), got_home(sent.size());
	for (uint32_t minute = 0; minute < A_DAY; minute++)
	{
		simulation.step();
		for (size_t k = 0; k < sent.size(); k++)
		{
			const int in = simulation.agents[sent[k]]->get_inside(), house = plan_of(simulation, sent[k]).house;
			bool shut_up = in == (int)the_station(simulation) || (in != NOWHERE && simulation.places.at((size_t)in).car);
			got_about[k] = got_about[k] || !shut_up;
			got_home[k] = got_home[k] || house == NOWHERE || in == (int)simulation.population.houses[(size_t)house];
		}
	}
	for (size_t k = 0; k < sent.size(); k++)
	{
		CHECK(!simulation.behaviour.held(sent[k]));
		CHECK(got_about[k]);
		CHECK(got_home[k]);
	}
	CHECK_EQUAL(astray_on_the_squares(simulation, 120), 0u);
}

namespace
{
	bool on_square_of(const Simulation& simulation, size_t person, size_t place)
	{
		const Places::building& there = simulation.places.at(place);
		return simulation.agents[person]->get_location() == std::make_pair((unsigned int)there.x, (unsigned int)there.y);
	}

	size_t entries_for(const Simulation& simulation, size_t person)
	{
		return (size_t)std::count_if(simulation.behaviour.no_bed().begin(), simulation.behaviour.no_bed().end(),
			[&](const Behaviour::went_without& one) { return one.person == person; });
	}
}

TEST("prison: a prisoner who falls badly ill or is badly hurt goes to a bed, and back when better")
{
	for (bool hurt : { false, true })
	{
		Simulation simulation(prison_town());
		if (simulation.prison == nullptr) return CHECK(false);
		step(simulation, NOON);
		const size_t person = townspeople(simulation, 1)[0], prison = simulation.prison->place(),
			hospital = the_hospital(simulation), station = the_station(simulation);
		send(simulation, person, NOON, 4);
		Agent& agent = *simulation.agents[person];
		if (hurt)
		{
			agent.set_hurt(true);
			agent.set_hurt_needs_bed(true);
		}
		else needs_a_bed(agent);
		step(simulation, 2);
		CHECK_EQUAL(agent.get_inside(), (int)hospital);
		CHECK_EQUAL(agent.in_injury_bed(), hurt);
		CHECK_EQUAL(agent.in_hospital(), !hurt);
		CHECK(on_square_of(simulation, person, hospital));
		CHECK(simulation.behaviour.held(person));
		CHECK_EQUAL((int)simulation.prison->sentences()[0].now, (int)whereabouts::HOSPITAL);
		CHECK_EQUAL(agent.cell(), 6); // their bunk is kept for them
		step(simulation, 6 * 60);
		CHECK_EQUAL(agent.get_inside(), (int)hospital);
		if (hurt)
		{
			agent.set_hurt(false);
			agent.set_hurt_needs_bed(false);
		}
		else needs_a_bed(agent, false);
		step(simulation, 1);
		CHECK_EQUAL(agent.get_inside(), (int)prison);
		CHECK(!agent.in_a_bed());
		CHECK(on_square_of(simulation, person, station));
		CHECK_EQUAL((int)simulation.prison->sentences()[0].now, (int)whereabouts::INSIDE);
		CHECK_EQUAL(astray_on_the_squares(simulation, 40), 0u);
	}
}

TEST("prison: with no bed a prisoner stays inside, is counted once and never goes home")
{
	simulation_options options = prison_town();
	for (scenario_building& building : options.town.buildings) if (building.type == building_type::HOSPITAL) building.beds = 1;
	Simulation simulation(options);
	if (simulation.prison == nullptr) return CHECK(false);
	step(simulation, NOON);
	const size_t person = townspeople(simulation, 1)[0], prison = simulation.prison->place();
	needs_a_bed(*simulation.prison->outsiders()[0]); // who takes the only one
	step(simulation, 2);
	send(simulation, person, NOON + 2, 4);
	needs_a_bed(*simulation.agents[person]);
	size_t elsewhere = 0;
	for (uint32_t minute = 0; minute < 2 * A_DAY; minute++)
	{
		simulation.step();
		elsewhere += simulation.agents[person]->get_inside() != (int)prison;
	}
	CHECK_EQUAL(elsewhere, 0u);
	CHECK(simulation.behaviour.had_no_bed(person, NOON + 2));
	CHECK_EQUAL(entries_for(simulation, person), 1u);
	CHECK_EQUAL(simulation.prison->turned_away(), 1u);
}

TEST("prison: a sentence that ends in hospital leaves them in the bed, and then they go home")
{
	Simulation simulation(prison_town());
	if (simulation.prison == nullptr) return CHECK(false);
	step(simulation, NOON);
	size_t person = 0;
	for (size_t i : townspeople(simulation, 200)) if (simulation.population.people[i].house != NOWHERE) { person = i; break; }
	const size_t hospital = the_hospital(simulation);
	Agent& agent = *simulation.agents[person];
	needs_a_bed(agent); // in the very minute that they are sentenced
	send(simulation, person, NOON, 2);
	step(simulation, 1);
	CHECK_EQUAL(agent.get_inside(), (int)hospital);
	step(simulation, 2 * A_DAY + 60);
	CHECK(!simulation.prison->holds(person));
	CHECK(!simulation.behaviour.held(person));
	CHECK_EQUAL(agent.cell(), -1);
	CHECK_EQUAL(agent.get_inside(), (int)hospital);
	CHECK(agent.in_hospital());
	needs_a_bed(agent, false);
	bool home = false;
	for (uint32_t minute = 0; minute < A_DAY; minute++)
	{
		simulation.step();
		home = home || agent.get_inside() == (int)simulation.population.houses[(size_t)simulation.population.people[person].house];
	}
	CHECK(home);
}

TEST("prison: a prisoner who dies is taken away and serves no more")
{
	Simulation simulation(prison_town());
	if (simulation.prison == nullptr) return CHECK(false);
	step(simulation, NOON);
	const std::vector<size_t> two = townspeople(simulation, 2);
	for (size_t person : two) send(simulation, person, NOON, 4);
	needs_a_bed(*simulation.agents[two[0]]);
	step(simulation, 2);
	for (size_t person : two)
	{
		simulation.agents[person]->set_infection_state(Agent::infection_state::DEAD);
		needs_a_bed(*simulation.agents[person], false);
	}
	step(simulation, 1);
	for (size_t k = 0; k < 2; k++)
	{
		CHECK(!simulation.prison->holds(two[k]));
		CHECK_EQUAL(simulation.agents[two[k]]->get_inside(), NOWHERE);
		CHECK_EQUAL((int)simulation.prison->sentences()[k].how, (int)sentence_end::DIED);
		CHECK_EQUAL(simulation.agents[two[k]]->cell(), -1);
	}
}

namespace
{
	size_t with_a_bunk(const Simulation& simulation)
	{
		return (size_t)std::count_if(simulation.prison->sentences().begin(), simulation.prison->sentences().end(),
			[](const prisoner& one) { return one.how == sentence_end::SERVING && one.bunk != NOWHERE; });
	}

	// The first grown-up, not one of these, whom the police could take.
	size_t one_to_arrest(Simulation& simulation, const std::vector<size_t>& others)
	{
		for (size_t i : townspeople(simulation, 200))
		{
			if (std::find(others.begin(), others.end(), i) == others.end() && simulation.police->can_be_arrested(i, view_of(simulation))) return i;
		}
		return 0;
	}
}

TEST("prison: when a cell is needed the townsperson with least time left goes home early")
{
	for (bool a_tie : { false, true })
	{
		Simulation simulation(prison_town());
		if (simulation.prison == nullptr) return CHECK(false);
		step(simulation, NOON);
		police_view view = view_of(simulation);
		view.prison = simulation.prison.get();
		const size_t station = the_station(simulation), prison = simulation.prison->place();
		const std::vector<size_t> them = townspeople(simulation, 6);
		//four places, and two more in the station's two cells
		const uint32_t days[] = { 10, a_tie ? 5u : 8u, 5, 9, 6, 7 };
		for (size_t k = 0; k < 4; k++) send(simulation, them[k], NOON, days[k]);
		CHECK_EQUAL(with_a_bunk(simulation), 4u);
		const size_t seventh = one_to_arrest(simulation, them);
		CHECK(seventh != 0);
		send(simulation, them[4], NOON, days[4]);
		CHECK(simulation.police->station_for(seventh, view).has_value()); // a cell is still free
		send(simulation, them[5], NOON, days[5]);
		CHECK_EQUAL(with_a_bunk(simulation), 4u);
		CHECK_EQUAL(simulation.agents[them[4]]->get_inside(), (int)station);
		CHECK_EQUAL(simulation.agents[them[5]]->get_inside(), (int)station);
		CHECK(simulation.police->station_for(seventh, view) == std::optional<size_t>(station));
		if (simulation.police->station_for(seventh, view) != std::optional<size_t>(station)) return;
		simulation.police->arrest(seventh, NOON, view);
		const size_t freed = a_tie ? them[1] : them[2]; // the lower number of two alike
		for (size_t k = 0; k < 4; k++) CHECK_EQUAL(simulation.prison->holds(them[k]), them[k] != freed);
		CHECK_EQUAL((int)simulation.prison->sentences()[a_tie ? 1 : 2].how, (int)sentence_end::EARLY);
		CHECK(!simulation.behaviour.held(freed));
		CHECK(simulation.agents[freed]->get_inside() != (int)prison);
		CHECK_EQUAL(simulation.agents[them[4]]->get_inside(), (int)prison);
		CHECK_EQUAL(simulation.agents[them[5]]->get_inside(), (int)station);
		CHECK_EQUAL(simulation.agents[seventh]->get_inside(), (int)station);
		CHECK_EQUAL(with_a_bunk(simulation), 4u);
		CHECK_EQUAL(astray_on_the_squares(simulation, 40), 0u);
	}
}

TEST("prison: waiting counts towards the sentence, and there are never more than four townspeople")
{
	Simulation simulation(prison_town());
	if (simulation.prison == nullptr) return CHECK(false);
	step(simulation, NOON);
	const std::vector<size_t> them = townspeople(simulation, 6);
	const uint32_t days[] = { 3, 3, 3, 3, 2, 4 };
	for (size_t k = 0; k < 6; k++) send(simulation, them[k], NOON, days[k]);
	size_t too_many = 0;
	for (uint32_t minute = 0; minute <= 3 * A_DAY; minute++)
	{
		simulation.step();
		too_many += with_a_bunk(simulation) > 4;
	}
	CHECK_EQUAL(too_many, 0u);
	const std::vector<prisoner>& all = simulation.prison->sentences();
	CHECK_EQUAL((int)all[4].how, (int)sentence_end::SERVED); // who never got in
	CHECK_EQUAL(all[4].freed, (int)(NOON + 2 * A_DAY));
	CHECK_EQUAL(all[4].bunk, NOWHERE);
	CHECK(simulation.prison->holds(them[5])); // got in when the four left, and has a day still to serve
	CHECK_EQUAL(simulation.agents[them[5]]->get_inside(), (int)simulation.prison->place());
	CHECK_EQUAL(all[5].until, NOON + 4 * A_DAY);
}

namespace
{
	// The town with a prison and no crime, so that nothing but the prison touches anyone's pay, which does not fade.
	simulation_options a_town_with_no_crime(double job_lost, double pay_after = 1, const std::vector<measure>& ordered = {})
	{
		simulation_options options = prison_town(ordered);
		for (double& rate : options.town.crime.rates) rate = 0;
		options.town.crime.arson = 0;
		options.town.crime.prison_job_lost = job_lost;
		options.town.crime.prison_pay_after = pay_after;
		options.town.money.hardship_fades = 0;
		return options;
	}

	// The first with a home and a job, at this kind of place if one is named, who is not a guard, nor the first case,
	// who stays ill for good once nobody else is.
	size_t a_worker(const Simulation& simulation, building_type at = building_type::COUNT)
	{
		for (size_t i : townspeople(simulation, 200, true))
		{
			const person_plan& plan = simulation.population.people[i];
			if (i != 0 && plan.house != NOWHERE && (at == building_type::COUNT || simulation.places.at((size_t)plan.daily_place).type == at)) return i;
		}
		return 0;
	}

	double pay_of_a_week(const Simulation& simulation, size_t person, const person_plan& plan)
	{
		uint32_t earners = 0;
		for (const person_plan& other : simulation.population.people) earners += other.house == plan.house && other.staff && other.daily_place != NOWHERE;
		return (7 - std::popcount((unsigned int)plan.rest_days)) / (double)std::max(1u, earners);
	}

	bool near(double one, double other) { return std::abs(one - other) < 1e-9; }
}

TEST("prison: about two in three lose their job, and only those who have one")
{
	size_t lost = 0;
	for (uint32_t i = 0; i < 20000; i++) lost += loses_job(5, i % 500, i, 0.67);
	CHECK(lost > 13100 && lost < 13700);
	Simulation simulation(a_town_with_no_crime(1));
	if (simulation.prison == nullptr) return CHECK(false);
	size_t without = 0;
	for (size_t i = 0; i < 200; i++)
	{
		const person_plan& plan = simulation.population.people[i];
		if (simulation.prison->guard(i) || (plan.staff && plan.daily_place != NOWHERE)) continue;
		send(simulation, i, 0, 2);
		if (++without == 4) break;
	}
	CHECK(without > 0);
	for (const prisoner& one : simulation.prison->sentences()) CHECK(!one.lost_job);
}

namespace
{
	//Tests of money and not of illness: nobody catches anything, and nobody begins with it, inside or out
	void no_disease(simulation_options& options)
	{
		options.town.disease.infection_chance = 0;
		options.town.crime.prison_start_infected = 0;
	}
	void keep_well(Simulation& simulation)
	{
		simulation.infection->start_them_off({});
		simulation.agents[0]->set_infection_state(Agent::infection_state::SUCEPTIBLE); //ill from the outset otherwise
	}
}

TEST("money: whoever is in prison when their shift begins is not paid for that day")
{
	//a place that is damaged, or whose staff are sent to work from home, does not pay someone who could not have done either
	for (bool damaged : { false, true })
	{
	auto run = [damaged](bool sent, size_t* person)
	{
		simulation_options options = a_town_with_no_crime(0);
		options.town.budget.on = true;
		no_disease(options);
		auto simulation = std::make_unique<Simulation>(options);
		keep_well(*simulation);
		*person = a_worker(*simulation);
		if (damaged) simulation->places.damage((size_t)simulation->population.people[*person].daily_place, true);
		if (sent) send(*simulation, *person, 0, 4);
		step(*simulation, 5 * A_DAY + 1); // past the sentence, so that every day with a missed shift has been added up
		return simulation;
	};
	size_t person = 0;
	auto free = run(false, &person), held = run(true, &person);
	if (held->prison == nullptr) return CHECK(false);
	CHECK(held->prison->pay_lost() > 0);
	double missed = free->money->home(person).came_in - held->money->home(person).came_in;
	CHECK(std::abs(missed - held->prison->pay_lost() * held->money->wage(person)) < 1e-9);
	}
}

namespace
{
	simulation_options a_town_where_work_is_found(building_type, double job_lost = 1)
	{
		simulation_options options = a_town_with_no_crime(job_lost);
		options.town.budget.on = true;
		options.town.budget.job_found = 1;
		no_disease(options);
		return options;
	}

	// Who works at this place on these hours
	int who_has(const Simulation& simulation, const person_plan& job)
	{
		for (size_t i = 0; i < simulation.population.people.size(); i++)
		{
			const person_plan& plan = simulation.population.people[i];
			if (plan.staff && plan.daily_place == job.daily_place && plan.shift_starts == job.shift_starts
				&& plan.rest_days == job.rest_days && !simulation.prison->guard(i)) return (int)i;
		}
		return -1;
	}
}

TEST("money: a job lost to prison is found by someone, who turns up, is paid, and can lose it again")
{
	for (building_type at : { building_type::COUNT, building_type::POLICE })
	{
		Simulation simulation(a_town_where_work_is_found(at));
		if (simulation.prison == nullptr) return CHECK(false);
		keep_well(simulation);
		const size_t person = a_worker(simulation, at);
		if (person == 0) continue; //there may be no officer with a home
		const person_plan before = simulation.population.people[person];
		send(simulation, person, 0, 3);
		step(simulation, A_DAY + 1);
		CHECK_EQUAL(simulation.money->today().jobs_found, 1u);
		int first = who_has(simulation, before);
		if (first < 0) //nobody else was looking, so it waits for them to come out
		{
			step(simulation, 3 * A_DAY);
			first = who_has(simulation, before);
		}
		if (first < 0) return CHECK(false);
		CHECK_EQUAL(simulation.money->wage((size_t)first), simulation.money->wage(person));
		double unpaid = simulation.prison->pay_lost(), paid = 0;
		size_t at_work = 0;
		for (uint32_t minute = 0; minute < 8 * A_DAY; minute++)
		{
			simulation.step();
			const Agent& agent = *simulation.agents[(size_t)first];
			at_work += agent.get_inside() == before.daily_place && agent.working_here();
			if (minute % A_DAY == 0) paid += simulation.money->today().pay;
		}
		CHECK(at_work > 0);
		CHECK(paid > 0);
		if (first == (int)person) CHECK_EQUAL(simulation.prison->pay_lost(), unpaid); //the rota they left no longer counts
		if (at == building_type::POLICE)
		{
			const auto& officers = simulation.police->officers();
			CHECK(std::any_of(officers.begin(), officers.end(), [&](const officer& one) { return one.person == (uint32_t)first; }));
		}
		//and it can be lost again
		uint32_t now = 12 * A_DAY;
		step(simulation, now - 9 * A_DAY - 1);
		send(simulation, (size_t)first, now, 30);
		CHECK(simulation.prison->sentences().back().lost_job);
		step(simulation, A_DAY + 1);
		int second = who_has(simulation, before);
		CHECK(second != first);
	}
}

TEST("workforce: a job that comes free does not go to someone who does not want one")
{
	for (bool wanted : { true, false })
	{
		Simulation simulation(a_town_where_work_is_found(building_type::COUNT));
		if (simulation.prison == nullptr) return CHECK(false);
		keep_well(simulation);
		const size_t person = a_worker(simulation);
		//everyone with no work of their own says whether they want some
		for (person_plan& other : simulation.population.people) if (other.daily_place == NOWHERE) other.in_workforce = wanted;
		send(simulation, person, 0, 3);
		step(simulation, A_DAY + 1);
		CHECK_EQUAL(simulation.money->today().jobs_found, wanted ? 1u : 0u);
	}
}

TEST("money: a guard's seat stays empty, and a guard who loses it is never hired again")
{
	simulation_options options = a_town_where_work_is_found(building_type::COUNT);
	Simulation simulation(options);
	if (simulation.prison == nullptr) return CHECK(false);
	keep_well(simulation);
	size_t guard = 0, other = a_worker(simulation);
	for (size_t i = 1; i < simulation.population.people.size(); i++) if (simulation.prison->guard(i)) { guard = i; break; }
	CHECK(guard > 0);
	send(simulation, guard, 0, 2);
	CHECK(simulation.prison->sentences().back().lost_job);
	step(simulation, 3 * A_DAY);
	send(simulation, other, 3 * A_DAY, 2); //so that there is a job to be had
	step(simulation, 4 * A_DAY);
	CHECK(!simulation.population.people[guard].staff);
}

TEST("prison: a kept job is gone back to, and a lost one is not")
{
	for (double job_lost : { 0.0, 1.0 })
	{
		Simulation simulation(a_town_with_no_crime(job_lost));
		if (simulation.prison == nullptr) return CHECK(false);
		simulation.infection->start_them_off({}); // so that nobody is off sick
		const size_t person = a_worker(simulation);
		const person_plan before = simulation.population.people[person];
		send(simulation, person, 0, 2);
		CHECK_EQUAL(simulation.prison->sentences()[0].lost_job, job_lost > 0);
		CHECK_EQUAL(simulation.population.people[person].staff, job_lost == 0);
		CHECK_EQUAL(simulation.population.people[person].daily_place, job_lost > 0 ? NOWHERE : before.daily_place);
		step(simulation, 2 * A_DAY);
		size_t at_work = 0;
		for (uint32_t minute = 0; minute < 7 * A_DAY; minute++)
		{
			simulation.step();
			const Agent& agent = *simulation.agents[person];
			at_work += agent.get_inside() == before.daily_place && agent.working_here();
		}
		CHECK_EQUAL(at_work > 0, job_lost == 0);
	}
}

TEST("prison: a shop whose only worker is inside does not open")
{
	for (bool sent : { false, true })
	{
		simulation_options options = a_town_with_no_crime(0);
		scenario_building shop;
		shop.type = building_type::SHOP;
		shop.x = 20;
		shop.y = 20;
		shop.staff = 1;
		shop.capacity = 10;
		options.town.buildings.push_back(shop);
		Simulation simulation(options);
		if (simulation.prison == nullptr) return CHECK(false);
		simulation.infection->start_them_off({}); // so that nobody is off sick
		size_t the_shop = 0;
		for (size_t i = 0; i < simulation.places.count(); i++) if (simulation.places.at(i).x == 20 && simulation.places.at(i).y == 20) the_shop = i;
		std::vector<size_t> staff;
		for (size_t i = 0; i < 200; i++) if (simulation.population.people[i].daily_place == (int)the_shop) staff.push_back(i);
		CHECK_EQUAL(staff.size(), 1u);
		if (staff.size() != 1) return;
		if (sent) send(simulation, staff[0], 0, 7);
		size_t open = 0;
		for (uint32_t minute = 0; minute < 7 * A_DAY; minute++)
		{
			simulation.step();
			open += simulation.places.serving(the_shop, simulation.minute_of_day(), simulation.day());
		}
		CHECK_EQUAL(open > 0, !sent);
	}
}

TEST("prison: pay is lost once a shift, and goes on being lost with the job unless the scenario says not")
{
	const std::vector<std::pair<double, double>> cases = { { 0, 1 }, { 1, 1 }, { 1, 0 } }; // job lost, pay after
	for (const auto& [job_lost, pay_after] : cases)
	{
		Simulation simulation(a_town_with_no_crime(job_lost, pay_after));
		if (simulation.prison == nullptr) return CHECK(false);
		simulation.infection->start_them_off({}); // so that nobody is off sick
		const size_t person = a_worker(simulation);
		const person_plan before = simulation.population.people[person];
		const double week = pay_of_a_week(simulation, person, before);
		send(simulation, person, 0, 7);
		step(simulation, 7 * A_DAY);
		CHECK(near(simulation.money->hardship(person), week));
		step(simulation, 7 * A_DAY);
		CHECK(near(simulation.money->hardship(person), job_lost > 0 && pay_after > 0 ? 2 * week : week));
		//held by the police again, they lose no more by it than before
		if (job_lost > 0)
		{
			const double so_far = simulation.money->hardship(person);
			police_view view = view_of(simulation);
			simulation.places.leave(*simulation.agents[person]);
			simulation.places.enter((size_t)the_station(simulation), *simulation.agents[person], false);
			if (!simulation.police->station_for(person, view)) return CHECK(false);
			simulation.police->arrest(person, 14 * A_DAY, view);
			step(simulation, A_DAY);
			const double more = simulation.money->hardship(person) - so_far;
			CHECK(more <= (pay_after > 0 ? week : 0) + 1e-9);
			if (pay_after == 0) CHECK(near(more, 0));
		}
	}
}

TEST("prison: pay is not taken twice when the shop is shut by order")
{
	double hardship[2] = {};
	for (int sent : { 0, 1 })
	{
		Simulation simulation(a_town_with_no_crime(0, 1, { measure::SHUT_SHOPS }));
		if (simulation.prison == nullptr) return CHECK(false);
		simulation.infection->start_them_off({}); // so that nobody is off sick
		step(simulation, 1); // so that the order is given
		const size_t person = a_worker(simulation, building_type::SHOP);
		CHECK_EQUAL((int)simulation.places.at((size_t)simulation.population.people[person].daily_place).type, (int)building_type::SHOP);
		if (sent) send(simulation, person, 1, 7);
		step(simulation, 7 * A_DAY);
		hardship[sent] = simulation.money->hardship(person);
	}
	CHECK(hardship[0] > 0);
	CHECK(near(hardship[0], hardship[1]));
}

TEST("prison: a guard who loses the job leaves the seat empty")
{
	simulation_options options = long_town(false, false, true);
	options.town.crime.prison_job_lost = 1;
	Simulation simulation(options);
	if (simulation.prison == nullptr || simulation.population.guards.empty()) return CHECK(false);
	simulation.infection->start_them_off({}); // so that nobody is off sick
	const size_t guard = simulation.population.guards.front();
	send(simulation, guard, 0, 2);
	step(simulation, 2 * A_DAY);
	size_t on_duty = 0;
	for (uint32_t minute = 0; minute < 10 * A_DAY; minute++)
	{
		simulation.step();
		const Agent& agent = *simulation.agents[guard];
		on_duty += agent.get_inside() == (int)simulation.prison->place() && agent.working_here();
	}
	CHECK_EQUAL(on_duty, 0u);
	CHECK(simulation.prison->guard_minutes() > 0);
}

TEST("prison: each day's counts add up to what happened")
{
	simulation_options options = a_town_with_no_crime(1);
	for (scenario_building& building : options.town.buildings) if (building.type == building_type::HOSPITAL) building.beds = 1;
	Simulation simulation(options);
	if (simulation.prison == nullptr) return CHECK(false);
	simulation.infection->start_them_off({});
	step(simulation, NOON);
	std::vector<size_t> them = townspeople(simulation, 7, true);
	std::erase(them, (size_t)0); // the first case, who stays ill for good once nobody else is
	them.resize(6);
	for (size_t k = 0; k < 6; k++) send(simulation, them[k], NOON, 2);
	needs_a_bed(*simulation.prison->outsiders()[0]); // who takes the only one
	step(simulation, 2);
	needs_a_bed(*simulation.agents[them[0]]);
	needs_a_bed(*simulation.agents[them[1]]);
	step(simulation, 2);
	simulation.prison->outsiders()[1]->set_infection_state(Agent::infection_state::DEAD);
	step(simulation, A_DAY - NOON - 4); // to the end of the first day
	const std::vector<prison_day>& days = simulation.prison->days();
	CHECK_EQUAL(days.size(), 1u);
	if (days.empty()) return;
	CHECK_EQUAL(days[0].outsiders_inside, 14u);
	CHECK_EQUAL(days[0].townspeople_inside, 4u);
	CHECK_EQUAL(days[0].waiting, 2u);
	CHECK_EQUAL(days[0].outsider_beds, 1u);
	CHECK_EQUAL(days[0].turned_away, 2u);
	CHECK_EQUAL(days[0].turned_away_outsider_in_bed, 2u);
	CHECK_EQUAL(days[0].outsiders_dead, 1u);
	CHECK_EQUAL(days[0].sentenced, 6u);
	CHECK_EQUAL(days[0].jobs_lost, 6u);
	CHECK_EQUAL(days[0].released, 0u);
	CHECK(days[0].guard_minutes + days[0].minutes_unguarded > 0);
	for (size_t k : { 0, 1 }) needs_a_bed(*simulation.agents[them[k]], false);
	step(simulation, 3 * A_DAY);
	uint32_t released = 0, early = 0, infectious = 0, dead = 0;
	double pay = 0;
	for (const prison_day& day : simulation.prison->days())
	{
		released += day.released;
		early += day.released_early;
		infectious += day.released_infectious;
		dead += day.townspeople_dead;
		pay += day.pay_lost;
	}
	CHECK_EQUAL(released, 6u);
	CHECK_EQUAL(early, 0u);
	CHECK_EQUAL(infectious, 0u);
	CHECK_EQUAL(dead, 0u);
	CHECK(pay > 0);
	CHECK(near(pay, simulation.prison->pay_lost()));
}

TEST("prison: a run writes what happened in it, and writes nothing without one")
{
	namespace fs = std::filesystem;
	std::string path = temp_file("covidsim_prison_run.cvsn");
	fs::path start = fs::current_path(), folder = fs::temp_directory_path() / "covidsim_prison_run";
	for (bool on : { false, true })
	{
		scenario saved = a_town_with_no_crime(0.67).town; // so that nobody can be sentenced, whatever the luck
		saved.crime.prison_on = on;
		CHECK_EQUAL(save_scenario(saved, path), "");
		fs::remove_all(folder);
		fs::create_directories(folder);
		fs::current_path(folder);
		std::string command = std::string("\"") + COVIDSIM_EXE + "\" --seed 1 --days 2 --scenario \"" + path + "\" > run.txt";
#ifdef _WIN32
		command = "\"" + command + "\"";
#endif
		CHECK_EQUAL(std::system(command.c_str()), 0);
		std::map<std::string, std::vector<std::string>> files;
		for (auto& entry : fs::recursive_directory_iterator(folder))
		{
			std::ifstream file(entry.path());
			if (!entry.is_regular_file()) continue;
			auto& lines = files[entry.path().filename().string()];
			for (std::string line; std::getline(file, line);) lines.push_back(line);
		}
		fs::current_path(start);
		auto said = [&](const std::string& what)
		{
			for (const std::string& line : files["run.txt"]) if (line.find(what) != std::string::npos) return true;
			return false;
		};
		CHECK_EQUAL(said("Prison: 20 places, 5 guards, 0 sentences"), on);
		CHECK_EQUAL(said("caught inside: "), on);
		CHECK_EQUAL(said("Real prisons hold about 0.3 for a town of 200; this one holds 20"), on);
		CHECK_EQUAL(said("139 per 100,000"), on);
		CHECK_EQUAL(said("not targets"), on);
		CHECK_EQUAL(files.count("prison.csv") > 0, on);
		CHECK_EQUAL(files.count("prison sentences.csv") > 0, on);
		if (!on || files["prison.csv"].empty() || files["prison sentences.csv"].empty()) continue;
		const std::vector<std::string>& daily = files["prison.csv"];
		CHECK_EQUAL(daily[0], "day,outsiders inside,townspeople inside,waiting,guards on duty hours,hours with no guard,"
			"caught by outsiders,caught by guards,caught by prisoners,beds used by outsiders,turned away,"
			"turned away while an outsider had a bed,outsiders dead,townspeople dead,sentenced,released,released infectious,"
			"released early,jobs lost,no adult left at home,pay lost");
		CHECK_EQUAL(daily.size(), 3u);
		for (const std::string& line : daily) CHECK_EQUAL(std::count(line.begin(), line.end(), ','), 20);
		CHECK_EQUAL(files["prison sentences.csv"][0], "person,from,until,freed,how it ended,job lost");
	}
	fs::current_path(start);
	fs::remove_all(folder);
	fs::remove(path);
}
