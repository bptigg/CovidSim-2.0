#include <fstream>
#include <iterator>
#include <sstream>

#include "../Tools/fingerprint.h"
#include "harness.h"
#include "crime_towns.h"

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
