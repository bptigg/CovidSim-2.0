#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <sstream>

#include "harness.h"

#include "../Tools/crime_rates.h"
#include "../Tools/fingerprint.h"
#include "Crime.h"
#include "Harm.h"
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
		{ "crime.sleeps_until", "61" }, { "crime.offences", "on" }, { "crime.breaches", "on" }, { "crime.effects", "on" },
		{ "crime.wariness", "on" }, { "crime.losses", "2" }, { "crime.loss_burglary", "3" }, { "crime.loss_theft", "4" },
		{ "crime.loss_damage", "5" }, { "crime.violence", "0.6" }, { "crime.injury", "0.61" }, { "crime.hurt_from", "6" },
		{ "crime.hurt_to", "62" }, { "crime.hurt_by_fire", "0.63" }, { "crime.need_bed", "0.64" }, { "crime.bed_to", "63" },
		{ "crime.bed_from", "7" }, { "crime.no_car_from", "8" }, { "crime.no_car_to", "64" }, { "crime.shut_from", "9" },
		{ "crime.shut_to", "65" }, { "crime.wary_to", "66" }, { "crime.wary_trips", "0.67" }, { "crime.trust_loss", "0.68" },
		{ "crime.again", "69" }, { "crime.again_for", "70" }, { "crime.friend_arson", "0.71" }, { "crime.friend_assault", "0.72" },
		{ "crime.friend_theft", "0.73" }, { "crime.friend_damage", "0.74" }, { "crime.friend_mends", "0.75" },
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
	//tag and length, four switches and how many, three lists of eight and how long, forty-five numbers and how many
	CHECK_EQUAL(with.size() - without.size(), 8u + 5u + 1u + 3u * 8u * 8u + 1u + 45u * 8u);
	std::filesystem::remove(path);
}

TEST("crime: a file from before crime did harm opens, with no harm asked for")
{
	std::string path = temp_file("covidsim_crime_before.cvsn");
	scenario town;
	town.crime.offences = true;
	town.crime.arson = 0.5;
	CHECK_EQUAL(save_scenario(town, path), "");
	std::string bytes;
	{
		std::ifstream file(path, std::ios::binary);
		bytes.assign(std::istreambuf_iterator<char>(file), {});
	}
	size_t tag = bytes.find("CRIM");
	CHECK(tag != std::string::npos);
	if (tag == std::string::npos) return;
	//as it was written: one switch and nineteen numbers
	size_t switches = tag + 8, many = switches + 5 + 1 + 3 * 8 * 8;
	CHECK_EQUAL((int)bytes[switches], 4);
	CHECK_EQUAL((int)bytes[many], 45);
	bytes[many] = 19;
	bytes.erase(many + 1 + 19 * 8, 26 * 8);
	bytes[switches] = 1;
	bytes.erase(switches + 2, 3);
	uint32_t length = 0;
	for (int i = 3; i >= 0; i--) length = length << 8 | (unsigned char)bytes[tag + 4 + i];
	length -= 3 + 26 * 8;
	auto put = [&](size_t at, uint32_t value) { for (int i = 0; i < 4; i++) bytes[at + i] = (char)(value >> (8 * i) & 255); };
	put(tag + 4, length);
	//the header says how long the rest is, and has a checksum of all of it but itself
	put(8, (uint32_t)bytes.size() - 16);
	uint32_t crc = 0xFFFFFFFFu;
	for (size_t i = 0; i < bytes.size(); i++)
	{
		crc ^= i >= 12 && i < 16 ? 0 : (uint8_t)bytes[i];
		for (int bit = 0; bit < 8; bit++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1)));
	}
	put(12, ~crc);
	std::ofstream(path, std::ios::binary) << bytes;
	scenario loaded;
	CHECK_EQUAL(load_scenario(loaded, path), "");
	CHECK(loaded == town);
	std::filesystem::remove(path);
}

TEST("crime: settings that make no sense are refused")
{
	scenario_editor editor;
	editor.start(scenario());
	std::ostringstream out;
	for (const char* nonsense : { "set crime.offences maybe", "set crime.rates 2,0,0,0,0,0,0,0", "set crime.rates 0,0,0,0,0,0,0",
		"set crime.reports 0,0,0,0,0,0,0,-1", "set crime.reach -1", "set crime.gathering 1", "set crime.uneven nan", "set crime.uneven 0.95",
		"set crime.by_friends -1", "set crime.hardship_at 0", "set crime.sleeps_from 1440", "set crime.arson 1.5",
		"set crime.hurt_from 11", "set crime.bed_to 1", "set crime.no_car_from 20", "set crime.shut_to 2", "set crime.losses 1001",
		"set crime.violence 1.5", "set crime.need_bed nan", "set crime.wary_to 3651", "set crime.again -1", "set crime.friend_mends 2" })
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
		town.buildings.push_back(scenario_building()); //a house at 0,0
		return Crime(town, Places(town), population, 5);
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

namespace
{
	using DAY = CONSTANTS::DAY_OF_THE_WEEK;
	const uint32_t A_DAY = 1440, NOON = 720, NIGHT = 60;

	// A town that is never stepped, in which everyone is dead until a test puts them somewhere. Places are numbered in the
	// order below, the houses first. The first twenty people are grown-ups and the rest children; nobody lives anywhere
	// until a test says so.
	enum : size_t { HOME, NEXT_DOOR, ANOTHER, FAR_HOUSE, SHOP, PARK, WORK, HOSPITAL };
	struct street
	{
		Simulation simulation;
		population_plan population;
		crime_settings settings;
		std::unique_ptr<Crime> crime;
		uint32_t seed = 3;

		static simulation_options options(const std::vector<measure>& ordered)
		{
			scenario_editor editor;
			editor.start(scenario());
			std::ostringstream out;
			for (const char* command : { "place house 0 0", "place house 1 0", "place house 2 0", "place house 30 30", "place shop 5 5 staff=2",
				"place park 6 6", "place work 7 7", "place hospital 15 5 staff=9", "set cars.owned 1", "set cars.second_car 0", "set government rules" })
			{
				std::string problem = run_command(editor, command, out);
				if (!problem.empty()) CHECK_EQUAL(command + (": " + problem), "");
			}
			simulation_options options;
			options.seed = 11;
			options.town = editor.town();
			options.town.people = 40;
			orders what;
			for (measure each : ordered) what.in_force[(size_t)each] = true;
			options.government = [what](const government_settings&) { return std::make_unique<Says>(what); };
			return options;
		}

		explicit street(const std::vector<measure>& ordered = {}) : simulation(options(ordered)), population(simulation.population)
		{
			for (size_t i = 0; i < population.people.size(); i++)
			{
				population.people[i] = person_plan();
				population.people[i].age = i < 20 ? 40 : 8;
				dead(i);
			}
			population.houses = { HOME, NEXT_DOOR, ANOTHER, FAR_HOUSE };
			settings.offences = true;
			settings.uneven = 0;
			for (double& rate : settings.rates) rate = 0;
			settings.staff_notice = settings.victim_sees = settings.other_sees = 0;
			settings.arson = 0;
			simulation.governance->pass_a_minute(0, simulation.places, simulation.agents);
		}
		// After saying who lives where and changing any settings.
		void start()
		{
			scenario town = options({}).town;
			town.crime = settings;
			crime = std::make_unique<Crime>(town, simulation.places, population, seed);
		}
		void lives(size_t person, size_t house) { population.people[person].house = (int)house; }
		Agent& agent(size_t i) { return *simulation.agents[i]; }
		void dead(size_t i)
		{
			simulation.places.leave(agent(i));
			agent(i).set_infection_state(Agent::infection_state::DEAD);
		}
		void outside(size_t i, uint32_t x, uint32_t y)
		{
			agent(i).set_infection_state(Agent::infection_state::SUCEPTIBLE);
			simulation.places.leave(agent(i));
			simulation.world->edit_agent_location({ x, y }, agent(i));
		}
		void inside(size_t i, size_t place, bool as_staff = false)
		{
			agent(i).set_infection_state(Agent::infection_state::SUCEPTIBLE);
			CHECK(simulation.places.enter(place, agent(i), as_staff));
		}
		crime_view view()
		{
			return { simulation.places, *simulation.world, simulation.cars, simulation.behaviour, simulation.governance.get(),
				simulation.approval.get(), simulation.money.get(), simulation.agents };
		}
		static crime_moment at(uint32_t count) { return { count, (int)(count % A_DAY), DAY::MONDAY }; }
		std::optional<true_offence> tries(size_t person, offence what, uint32_t count = NOON) { return crime->attempt(person, what, at(count), view()); }
		void minute(uint32_t count) { crime->pass_a_minute(at(count), view()); }
		true_offence last() const { return crime->all().empty() ? true_offence() : crime->all().back(); }
		bool friends(size_t one, size_t other) const
		{
			const auto& list = simulation.behaviour.friends_of(one);
			return std::find(list.begin(), list.end(), (uint32_t)other) != list.end();
		}
		// A grown-up whom nobody here has for a friend, so that what they do to each other is done by strangers.
		std::vector<size_t> strangers(size_t many) const
		{
			std::vector<size_t> found;
			for (size_t i = 0; i < 20 && found.size() < many; i++)
			{
				bool known = false;
				for (size_t other : found) known = known || friends(i, other) || friends(other, i);
				if (!known) found.push_back(i);
			}
			return found;
		}
	};
}

TEST("crime: each offence happens only in its setting, and needs a target")
{
	street town({ measure::STAY_AT_HOME });
	std::vector<size_t> who = town.strangers(3);
	size_t me = who[0], you = who[1], them = who[2];
	town.lives(me, HOME);
	town.lives(you, NEXT_DOOR);
	town.settings.near = 1000; //anyone on a square is near
	town.settings.gathering = 3;
	town.settings.someone_in = 1; //so that being put off does not come into it
	town.settings.staff_halve = 0;
	town.start();
	auto result = [&](offence what)
	{
		auto done = town.tries(me, what);
		return done ? (int)done->result : -1; //-1 for not in the setting
	};
	const int DONE = (int)came_to::DONE, NOTHING = (int)came_to::NO_TARGET, NOT = -1;

	//at home
	town.inside(me, HOME);
	CHECK_EQUAL(result(offence::BURGLARY), NOT);
	CHECK_EQUAL(result(offence::DAMAGE), NOT);
	CHECK_EQUAL(result(offence::CAR_THEFT), NOT);
	CHECK_EQUAL(result(offence::SHOPLIFTING), NOT);
	CHECK_EQUAL(result(offence::THEFT), NOT); //nobody to steal from
	CHECK_EQUAL(result(offence::ASSAULT), NOT);
	CHECK_EQUAL(result(offence::DISORDER), NOT);

	//out, with no live neighbour
	town.outside(me, 3, 3);
	CHECK_EQUAL(result(offence::BURGLARY), NOTHING);
	CHECK_EQUAL(result(offence::THEFT), NOT);
	CHECK_EQUAL(result(offence::ASSAULT), NOT);
	CHECK_EQUAL(result(offence::DAMAGE), DONE); //there are buildings
	town.inside(you, NEXT_DOOR);
	CHECK_EQUAL(result(offence::BURGLARY), DONE);
	CHECK_EQUAL(town.last().household, (int)NEXT_DOOR);

	//in company
	town.outside(you, 3, 3);
	CHECK_EQUAL(result(offence::THEFT), DONE);
	CHECK_EQUAL(town.last().victim, (int)you);
	CHECK_EQUAL(result(offence::ASSAULT), DONE);
	CHECK_EQUAL(result(offence::DISORDER), NOT); //two of them
	town.outside(them, 3, 3);
	CHECK_EQUAL(result(offence::DISORDER), DONE);
	town.lives(you, HOME);
	town.lives(them, HOME);
	town.start();
	CHECK_EQUAL(result(offence::THEFT), NOT); //from their own household
	CHECK_EQUAL(result(offence::ASSAULT), DONE);

	//shoplifting wants a shop that is serving, which wants someone behind the counter
	town.inside(me, SHOP);
	CHECK_EQUAL(result(offence::SHOPLIFTING), NOT);
	town.inside(them, SHOP, true);
	CHECK_EQUAL(result(offence::SHOPLIFTING), DONE);
	CHECK_EQUAL(town.last().place, (int)SHOP);

	//no rule that they keep is in force here, or else there is one to break
	CHECK_EQUAL(result(offence::RULE_BREAKING), town.simulation.governance->keeps_to(me, measure::STAY_AT_HOME) ? DONE : (int)came_to::NOT_FOLLOWING);
	street free;
	free.start();
	free.outside(0, 3, 3);
	CHECK(!free.tries(0, offence::RULE_BREAKING));
}

TEST("crime: a car is taken from another household that is not in it, and damaged where it stands")
{
	street town;
	CHECK(!town.simulation.cars.all().empty());
	if (town.simulation.cars.all().empty()) return;
	const Cars::car& car = town.simulation.cars.all()[0];
	const Places::building& parked = town.simulation.places.at(car.place);
	uint32_t x = parked.x, y = parked.y;
	town.settings.reach = 0; //only what is on this square
	town.start();
	town.outside(0, x, y);
	auto done = town.tries(0, offence::CAR_THEFT);
	CHECK(done && done->result == came_to::DONE);
	if (done) CHECK_EQUAL(town.simulation.places.at((size_t)done->place).car, true);
	CHECK(done && done->discovered < 0); //its household is not there
	town.outside(0, 20, 20);
	auto none = town.tries(0, offence::CAR_THEFT);
	CHECK(none && none->result == came_to::NO_TARGET);
}

TEST("crime: someone in puts off the burglar, after the choosing")
{
	size_t went[2] = {};
	for (int full : { 0, 1 })
	{
		street town;
		for (size_t i = 1; i < 4; i++) town.lives(i, i - 1);
		town.settings.someone_in = 0.3;
		town.start();
		town.outside(0, 3, 3);
		for (size_t i = 1; i < 4; i++)
		{
			if (full) town.inside(i, i - 1);
			else town.outside(i, 30, 20);
		}
		for (uint32_t day = 0; day < 4000; day++)
		{
			auto done = town.tries(0, offence::BURGLARY, day * A_DAY + NOON);
			CHECK(done && (done->result == came_to::DONE || done->result == came_to::PUT_OFF));
			went[full] += done && done->result == came_to::DONE;
		}
	}
	CHECK_EQUAL(went[0], 4000u);
	CHECK(went[1] > 1100 && went[1] < 1300);
}

TEST("crime: nobody offends while dead, asleep, at work, in a car or in hospital, and children and the dead are left alone")
{
	street town;
	town.lives(0, HOME);
	town.settings.near = 1000;
	town.settings.other_sees = town.settings.victim_sees = 1;
	town.start();
	town.outside(1, 3, 3); //someone to hit
	CHECK(!town.tries(0, offence::ASSAULT)); //dead
	town.outside(0, 3, 3);
	CHECK(town.tries(0, offence::ASSAULT).has_value());
	town.inside(0, HOME);
	town.inside(1, HOME);
	CHECK(!town.tries(0, offence::ASSAULT, NIGHT));
	CHECK(town.tries(0, offence::ASSAULT, NOON).has_value());
	town.inside(1, WORK);
	town.inside(0, WORK, true);
	CHECK(!town.tries(0, offence::ASSAULT));
	town.inside(1, HOSPITAL);
	town.inside(0, HOSPITAL); //as a patient
	CHECK(!town.tries(0, offence::ASSAULT));
	if (!town.simulation.cars.all().empty())
	{
		size_t car = town.simulation.cars.all()[0].place;
		town.inside(0, car);
		town.inside(1, car);
		CHECK(!town.tries(0, offence::ASSAULT));
	}

	//a child and a body on the square
	town.outside(0, 4, 4);
	town.outside(25, 4, 4);
	town.outside(2, 4, 4);
	town.dead(2);
	town.simulation.world->edit_agent_location({ 4, 4 }, town.agent(2));
	CHECK(!town.tries(0, offence::ASSAULT));
	CHECK(!town.tries(0, offence::THEFT));
	CHECK(!town.tries(25, offence::DAMAGE)); //a child
	town.outside(3, 4, 4);
	auto done = town.tries(0, offence::ASSAULT);
	CHECK(done && done->victim == 3);
	CHECK(done && done->about == 1);
}

TEST("crime: someone on a bus is where the bus is")
{
	street town;
	town.settings.reach = 0;
	town.start();
	size_t bus = town.simulation.places.add_vehicle(transport_type::BUS, 30);
	town.simulation.places.move(bus, 30, 30);
	town.outside(0, 1, 1);
	town.inside(0, bus);
	town.lives(1, FAR_HOUSE);
	town.start();
	town.outside(1, 9, 9);
	auto done = town.tries(0, offence::BURGLARY);
	CHECK(done && done->result == came_to::DONE && done->household == (int)FAR_HOUSE);
}

TEST("crime: an offence is found out when someone who would know comes to see")
{
	street town;
	town.lives(1, NEXT_DOOR);
	town.lives(25, NEXT_DOOR);
	for (size_t house : { HOME, ANOTHER, FAR_HOUSE }) town.lives(30 + house, house); //children only
	town.settings.reach = 400;
	town.settings.someone_in = 1;
	town.start();
	town.outside(0, 3, 0);
	town.outside(1, 20, 20);
	auto done = town.tries(0, offence::BURGLARY);
	CHECK(done && done->result == came_to::DONE && done->discovered < 0);
	if (!done) return;
	size_t which = town.crime->all().size() - 1;
	CHECK_EQUAL(done->household, (int)NEXT_DOOR); //the only home in reach with anyone living in it
	town.outside(0, 25, 25);
	town.inside(25, NEXT_DOOR); //a child
	town.minute(NOON + 1);
	CHECK_EQUAL(town.crime->all()[which].discovered, -1);
	town.inside(1, NEXT_DOOR);
	town.minute(NOON + 2);
	CHECK_EQUAL(town.crime->all()[which].discovered, (int)NOON + 2);

	//one in the night, when the household is asleep
	town.inside(1, NEXT_DOOR);
	town.outside(0, 3, 0);
	auto at_night = town.tries(0, offence::BURGLARY, A_DAY + NIGHT);
	CHECK(at_night && at_night->result == came_to::DONE && at_night->discovered < 0 && !at_night->victim_saw);
	which = town.crime->all().size() - 1;
	town.minute(A_DAY + 419);
	CHECK_EQUAL(town.crime->all()[which].discovered, -1);
	town.minute(A_DAY + 420);
	CHECK_EQUAL(town.crime->all()[which].discovered, (int)(A_DAY + 420));

	//damage in the park that nobody saw
	street park;
	park.settings.reach = 0;
	park.start();
	park.outside(0, 6, 6);
	auto damage = park.tries(0, offence::DAMAGE);
	CHECK(damage && damage->result == came_to::DONE && damage->place == (int)PARK && damage->never_found && damage->discovered < 0);
}

TEST("crime: each push raises only its own offences")
{
	crime_settings settings;
	settings.by_approval = settings.by_hardship = settings.by_friends = 0;
	crime_traits traits;
	traits.baseline = traits.willingness = traits.minds_approval = traits.minds_hardship = 1;
	std::array<bool, crime_settings::DRAWN> seen;
	seen.fill(true);
	auto raised = [&](const crime_settings& with)
	{
		double baseline[crime_settings::DRAWN], pressed[crime_settings::DRAWN];
		chances_today(with, traits, 0, 100, seen, baseline, pressed);
		std::string which;
		for (size_t o = 0; o < crime_settings::DRAWN; o++)
		{
			CHECK_EQUAL(baseline[o], with.rates[o]);
			which += pressed[o] > 0 ? '1' : '0';
		}
		return which;
	};
	CHECK_EQUAL(raised(settings), "00000000");
	crime_settings one = settings;
	one.by_hardship = 1;
	CHECK_EQUAL(raised(one), "01111000");
	one = settings;
	one.by_approval = 1;
	CHECK_EQUAL(raised(one), "10000011");
	one = settings;
	one.by_friends = 1;
	CHECK_EQUAL(raised(one), "10000001");
}

TEST("crime: what is reported changes nothing that happened, and each step can only lose offences")
{
	std::vector<std::vector<true_offence>> lists;
	for (double reports : { 0.0, 1.0, 0.5 })
	{
		street town;
		for (size_t i = 0; i < 12; i++) town.lives(i, i % 3);
		town.settings.near = 1000;
		town.settings.other_sees = town.settings.victim_sees = 0.3;
		for (size_t o = 0; o < crime_settings::DRAWN; o++) { town.settings.rates[o] = o == 0 ? 0 : 0.1; town.settings.reports[o] = reports; }
		town.start();
		for (size_t i = 0; i < 12; i++) town.outside(i, (uint32_t)(3 + i % 2), 3);
		for (uint32_t count = 0; count < 20 * A_DAY; count++) town.minute(count);
		lists.push_back(town.crime->all());
		uint32_t committed = 0, discovered = 0, reported = 0, recorded = 0, week = 0;
		for (const crime_day& day : town.crime->days())
		{
			for (size_t o = 0; o < crime_settings::DRAWN; o++)
			{
				committed += day.committed[o];
				discovered += day.discovered[o];
				reported += day.reported[o];
				recorded += day.recorded[o];
			}
		}
		for (int o = 0; o < (int)offence::COUNT; o++) week += town.crime->recorded_in_week_ending(19, (offence)o) + town.crime->recorded_in_week_ending(12, (offence)o) + town.crime->recorded_in_week_ending(5, (offence)o);
		CHECK(committed > 100 && committed >= discovered && discovered >= reported && reported >= recorded);
		CHECK_EQUAL((size_t)recorded, town.crime->records().size());
		CHECK_EQUAL(week, recorded); //days 0 to 19, in weeks that do not overlap
		CHECK_EQUAL(recorded > 0, reports > 0);
	}
	CHECK_EQUAL(lists[0].size(), lists[1].size());
	for (size_t i = 0; i < std::min(lists[0].size(), lists[1].size()); i++)
	{
		const true_offence& a = lists[0][i];
		const true_offence& b = lists[1][i];
		CHECK(a.what == b.what && a.result == b.result && a.offender == b.offender && a.minute == b.minute && a.place == b.place
			&& a.victim == b.victim && a.household == b.household && a.known == b.known && a.stranger_saw == b.stranger_saw
			&& a.victim_saw == b.victim_saw && a.discovered == b.discovered);
	}
}

TEST("crime: the police record of an offence that nobody saw says nothing of who did it")
{
	true_offence one;
	one.what = offence::BURGLARY;
	one.offender = 4;
	one.reported = 100;
	police_record record = record_of(one, 1);
	one.offender = 9;
	CHECK(record_of(one, 1) == record);
	CHECK(!record.description && record.suspect == -1);
	one.known = true;
	CHECK_EQUAL(record_of(one, 1).suspect, 9);
}

TEST("crime: pretending expects what would really happen")
{
	auto run = [](bool pretending)
	{
		street town;
		for (size_t i = 0; i < 6; i++) town.lives(i, i % 3);
		town.settings.rates[(size_t)offence::BURGLARY] = 1;
		town.settings.someone_in = 1;
		for (double& chance : town.settings.reports) chance = 1;
		town.start();
		for (size_t i = 0; i < 6; i++) town.outside(i, 3, 3);
		town.crime->pretend(pretending);
		for (uint32_t count = 0; count < 5 * A_DAY; count++) town.minute(count);
		//and everyone comes home, so that all that can be found is
		for (size_t i = 0; i < 6; i++) town.inside(i, i % 3);
		town.minute(5 * A_DAY + NOON);
		crime_expected found = town.crime->expected();
		if (!pretending)
		{
			for (const true_offence& each : town.crime->all())
			{
				found.committed[(size_t)each.what] += each.result == came_to::DONE && each.minute < 5 * A_DAY;
				found.recorded[(size_t)each.what] += each.recorded >= 0;
			}
		}
		else CHECK(town.crime->all().empty() && town.crime->records().empty());
		return found;
	};
	crime_expected real = run(false), pretended = run(true);
	size_t burglary = (size_t)offence::BURGLARY;
	CHECK_EQUAL(real.committed[burglary], 30.0);
	CHECK_EQUAL(pretended.committed[burglary], real.committed[burglary]);
	CHECK(real.recorded[burglary] > 0);
	CHECK_EQUAL(pretended.recorded[burglary], real.recorded[burglary]);
}

TEST("crime: counting it changes nothing else")
{
	for (int town : { 0, 1, 2 }) //approval off, on, and no government
	{
		simulation_options options = a_town({ measure::MASKS, measure::NO_MIXING, measure::SHUT_HOSPITALITY });
		options.town.approval.on = town == 1;
		if (town == 2)
		{
			options.town.government.model = government_model::NONE;
			options.government = nullptr;
		}
		simulation_options counted = options;
		crime_settings& crime = counted.town.crime;
		crime.offences = true;
		crime.uneven = 0;
		for (double& rate : crime.rates) rate = 0.125; //so that everyone means to do something every day, and not all the same thing
		crime.by_approval = crime.by_hardship = crime.by_friends = 5;
		auto three_days = [](Simulation& simulation)
		{
			fingerprint so_far;
			for (int hour = 0; hour < 3 * 24; hour++)
			{
				for (int minute = 0; minute < 60; minute++) simulation.step();
				so_far.add_everyone(simulation);
			}
			so_far.add_next_draw();
			return so_far.value();
		};
		//one at a time, as they share the dice
		uint64_t without = 0;
		{
			Simulation simulation(options);
			CHECK(simulation.crime == nullptr);
			without = three_days(simulation);
		}
		Simulation simulation(counted);
		CHECK_EQUAL(three_days(simulation), without);
		CHECK(simulation.crime != nullptr);
		if (simulation.crime == nullptr) continue;
		uint32_t committed[crime_settings::DRAWN] = {};
		for (const crime_day& day : simulation.crime->days())
		{
			for (size_t o = 0; o < crime_settings::DRAWN; o++) committed[o] += day.committed[o];
		}
		size_t kinds = 0;
		for (uint32_t many : committed) kinds += many > 0;
		CHECK(kinds >= 6);
		CHECK_EQUAL(committed[(size_t)offence::RULE_BREAKING] > 0, town != 2); //with nobody giving orders there are none to break
		CHECK_EQUAL(!simulation.crime->records().empty(), town != 2);
	}
}

TEST("crime: a run writes what happened beside what the police recorded, and a town without it writes nothing")
{
	namespace fs = std::filesystem;
	std::string path = temp_file("covidsim_crime_run.cvsn");
	fs::path start = fs::current_path(), folder = fs::temp_directory_path() / "covidsim_crime_run";
	for (int town : { 0, 1, 2, 3 }) //crime off, on, on with no government, and on with harm
	{
		scenario saved = a_town({}).town;
		saved.crime.effects = town == 3;
		saved.crime.offences = town > 0;
		for (double& rate : saved.crime.rates) rate = 0.125;
		if (town == 2) saved.government.model = government_model::NONE;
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
		bool printed = false;
		for (const std::string& line : files["run.txt"]) printed = printed || line.rfind("Crime: ", 0) == 0;
		CHECK_EQUAL(printed, town > 0);
		for (const char* name : { "crime.csv", "crime true.csv", "crime recorded.csv" }) CHECK_EQUAL(files.count(name) > 0, town > 0);
		CHECK_EQUAL(files.count("crime harm.csv") > 0, town == 3);
		bool said_harm = false;
		for (const std::string& line : files["run.txt"]) said_harm = said_harm || line.find("; hurt ") != std::string::npos;
		CHECK_EQUAL(said_harm, town == 3);
		if (town > 0 && !files["crime true.csv"].empty()) CHECK(files["crime true.csv"][0].ends_with(",reported,recorded,hurt"));
		if (town == 3 && !files["crime harm.csv"].empty())
		{
			const std::vector<std::string>& harm = files["crime harm.csv"];
			CHECK_EQUAL(harm[0], "day,pay lost to crime,newly hurt,hurt,in a bed,no bed,cars gone,places shut,wary,friendships strained,"
				"fallen out,breaches,caught it,caught it during a breach");
			CHECK_EQUAL(harm.size(), 3u);
			for (const std::string& line : harm) CHECK_EQUAL(std::count(line.begin(), line.end(), ','), 13);
		}
		if (town == 0 || files["crime.csv"].empty() || files["crime recorded.csv"].empty()) continue;

		const std::vector<std::string>& daily = files["crime.csv"];
		CHECK_EQUAL(daily[0], "day,offence,chance usual,chance pushed,tried,committed,discovered,reported,recorded");
		CHECK_EQUAL(daily.size(), 1u + 2u * 8u);
		for (size_t i = 1; i < daily.size(); i++) CHECK_EQUAL(daily[i].ends_with(",not recorded,not recorded"), town == 2);
		CHECK(files["crime true.csv"].size() > 100);
		CHECK_EQUAL(files["crime recorded.csv"][0], "number,offence,reported,place,x,y,victim,description,suspect");
		CHECK_EQUAL(files["crime recorded.csv"].size() > 1, town != 2);
	}
	fs::current_path(start);
	fs::remove_all(folder);
	fs::remove(path);
}

TEST("crime: the base rate is in step with the target, and one that cannot be met is refused")
{
	double once = 0, twice = 0;
	CHECK_EQUAL(solve_rate(0.001, 5, 20, once), "");
	CHECK_EQUAL(solve_rate(0.001, 10, 20, twice), "");
	CHECK(std::abs(once - 0.00025) < 1e-12);
	CHECK(std::abs(twice - 2 * once) < 1e-12);
	double untouched = 7;
	CHECK(!solve_rate(0.5, 100, 20, untouched).empty()); //a rate of 2.5
	CHECK(!solve_rate(0.001, 5, 0, untouched).empty());  //nothing was recorded to scale
	CHECK(!solve_rate(0, 5, 20, untouched).empty());
	CHECK(!solve_rate(0.001, -1, 20, untouched).empty());
	CHECK_EQUAL(untouched, 7.0);
}

TEST("crime: a damaged place is shut to everyone, whatever the government says")
{
	const std::vector<building_type> burnt = { building_type::PUB, building_type::SHOP, building_type::GENERIC_WORK,
		building_type::PRIMARY_SCHOOL };
	//no government; one that orders nothing, and so orders everything open; and one that shuts places, but not key workers out
	for (int town : { 0, 1, 2 })
	{
		std::vector<measure> ordered;
		if (town == 2) ordered = { measure::SHUT_HOSPITALITY, measure::SHUT_SCHOOLS, measure::WORK_FROM_HOME };
		for (bool damage : { false, true })
		{
			simulation_options options = a_town(ordered);
			options.town.travel.leave_early_for_work = true;
			if (town == 0)
			{
				options.town.government.model = government_model::NONE;
				options.government = nullptr;
			}
			Simulation simulation(options);
			std::vector<size_t> which;
			for (size_t i = 0; i < simulation.places.count(); i++)
			{
				const Places::building& place = simulation.places.at(i);
				if (!place.station && !place.vehicle && std::find(burnt.begin(), burnt.end(), place.type) != burnt.end()) which.push_back(i);
			}
			CHECK_EQUAL(which.size(), 4u);
			if (damage) for (size_t i : which)
			{
				simulation.places.damage(i, true);
				CHECK(!simulation.places.serving(i, 720, CONSTANTS::DAY_OF_THE_WEEK::MONDAY));
			}

			size_t inside = 0, waited = 0;
			std::vector<int> at_a_door(simulation.agents.size());
			for (int minute = 0; minute < 2 * 1440; minute++)
			{
				simulation.step();
				for (size_t i : which) inside += simulation.places.at(i).inside.size();
				for (size_t a = 0; a < simulation.agents.size(); a++)
				{
					const Agent& agent = *simulation.agents[a];
					bool there = false;
					for (size_t i : which)
					{
						const Places::building& place = simulation.places.at(i);
						there = there || (agent.get_inside() == NOWHERE && agent.get_location() == std::make_pair(place.x, place.y));
					}
					at_a_door[a] = there ? at_a_door[a] + 1 : 0;
					waited += at_a_door[a] == 10;
				}
			}
			if (damage)
			{
				CHECK_EQUAL(inside, 0u);
				CHECK_EQUAL(waited, 0u);
			}
			else CHECK(inside > 0);
		}
	}
}

TEST("crime: what it costs comes off a household's pay, and never counts twice")
{
	using DAY = CONSTANTS::DAY_OF_THE_WEEK;
	enum : int { PUB, OFFICE, SCHOOL };
	scenario_editor editor;
	editor.start(scenario());
	std::ostringstream out;
	for (const char* command : { "place pub 5 5 staff=5", "place work 9 9 staff=5", "place primary-school 3 3 staff=2" })
	{
		CHECK_EQUAL(run_command(editor, command, out), "");
	}
	Places places(editor.town());
	population_plan population;
	population.houses = { 0, 1, 2, 3 }; //only how many there are matters here
	auto person = [&](int house, int works, uint8_t rest_days = 0)
	{
		person_plan plan;
		plan.age = 40;
		plan.house = house;
		plan.daily_place = works;
		plan.staff = works != NOWHERE;
		plan.rest_days = rest_days;
		population.people.push_back(plan);
	};
	person(0, PUB);
	person(0, PUB);
	person(1, OFFICE);
	person(2, NOWHERE);
	person(3, SCHOOL);
	person(NOWHERE, PUB, 1 << (int)DAY::MONDAY);
	std::vector<std::shared_ptr<Agent>> agents;
	for (size_t i = 0; i < population.people.size(); i++) agents.push_back(std::make_shared<Agent>());
	money_settings settings;

	Money taken(settings, population);
	taken.take(1, 1); //one of two earners
	taken.take(2, 1);
	taken.take(3, 0.2); //nobody earns there, so it is a whole day's pay
	CHECK_EQUAL(taken.hardship(0), 0.5);
	CHECK_EQUAL(taken.hardship(2), 1.0);
	CHECK_EQUAL(taken.hardship(3), 0.2);
	for (size_t i = 0; i < population.people.size(); i++) CHECK_EQUAL(taken.lost(i), 0.0);

	//kept from work by crime: only where they do not pay for a day not worked, and not on a day off
	Money kept(settings, population);
	std::vector<bool> from_work = { true, false, true, true, true, true };
	kept.end_the_day(places, DAY::MONDAY, agents, {}, from_work);
	CHECK_EQUAL(kept.hardship(0), 0.5); //the pub
	CHECK_EQUAL(kept.hardship(2), 0.0); //the office works from home
	CHECK_EQUAL(kept.hardship(4), 0.0); //and government pay goes on
	CHECK_EQUAL(kept.hardship(5), 0.0); //a day off
	for (size_t i = 0; i < population.people.size(); i++) CHECK_EQUAL(kept.lost(i), 0.0);

	//hurt, or burnt out, and shut by order besides: the day is lost once
	places.order_shut(PUB, true);
	Money shut(settings, population), both(settings, population);
	shut.end_the_day(places, DAY::TUESDAY, agents);
	both.end_the_day(places, DAY::TUESDAY, agents, {}, from_work);
	for (size_t i = 0; i < population.people.size(); i++)
	{
		CHECK_EQUAL(both.hardship(i), shut.hardship(i));
		CHECK_EQUAL(both.lost(i), shut.lost(i));
	}
	CHECK_EQUAL(both.lost(0), 1.0);
	//as when fear kept them off
	places.order_shut(PUB, false);
	Money afraid(settings, population);
	afraid.end_the_day(places, DAY::TUESDAY, agents, { true }, from_work);
	CHECK_EQUAL(afraid.hardship(0), 0.5);
}

namespace
{
	// A street where offences hurt, with a grown-up living next door and nothing left to luck.
	void harmful(street& town)
	{
		town.settings.effects = true;
		town.settings.violence = town.settings.injury = town.settings.hurt_by_fire = 1;
		town.settings.near = 1000; //anyone on a square is near
		town.settings.reach = 400;
		town.settings.someone_in = 1;
		town.settings.about_halves = 0;
	}
}

TEST("crime: only a living grown-up is hurt, and only as the chances say")
{
	//assault
	{
		street town;
		harmful(town);
		town.start();
		town.outside(0, 3, 3);
		town.outside(1, 3, 3);
		town.outside(20, 3, 3); //a child
		auto done = town.tries(0, offence::ASSAULT);
		CHECK(done && done->hurt == 1);
		CHECK_EQUAL(town.crime->news().size() >= 1, true);
		if (!town.crime->news().empty())
		{
			const crime_news& news = town.crime->news().front();
			CHECK(news.committed);
			CHECK(news.hurt == std::vector<uint32_t>{ 1 });
			CHECK_EQUAL(news.listed, town.crime->all().size() - 1);
		}
		town.minute(NOON + 1); //which empties the news before anything else
		CHECK(town.crime->news().empty());
	}
	//a burglary with only children in, or a grown-up asleep, hurts nobody; with one awake, that one
	for (int who : { 0, 1, 2 }) //a child, a sleeper, someone awake
	{
		street town;
		harmful(town);
		town.lives(1, NEXT_DOOR);
		town.lives(20, NEXT_DOOR);
		town.start();
		town.outside(0, 3, 0);
		town.inside(20, NEXT_DOOR);
		if (who > 0) town.inside(1, NEXT_DOOR);
		auto done = town.tries(0, offence::BURGLARY, who == 1 ? A_DAY + NIGHT : NOON);
		CHECK(done && done->result == came_to::DONE);
		if (done) CHECK_EQUAL(done->hurt, who == 2 ? 1u : 0u);
		if (who == 2 && !town.crime->news().empty()) CHECK(town.crime->news().front().hurt == std::vector<uint32_t>{ 1 });
	}
	//arson: every grown-up inside, asleep or staff, and no child and nobody dead
	{
		street town;
		harmful(town);
		town.settings.arson = 1;
		town.settings.reach = 0;
		town.start();
		town.outside(0, 5, 5);
		town.inside(1, SHOP, true);
		town.inside(2, SHOP);
		town.inside(20, SHOP);
		town.inside(3, SHOP);
		town.agent(3).set_infection_state(Agent::infection_state::DEAD);
		auto done = town.tries(0, offence::DAMAGE);
		CHECK(done && done->result == came_to::DONE && done->arson);
		if (done) CHECK_EQUAL(done->hurt, 2u);
	}
	//with effects off nobody is, and none of it while pretending
	for (bool pretending : { false, true })
	{
		street town;
		harmful(town);
		town.settings.effects = pretending;
		town.start();
		town.crime->pretend(pretending);
		town.outside(0, 3, 3);
		town.outside(1, 3, 3);
		auto done = town.tries(0, offence::ASSAULT);
		CHECK(done && done->hurt == 0);
		CHECK_EQUAL(town.crime->news().empty(), pretending);
		if (!pretending && !town.crime->news().empty()) CHECK(town.crime->news().front().hurt.empty());
	}
}

TEST("crime: how often it is reported changes no harm")
{
	std::vector<uint32_t> hurt[2];
	for (int all : { 0, 1 })
	{
		street town;
		harmful(town);
		town.settings.injury = 0.5;
		for (double& chance : town.settings.reports) chance = all;
		town.start();
		town.outside(0, 3, 3);
		town.outside(1, 3, 3);
		for (uint32_t day = 0; day < 200; day++)
		{
			auto done = town.tries(0, offence::ASSAULT, day * A_DAY + NOON);
			CHECK(done.has_value());
			if (done) hurt[all].push_back(done->hurt);
		}
	}
	CHECK(hurt[0] == hurt[1]);
	size_t many = (size_t)std::count(hurt[0].begin(), hurt[0].end(), 1u);
	CHECK(many > 60 && many < 140);
}

TEST("crime: a home burgled lately draws the next burglar more, when asked to")
{
	for (bool effects : { false, true })
	{
		street town;
		harmful(town);
		town.settings.effects = effects;
		town.settings.again = 3;
		town.settings.again_for = 3650;
		town.settings.someone_in = 0; //so that nothing more is burgled once someone is in
		town.lives(18, NEXT_DOOR);
		town.lives(19, ANOTHER);
		town.start();
		std::vector<size_t> burglars;
		for (size_t i = 0; i < 18 && burglars.size() < 8; i++)
		{
			if (!town.friends(i, 18) && !town.friends(i, 19)) burglars.push_back(i);
		}
		CHECK_EQUAL(burglars.size(), 8u);
		for (size_t i : burglars) town.outside(i, 2, 1);
		town.outside(18, 20, 20);
		town.outside(19, 20, 20);
		auto first = town.tries(burglars[0], offence::BURGLARY, NOON);
		CHECK(first && first->result == came_to::DONE);
		if (!first) continue;
		town.inside(18, NEXT_DOOR);
		town.inside(19, ANOTHER);
		size_t same = 0, other = 0;
		for (uint32_t day = 1; day <= 2500; day++)
		{
			for (size_t i : burglars)
			{
				auto next = town.tries(i, offence::BURGLARY, day * A_DAY + NOON);
				CHECK(next && next->result == came_to::PUT_OFF);
				if (next) (next->household == first->household ? same : other)++;
			}
		}
		CHECK_EQUAL(same + other, 20000u);
		double ratio = (double)same / other;
		if (effects) CHECK(ratio > 3.6 && ratio < 4.4);
		else CHECK(ratio > 0.9 && ratio < 1.1);
	}
}

TEST("crime: whoever breaks a rule really breaks it until midnight")
{
	const std::vector<measure> all = { measure::MASKS, measure::NO_MIXING, measure::STAY_AT_HOME };
	street town(all);
	town.settings.breaches = true;
	town.settings.near = 1000;
	town.start();
	Governance& government = *town.simulation.governance;
	Places& places = town.simulation.places;
	Behaviour& behaviour = town.simulation.behaviour;
	size_t me = 0;
	while (me < 20 && !(government.keeps_to(me, measure::MASKS) && government.keeps_to(me, measure::NO_MIXING)
		&& government.keeps_to(me, measure::STAY_AT_HOME))) me++;
	CHECK(me < 20);
	if (me == 20) return;
	auto out_and_about = [&] { return behaviour.may_go_to(me, building_type::PUB, true); };

	town.inside(me, SHOP);
	government.pass_a_minute(1, places, town.simulation.agents);
	CHECK(town.agent(me).lets_out() < 1); //masked
	CHECK(!behaviour.may_meet(me));
	CHECK(!out_and_about());

	government.break_rule(town.agent(me), places, choice::MASKS);
	CHECK_EQUAL(town.agent(me).lets_out(), 1.0); //that same minute
	CHECK(!government.keeps_to(me, measure::MASKS));
	CHECK(!behaviour.may_meet(me) && !out_and_about()); //and nothing else

	government.stop_breaking(me);
	government.break_rule(town.agent(me), places, choice::NO_MIXING);
	//they were still staying at home, which by itself keeps them from mixing
	CHECK(!behaviour.may_meet(me));
	CHECK(!government.keeps_to(me, measure::NO_MIXING) && government.keeps_to(me, measure::STAY_AT_HOME));

	//with both ordered, whoever breaks staying at home may call on friends too
	government.stop_breaking(me);
	Harm harm(town.settings, town.population, town.seed, 0);
	harm.break_rule(town.agent(me), choice::STAY_AT_HOME, NOON, places, government);
	CHECK(out_and_about());
	CHECK(behaviour.may_meet(me));
	CHECK(government.keeps_to(me, measure::MASKS));
	CHECK(government.breaking(me));

	//and it all ends at midnight and not before
	auto midnight = [&](uint32_t count)
	{
		harm.end_what_is_over(count, places, town.simulation.cars, behaviour, &government, town.simulation.agents);
	};
	midnight(A_DAY - 1);
	CHECK(out_and_about());
	midnight(A_DAY);
	CHECK(!out_and_about() && !behaviour.may_meet(me) && !government.breaking(me));

	//a rule broken as a crime goes the same way, by way of the news
	town.outside(me, 3, 3);
	std::optional<true_offence> done;
	for (uint32_t day = 0; day < 40 && !(done && done->rule == (int)choice::STAY_AT_HOME); day++)
	{
		done = town.tries(me, offence::RULE_BREAKING, day * A_DAY + NOON);
		CHECK(done && done->result == came_to::DONE);
	}
	CHECK(done && done->rule == (int)choice::STAY_AT_HOME);
	CHECK(!government.breaking(me)); //looking changes nothing
	auto happen = [&](Harm& which)
	{
		which.happen(*town.crime, NOON, places, town.simulation.cars, behaviour, &government, nullptr, nullptr, town.simulation.agents);
	};
	happen(harm);
	CHECK(government.breaking(me));
	CHECK(out_and_about() && behaviour.may_meet(me));
	//and not where breaches are off
	government.stop_breaking(me);
	crime_settings off = town.settings;
	off.breaches = false;
	off.effects = true;
	Harm other(off, town.population, town.seed, 0);
	happen(other);
	CHECK(!government.breaking(me));
}

TEST("crime: whoever is too frightened to go out stays in, breach or no breach")
{
	simulation_options options = a_town({ measure::STAY_AT_HOME, measure::NO_MIXING });
	options.town.approval.on = true;
	options.town.approval.worry_close = 1;
	for (double& strength : options.town.approval.by_worry) strength = 1;
	options.town.crime.offences = options.town.crime.breaches = true;
	Simulation simulation(options);
	std::vector<person_news> news(simulation.agents.size());
	for (person_news& one : news) one.someone_close_ill = true;
	simulation.approval->start_the_day(0, orders(), town_news(), news);
	simulation.approval->start_the_day(1, orders(), town_news(), news);
	simulation.governance->pass_a_minute(0, simulation.places, simulation.agents);
	size_t frightened = 0;
	for (size_t i = 0; i < simulation.agents.size(); i++)
	{
		if (!simulation.approval->stays_in_unasked(i)) continue;
		frightened++;
		simulation.governance->break_rule(*simulation.agents[i], simulation.places, choice::STAY_AT_HOME);
		CHECK(!simulation.behaviour.may_go_to(i, building_type::PUB, true));
		CHECK(!simulation.behaviour.may_meet(i));
	}
	CHECK(frightened > 0);
}

TEST("crime: infections during a breach are counted, whichever side of it")
{
	enum { NEITHER, CAUGHT_IN_BREACH, GIVER_IN_BREACH_INDOORS, GIVER_OUTDOORS_NEAR, GIVER_OUTDOORS_FAR, BOTH_KINDS };
	for (int how : { NEITHER, CAUGHT_IN_BREACH, GIVER_IN_BREACH_INDOORS, GIVER_OUTDOORS_NEAR, GIVER_OUTDOORS_FAR, BOTH_KINDS })
	{
		street town({ measure::STAY_AT_HOME });
		town.settings.breaches = true;
		town.start();
		Governance& government = *town.simulation.governance;
		const size_t caught = 0, giver = 1, bystander = 2;
		if (how == GIVER_OUTDOORS_NEAR || how == GIVER_OUTDOORS_FAR)
		{
			town.outside(caught, 10, 10);
			town.outside(giver, how == GIVER_OUTDOORS_NEAR ? 11 : 14, 10);
		}
		else
		{
			town.inside(caught, SHOP);
			town.inside(giver, SHOP);
		}
		town.outside(bystander, 20, 20);
		town.agent(giver).set_infection_state(Agent::infection_state::INFECTED);
		Harm harm(town.settings, town.population, town.seed, 1);
		auto breaks = [&](size_t who) { harm.break_rule(town.agent(who), choice::STAY_AT_HOME, NOON, town.simulation.places, government); };
		if (how == CAUGHT_IN_BREACH || how == BOTH_KINDS) breaks(caught);
		if (how == GIVER_IN_BREACH_INDOORS || how == GIVER_OUTDOORS_NEAR || how == GIVER_OUTDOORS_FAR || how == BOTH_KINDS) breaks(giver);
		breaks(bystander); //who is nowhere near
		harm.note_infections(NOON, { &town.agent(caught) }, &government, town.simulation.agents);
		CHECK_EQUAL(harm.days().size(), 1u);
		if (harm.days().empty()) continue;
		CHECK_EQUAL(harm.days()[0].caught, 1u);
		CHECK_EQUAL(harm.days()[0].caught_in_breach, (how == NEITHER || how == GIVER_OUTDOORS_FAR) ? 0u : 1u);
	}
}

namespace
{
	// A town of its own for harm done by hand: nothing happens unless a test makes it, and nobody catches anything.
	struct hurting
	{
		simulation_options options;
		std::unique_ptr<Simulation> simulation;
		uint32_t count = 0; // the next minute to be passed

		hurting(const std::vector<std::string>& places, int people, bool approval = false)
		{
			scenario_editor editor;
			editor.start(scenario());
			std::ostringstream out;
			std::vector<std::string> commands = places;
			for (const char* command : { "set crime.offences on", "set crime.effects on", "set disease.infection_chance 0",
				"set disease.hospital_chance 0,0,0,0,0", "set government rules" }) commands.push_back(command);
			commands.push_back("set crime.rates 1e-12,0,0,0,0,0,0,0");
			for (const std::string& command : commands)
			{
				std::string problem = run_command(editor, command, out);
				if (!problem.empty()) CHECK_EQUAL(command + (": " + problem), "");
			}
			options.seed = 17;
			options.town = editor.town();
			options.town.people = people;
			options.town.approval.on = approval;
			options.government = [](const government_settings&) { return std::make_unique<Says>(orders()); };
			simulation = std::make_unique<Simulation>(options);
		}
		void until(uint32_t minute) { while (count < minute) { simulation->step(); count++; } }
		Agent& agent(size_t i) { return *simulation->agents[i]; }
		const person_plan& plan(size_t i) const { return simulation->population.people[i]; }
		int home(size_t i) const { return plan(i).house == NOWHERE ? NOWHERE : (int)simulation->population.houses[(size_t)plan(i).house]; }
		building_type type_of(int place) const { return simulation->places.at((size_t)place).type; }
		// A grown-up on the staff of this kind of place who works on the first three days, or -1.
		int staff_of(building_type type, int after = -1) const
		{
			using DAY = CONSTANTS::DAY_OF_THE_WEEK;
			for (size_t i = (size_t)(after + 1); i < simulation->agents.size(); i++)
			{
				const person_plan& who = plan(i);
				if (who.staff && who.daily_place != NOWHERE && who.house != NOWHERE && type_of(who.daily_place) == type
					&& !who.rests_on(DAY::MONDAY) && !who.rests_on(DAY::TUESDAY) && !who.rests_on(DAY::WEDNESDAY)
					&& who.shift_starts >= 360 && who.shift_starts <= 720) return (int)i;
			}
			return -1;
		}
	};

	const std::vector<std::string> ITS_PLACES = { "fill house 0 0 5 9", "place pub 12 5 capacity=60 staff=20",
		"place supermarket 13 9 capacity=60 staff=9", "place work 9 5 staff=40 capacity=40", "place park 11 2",
		"place hospital 15 5 staff=20 beds=40" };
}

TEST("crime: someone hurt is off work and at home until the day they are better")
{
	hurting town(ITS_PLACES, 200);
	int me = town.staff_of(building_type::GENERIC_WORK);
	CHECK(me >= 0);
	if (me < 0) return;
	town.until(600);
	CHECK(town.simulation->harm != nullptr);
	if (town.simulation->harm == nullptr) return;
	town.simulation->harm->injure(town.agent(me), town.count, 2, 0);
	CHECK(town.agent(me).hurt() && !town.agent(me).hurt_needs_bed());
	town.until(900);
	CHECK_EQUAL(town.agent(me).get_inside(), town.home(me));
	size_t at_work = 0;
	while (town.count < 600 + 2 * 1440)
	{
		town.until(town.count + 1);
		at_work += town.agent(me).get_inside() == town.plan(me).daily_place;
	}
	CHECK_EQUAL(at_work, 0u);
	town.until(town.count + 1);
	CHECK(!town.agent(me).hurt());
	//and back to work on the next day they are due
	uint32_t due = 3 * 1440 + town.plan(me).shift_starts;
	town.until(due + 90);
	CHECK_EQUAL(town.agent(me).get_inside(), town.plan(me).daily_place);
}

TEST("crime: someone hurt takes a bed when they need one, and keeps it if they fall ill")
{
	hurting town(ITS_PLACES, 200);
	//hospital staff who are on duty early on the first afternoon
	std::vector<int> on_duty;
	for (size_t i = 0; i < 200; i++)
	{
		const person_plan& who = town.plan(i);
		if (who.staff && who.daily_place != NOWHERE && who.house != NOWHERE && town.type_of(who.daily_place) == building_type::HOSPITAL
			&& !who.rests_on(CONSTANTS::DAY_OF_THE_WEEK::MONDAY) && between_times(800, who.shift_starts, who.shift_ends)) on_duty.push_back((int)i);
	}
	int me = town.staff_of(building_type::GENERIC_WORK);
	int nurse = on_duty.size() > 0 ? on_duty[0] : -1, other = on_duty.size() > 1 ? on_duty[1] : -1;
	CHECK(me >= 0 && nurse >= 0 && other >= 0);
	if (me < 0 || nurse < 0 || other < 0) return;
	town.until(800);
	Harm& harm = *town.simulation->harm;
	harm.injure(town.agent(me), town.count, 6, 5);
	harm.injure(town.agent(nurse), town.count, 3, 3);
	harm.injure(town.agent(other), town.count, 3, 0);
	town.until(1000);
	for (int who : { me, nurse })
	{
		Agent& agent = town.agent(who);
		CHECK(agent.get_inside() != NOWHERE && town.type_of(agent.get_inside()) == building_type::HOSPITAL);
		CHECK(agent.in_injury_bed() && agent.in_a_bed() && !agent.in_hospital() && !agent.had_care() && !agent.working_here());
	}
	CHECK_EQUAL(town.agent(other).get_inside(), town.home(other)); //a hurt nurse who needs no bed goes home

	//falling badly ill in the bed they have
	int bed = town.agent(me).get_inside();
	town.agent(me).set_needs_care(true);
	town.agent(me).set_ready_for_care(true);
	town.until(town.count + 2);
	CHECK_EQUAL(town.agent(me).get_inside(), bed);
	CHECK(town.agent(me).in_hospital() && !town.agent(me).in_injury_bed() && town.agent(me).had_care());
	town.agent(me).set_needs_care(false);
	town.agent(me).set_ready_for_care(false);
	town.until(town.count + 2);
	CHECK_EQUAL(town.agent(me).get_inside(), bed);
	CHECK(!town.agent(me).in_hospital() && town.agent(me).in_injury_bed());

	town.until(800 + 5 * 1440 + 200);
	CHECK(town.agent(me).hurt() && !town.agent(me).hurt_needs_bed() && !town.agent(me).in_a_bed());
	CHECK_EQUAL(town.agent(me).get_inside(), town.home(me));
}

TEST("crime: the hurt are no patients of the epidemic, and with no bed they go home and are listed once")
{
	//a hospital with room for three, and one house for only some of the town, so that some have no home
	hurting town({ "fill house 0 0 1 1", "place park 11 2", "place hospital 15 5 beds=3" }, 30);
	std::vector<size_t> housed, homeless;
	for (size_t i = 0; i < 30; i++)
	{
		if (town.plan(i).age < 18) continue;
		(town.home(i) == NOWHERE ? homeless : housed).push_back(i);
	}
	CHECK(housed.size() >= 4 && !homeless.empty());
	if (housed.size() < 4 || homeless.empty()) return;
	town.until(700);
	Harm& harm = *town.simulation->harm;
	std::vector<size_t> hurt(housed.begin(), housed.begin() + 4);
	hurt.push_back(homeless[0]);
	for (size_t i : hurt) harm.injure(town.agent(i), town.count, 4, 4);
	town.until(3000);
	size_t in_a_bed = 0;
	for (size_t i : hurt)
	{
		in_a_bed += town.agent(i).in_injury_bed();
		if (!town.agent(i).in_injury_bed() && town.home(i) != NOWHERE) CHECK_EQUAL(town.agent(i).get_inside(), town.home(i));
		if (!town.agent(i).in_injury_bed() && town.home(i) == NOWHERE) CHECK_EQUAL(town.agent(i).get_inside(), NOWHERE);
	}
	CHECK_EQUAL(in_a_bed, 3u);
	CHECK_EQUAL(town.simulation->behaviour.no_injury_bed().size(), 2u);
	CHECK(town.simulation->behaviour.no_bed().empty());
	CHECK_EQUAL(town.simulation->governance->what_it_knows().in_hospital, 0u);
	CHECK_EQUAL(town.simulation->infection->num_in_hospital(), 0u);
}

TEST("crime: a day's pay is lost when someone is hurt, with approval or without")
{
	for (bool approval : { false, true })
	{
		hurting town(ITS_PLACES, 200, approval);
		int me = town.staff_of(building_type::PUB);
		CHECK(me >= 0);
		if (me < 0) return;
		town.until(10);
		town.simulation->harm->injure(town.agent(me), town.count, 1, 0);
		town.until(1440);
		CHECK_EQUAL(town.simulation->money->hardship(me), 0.0);
		town.until(1441);
		CHECK(town.simulation->money->hardship(me) > 0);
		CHECK_EQUAL(town.simulation->money->lost(me), 0.0);
	}
}

TEST("crime: what is found to be taken is lost, and nothing for a car")
{
	for (double losses : { 1.0, 2.0 })
	{
		street town;
		town.settings.effects = true;
		town.settings.injury = 0;
		town.settings.near = 1000;
		town.settings.losses = losses;
		town.lives(1, NEXT_DOOR);
		town.start();
		town.outside(0, 3, 3);
		town.outside(1, 3, 3);
		Money money(money_settings(), town.population);
		Harm harm(town.settings, town.population, town.seed, 0);
		auto done = town.tries(0, offence::THEFT);
		CHECK(done && done->discovered >= 0);
		harm.happen(*town.crime, NOON, town.simulation.places, town.simulation.cars, town.simulation.behaviour,
			town.simulation.governance.get(), nullptr, &money, town.simulation.agents);
		CHECK_EQUAL(money.hardship(1), 0.2 * losses);
		CHECK_EQUAL(money.hardship(0), 0.0);
	}
}

TEST("crime: a car can be taken from anywhere it stands, and nobody is stranded")
{
	for (bool limits : { false, true })
	{
		scenario_editor editor;
		editor.start(scenario());
		std::ostringstream out;
		std::vector<const char*> commands = { "fill house 0 0 5 9", "place pub 28 5 capacity=60 staff=20", "place supermarket 20 27 capacity=60 staff=9",
			"place work 28 28 staff=60 capacity=60", "place park 11 2", "set cars.owned 1", "set cars.furthest_walk 4", "set government rules",
			"set crime.offences on", "set crime.effects on", "set crime.rates 1e-12,0,0,0,0,0,0,0" };
		commands.push_back(limits ? "set parking.limits on" : "set parking.limits off");
		for (const char* command : commands)
		{
			std::string problem = run_command(editor, command, out);
			if (!problem.empty()) CHECK_EQUAL(command + (": " + problem), "");
		}
		simulation_options options;
		options.seed = 5;
		options.town = editor.town();
		options.town.people = 200;
		options.government = [](const government_settings&) { return std::make_unique<Says>(orders()); };
		Simulation simulation(options);
		Cars& cars = simulation.cars;
		Places& places = simulation.places;
		CHECK_EQUAL(cars.parking().limited(), limits);

		size_t taken_away = 0, from_home = 0, from_elsewhere = 0, wrong = 0, longest = 0;
		std::vector<size_t> still(simulation.agents.size());
		std::vector<std::pair<uint32_t, uint32_t>> was(simulation.agents.size());
		const uint32_t BURNT = UINT32_MAX;
		for (uint32_t count = 0; count < 4 * 1440; count++)
		{
			//all through the first two days, every parked and empty car goes, for a few hours
			if (count < 2 * 1440 && count % 23 == 0)
			{
				for (size_t i = 0; i < cars.all().size(); i++)
				{
					const Cars::car& car = cars.all()[i];
					if (car.gone || car.moving || !places.at(car.place).inside.empty()) continue;
					bool home = places.at(car.place).x == car.own_x && places.at(car.place).y == car.own_y;
					(home ? from_home : from_elsewhere)++;
					taken_away++;
					cars.take_away(car.place, i == 0 ? BURNT : count + 300, places);
				}
			}
			simulation.step();
			size_t spaces = 0;
			for (const Cars::car& car : cars.all())
			{
				spaces += !car.moving && !car.gone && car.space != NOWHERE;
				wrong += car.gone && (car.moving || !places.at(car.place).inside.empty() || car.space != NOWHERE || car.taken_by != NOWHERE);
				wrong += car.gone && car.gone_until != BURNT && count > car.gone_until; //back when due
			}
			size_t taken = 0;
			for (size_t kind = 0; kind < (size_t)parking_kind::COUNT; kind++) taken += cars.parking().all_of((parking_kind)kind).taken;
			wrong += limits && taken != spaces;
			for (size_t a = 0; a < simulation.agents.size(); a++)
			{
				const Agent& agent = *simulation.agents[a];
				bool stuck = cars.waiting(a) || (agent.get_inside() == NOWHERE || places.at((size_t)agent.get_inside()).car);
				still[a] = stuck && agent.get_location() == was[a] ? still[a] + 1 : 0;
				was[a] = agent.get_location();
				longest = std::max(longest, still[a]);
			}
		}
		CHECK(simulation.harm != nullptr);
		CHECK(from_home > 0 && from_elsewhere > 0 && taken_away > 100);
		CHECK_EQUAL(wrong, 0u);
		CHECK(longest < 1440);
		CHECK(cars.all().size() > 1 && cars.all()[0].gone);
		size_t gone = 0;
		for (const Cars::car& car : cars.all()) gone += car.gone;
		CHECK_EQUAL(gone, 1u);
		CHECK(cars.journeys() > 0);
	}
}

TEST("crime: what is burnt is shut until it is mended")
{
	hurting town({ "fill house 0 0 5 9", "place pub 12 5 capacity=60 staff=20", "place hospital 15 5 staff=9 beds=10" }, 100);
	Simulation& simulation = *town.simulation;
	int pub = -1, hospital = -1;
	for (size_t i = 0; i < simulation.places.count(); i++)
	{
		if (simulation.places.at(i).type == building_type::PUB) pub = (int)i;
		if (simulation.places.at(i).type == building_type::HOSPITAL) hospital = (int)i;
	}
	town.until(1440 + 1200);
	CHECK(!simulation.places.at((size_t)pub).inside.empty());
	size_t home = simulation.population.houses[0];
	while (simulation.places.at(home).inside.empty() && town.count < 3000) town.until(town.count + 1);
	uint32_t lit = town.count;
	size_t at_home = simulation.places.at(home).inside.size();
	Harm& harm = *simulation.harm;
	auto burn = [&](size_t place, uint32_t days) { harm.burn(place, town.count, days, simulation.places, simulation.cars); };
	burn((size_t)pub, 3);
	burn((size_t)pub, 1); //which does not mend it any sooner
	burn(home, 3);
	burn((size_t)hospital, 3);
	CHECK(simulation.places.at((size_t)pub).damaged && simulation.places.at((size_t)pub).inside.empty());
	CHECK(!simulation.places.at(home).damaged && !simulation.places.at((size_t)hospital).damaged);
	CHECK_EQUAL(simulation.places.at(home).inside.size(), at_home);
	size_t inside = 0;
	while (town.count < lit + 3 * 1440)
	{
		town.until(town.count + 1);
		inside += simulation.places.at((size_t)pub).inside.size();
	}
	CHECK_EQUAL(inside, 0u);
	town.until(town.count + 1);
	CHECK(!simulation.places.at((size_t)pub).damaged);
	town.until(town.count + 1440);
	CHECK(!simulation.places.at((size_t)pub).inside.empty() || (simulation.places.within_hours((size_t)pub, 0, CONSTANTS::DAY_OF_THE_WEEK::MONDAY)));
}

TEST("crime: a fire that nobody saw is found when the place would next have opened")
{
	hurting town({ "fill house 0 0 5 9", "place pub 12 5 capacity=60 staff=20 hours=10:00-22:00",
		"set crime.arson 1", "set crime.reach 0", "set crime.about_halves 0" }, 100);
	Simulation& simulation = *town.simulation;
	town.until(1440 + 180); //three in the morning
	size_t who = 0;
	while (town.plan(who).age < 18) who++;
	simulation.places.leave(town.agent(who));
	simulation.world->edit_agent_location(std::make_pair(12u, 5u), town.agent(who));
	town.agent(who).set_hurt(false);
	crime_view view{ simulation.places, *simulation.world, simulation.cars, simulation.behaviour, simulation.governance.get(),
		nullptr, simulation.money.get(), simulation.agents };
	auto done = simulation.crime->attempt(who, offence::DAMAGE, { town.count, 180, CONSTANTS::DAY_OF_THE_WEEK::TUESDAY }, view);
	CHECK(done && done->result == came_to::DONE && done->arson && done->discovered < 0);
	if (!done) return;
	size_t which = simulation.crime->all().size() - 1;
	simulation.harm->happen(*simulation.crime, town.count, simulation.places, simulation.cars, simulation.behaviour,
		simulation.governance.get(), nullptr, simulation.money.get(), simulation.agents);
	CHECK(simulation.places.at((size_t)done->place).damaged);
	town.until(1440 + 700);
	CHECK_EQUAL(simulation.crime->all()[which].discovered, 1440 + 600);
}

TEST("crime: a stolen car is gone for some days, and a burnt one for good")
{
	for (offence what : { offence::CAR_THEFT, offence::DAMAGE })
	{
		street town;
		town.settings.effects = true;
		town.settings.reach = 0;
		town.settings.about_halves = 0;
		town.settings.arson = 1;
		town.start();
		const Cars::car& car = town.simulation.cars.all().front();
		const Places::building& parked = town.simulation.places.at(car.place);
		town.outside(0, parked.x, parked.y);
		Harm harm(town.settings, town.population, town.seed, 0);
		std::optional<true_offence> done;
		//there may be a house on the square to damage instead
		for (uint32_t day = 0; day < 60 && !(done && done->place == (int)car.place); day++) done = town.tries(0, what, day * A_DAY + NOON);
		CHECK(done && done->result == came_to::DONE && done->place == (int)car.place);
		if (!done) continue;
		harm.happen(*town.crime, NOON, town.simulation.places, town.simulation.cars, town.simulation.behaviour,
			town.simulation.governance.get(), nullptr, nullptr, town.simulation.agents);
		CHECK(car.gone);
		if (what == offence::DAMAGE) CHECK_EQUAL(car.gone_until, UINT32_MAX);
		else CHECK(car.gone_until >= NOON + 3 * A_DAY && car.gone_until <= NOON + 14 * A_DAY);
	}
}

TEST("crime: friends who have fallen out neither visit, ask one another along nor give lifts")
{
	size_t visits[2] = {}, asked[2] = {}, lifts[2] = {};
	for (int fallen : { 0, 1 })
	{
		scenario_editor editor;
		editor.start(scenario());
		std::ostringstream out;
		for (const char* command : { "fill house 0 0 5 9", "place pub 28 5 capacity=60 staff=20", "place park 11 2",
			"place supermarket 20 27 capacity=60 staff=9", "set cars.owned 0.6", "set cars.furthest_walk 4", "set cars.friend_lifts 1",
			"set meet_ups 1" })
		{
			std::string problem = run_command(editor, command, out);
			if (!problem.empty()) CHECK_EQUAL(command + (": " + problem), "");
		}
		simulation_options options;
		options.seed = 5;
		options.town = editor.town();
		options.town.people = 200;
		Simulation simulation(options);
		Behaviour& behaviour = simulation.behaviour;
		std::vector<size_t> known(options.town.people);
		for (int count = 0; count < 30 * 1440; count++)
		{
			//those made since included
			if (fallen)
			{
				for (size_t i = 0; i < simulation.agents.size(); i++)
				{
					if (behaviour.friends_of(i).size() == known[i]) continue;
					known[i] = behaviour.friends_of(i).size();
					for (uint32_t other : behaviour.friends_of(i)) behaviour.strain(i, other, 1);
				}
			}
			simulation.step();
			if (count % 30 != 29) continue;
			asked[fallen] += behaviour.meet_ups().size();
			for (size_t i = 0; i < simulation.agents.size(); i++)
			{
				int inside = simulation.agents[i]->get_inside(), house = simulation.population.people[i].house;
				visits[fallen] += inside != NOWHERE && simulation.places.at((size_t)inside).is_a_home()
					&& (house == NOWHERE || (size_t)inside != simulation.population.houses[(size_t)house]);
			}
		}
		lifts[fallen] = simulation.cars.friend_lifts();
		if (!fallen)
		{
			//without crime everybody is as close as ever
			for (size_t i = 0; i < simulation.agents.size(); i++)
			{
				for (uint32_t other : behaviour.friends_of(i)) CHECK_EQUAL(behaviour.strength(i, other), 1.0);
			}
		}
	}
	CHECK(visits[0] > 0 && asked[0] > 0 && lifts[0] > 0);
	CHECK_EQUAL(visits[1], 0u);
	CHECK_EQUAL(asked[1], 0u);
	CHECK_EQUAL(lifts[1], 0u);
}

TEST("crime: a crime between friends costs them the friendship, and time mends what is left of it")
{
	for (bool friends : { false, true })
	{
		street town;
		town.settings.effects = true;
		town.settings.near = 1000;
		town.settings.injury = 0;
		town.settings.friend_assault = 0.6;
		size_t me = 0, you = 1;
		while (me < 20)
		{
			for (you = 0; you < 20; you++) if (you != me && town.friends(me, you) == friends) break;
			if (you < 20) break;
			me++;
		}
		CHECK(me < 20);
		town.start();
		town.outside(me, 3, 3);
		town.outside(you, 3, 3);
		Behaviour& behaviour = town.simulation.behaviour;
		Harm harm(town.settings, town.population, town.seed, 0);
		auto again = [&](uint32_t day)
		{
			auto done = town.tries(me, offence::ASSAULT, day * A_DAY + NOON);
			CHECK(done && done->discovered >= 0 && done->known == friends);
			harm.happen(*town.crime, day * A_DAY + NOON, town.simulation.places, town.simulation.cars, behaviour,
				town.simulation.governance.get(), nullptr, nullptr, town.simulation.agents);
		};
		again(0);
		if (!friends)
		{
			CHECK_EQUAL(behaviour.strength(me, (uint32_t)you), 1.0);
			CHECK_EQUAL(behaviour.strained_friendships(), 0u);
			continue;
		}
		CHECK_EQUAL(behaviour.strength(me, (uint32_t)you), 0.4);
		CHECK_EQUAL(behaviour.strength(you, (uint32_t)me), 0.4);
		CHECK(!behaviour.fallen_out(me, (uint32_t)you));
		CHECK_EQUAL(behaviour.strained_friendships(), 1u);
		size_t keen = 0;
		for (uint32_t minute = 0; minute < 10000; minute++) keen += behaviour.still_keen(me, (uint32_t)you, minute);
		CHECK(keen > 3700 && keen < 4300);
		for (int day = 0; day < 200; day++) behaviour.mend_friendships(0.005);
		CHECK_EQUAL(behaviour.strength(you, (uint32_t)me), 1.0);
		CHECK_EQUAL(behaviour.strained_friendships(), 0u);

		behaviour.strain(me, you, 0.6);
		behaviour.strain(you, me, 0.6); //which leaves nothing, and nothing does not mend
		for (int day = 0; day < 400; day++) behaviour.mend_friendships(0.005);
		CHECK(behaviour.fallen_out(me, (uint32_t)you) && behaviour.fallen_out(you, (uint32_t)me));
		CHECK_EQUAL(behaviour.fallen_friendships(), 1u);
	}
}

TEST("crime: victims and the hurt, and their households, think less of the government")
{
	for (bool governed : { true, false })
	{
		street town;
		town.settings.effects = true;
		town.settings.near = 1000;
		town.settings.injury = 1;
		town.settings.trust_loss = 0.02;
		town.lives(1, NEXT_DOOR);
		town.lives(2, NEXT_DOOR);
		town.lives(21, NEXT_DOOR);
		town.start();
		town.outside(0, 3, 3);
		town.outside(1, 3, 3);
		scenario with = street::options({}).town;
		with.approval.on = true;
		with.approval.lopsided = with.approval.trust_steady = 0; //so that a nudge moves them by what it says
		Approval changed(with, town.simulation.behaviour, 11), same(with, town.simulation.behaviour, 11);
		std::vector<person_news> news(town.population.people.size());
		changed.start_the_day(0, orders(), town_news(), news);
		same.start_the_day(0, orders(), town_news(), news);
		Harm harm(town.settings, town.population, town.seed, 0);
		auto done = town.tries(0, offence::ASSAULT);
		CHECK(done && done->discovered >= 0 && done->hurt == 1);
		harm.happen(*town.crime, NOON, town.simulation.places, town.simulation.cars, town.simulation.behaviour,
			governed ? town.simulation.governance.get() : nullptr, &changed, nullptr, town.simulation.agents);
		changed.start_the_day(1, orders(), town_news(), news);
		same.start_the_day(1, orders(), town_news(), news);
		for (size_t i = 0; i < town.population.people.size(); i++)
		{
			double fell = same.part(i, approval_part::TRUST) - changed.part(i, approval_part::TRUST);
			bool theirs = governed && (i == 1 || i == 2 || i == 21);
			//once, though the victim is also the one hurt
			if (theirs) CHECK(std::abs(fell - std::min(0.02, same.part(i, approval_part::TRUST))) < 1e-6);
			else CHECK_EQUAL(fell, 0.0);
		}
	}
}

TEST("crime: the wary make about half their optional trips, and still go to work and to the shops")
{
	double trips[2] = {}, work[2] = {}, shopping[2] = {};
	for (int wary : { 0, 1 })
	{
		scenario_editor editor;
		editor.start(scenario());
		std::ostringstream out;
		for (const char* command : { "fill house 0 0 5 9", "place pub 28 5 capacity=200 staff=20", "place park 11 2", "place park 3 20",
			"place cafe 14 14 capacity=200 staff=9", "place supermarket 20 27 capacity=100 staff=9", "place work 28 28 staff=60 capacity=60",
			"place primary-school 9 25 staff=9", "set meet_ups 1", "set disease.infection_chance 0", "set crime.offences on",
			"set crime.wariness on", "set crime.rates 1e-12,0,0,0,0,0,0,0" })
		{
			std::string problem = run_command(editor, command, out);
			if (!problem.empty()) CHECK_EQUAL(command + (": " + problem), "");
		}
		simulation_options options;
		options.seed = 5;
		options.town = editor.town();
		options.town.people = 200;
		Simulation simulation(options);
		if (wary) for (size_t i = 0; i < 200; i++) simulation.behaviour.make_wary(i, UINT32_MAX);
		std::vector<int> was(200, NOWHERE);
		for (int count = 0; count < 14 * 1440; count++)
		{
			simulation.step();
			for (size_t i = 0; i < 200; i++)
			{
				int inside = simulation.agents[i]->get_inside();
				const person_plan& plan = simulation.population.people[i];
				int home = plan.house == NOWHERE ? NOWHERE : (int)simulation.population.houses[(size_t)plan.house];
				if (inside != NOWHERE && inside != home && inside != plan.daily_place)
				{
					const Places::building& place = simulation.places.at((size_t)inside);
					if (!place.station && !place.vehicle)
					{
						if (place.type == building_type::SUPERMARKET || place.type == building_type::SHOP) shopping[wary]++;
						else trips[wary] += inside != was[i];
					}
				}
				else if (inside != NOWHERE && inside == plan.daily_place) work[wary]++;
				was[i] = inside;
			}
		}
	}
	CHECK(trips[0] > 500);
	CHECK(trips[1] > 0.35 * trips[0] && trips[1] < 0.65 * trips[0]);
	CHECK(work[1] > 0.97 * work[0]);
	CHECK(shopping[1] > 0.95 * shopping[0]);
}

namespace
{
	uint64_t three_days_of(Simulation& simulation)
	{
		fingerprint so_far;
		for (int hour = 0; hour < 3 * 24; hour++)
		{
			for (int minute = 0; minute < 60; minute++) simulation.step();
			so_far.add_everyone(simulation);
		}
		so_far.add_next_draw();
		return so_far.value();
	}

	// Much crime of every kind, with every harm at its worst.
	void much_harm(crime_settings& crime)
	{
		crime.offences = true;
		crime.uneven = 0;
		for (double& rate : crime.rates) rate = 0.125;
		crime.injury = crime.violence = crime.hurt_by_fire = crime.arson = 1;
		crime.need_bed = 0.5;
		crime.wary_trips = 0;
		crime.trust_loss = 0.05;
		crime.again = 1;
	}
}

TEST("crime: harm with no strength is no harm, and each switch with strength is some")
{
	for (int town : { 0, 1, 2 }) //approval off, on, and no government
	{
		simulation_options options = a_town({ measure::MASKS, measure::NO_MIXING, measure::SHUT_HOSPITALITY });
		options.town.approval.on = town == 1;
		if (town == 2)
		{
			options.town.government.model = government_model::NONE;
			options.government = nullptr;
		}
		auto run = [&](const simulation_options& which)
		{
			Simulation simulation(which); //one at a time, as they share the dice
			return three_days_of(simulation);
		};
		uint64_t without = run(options);

		simulation_options nothing = options;
		crime_settings& none = nothing.town.crime;
		much_harm(none);
		none.breaches = none.effects = none.wariness = true;
		none.rates[0] = 0; //breaking a rule is itself the harm
		none.losses = none.violence = none.injury = none.hurt_by_fire = none.arson = none.trust_loss = none.wary_to = 0;
		none.no_car_from = none.no_car_to = none.shut_from = none.shut_to = 0;
		none.friend_arson = none.friend_assault = none.friend_theft = none.friend_damage = 0;
		{
			Simulation simulation(nothing);
			CHECK(simulation.harm != nullptr);
			CHECK_EQUAL(three_days_of(simulation), without);
		}

		for (bool crime_settings::* alone : { &crime_settings::breaches, &crime_settings::effects, &crime_settings::wariness })
		{
			if (town == 2 && alone == &crime_settings::breaches) continue; //there are no rules to break
			simulation_options harmed = options;
			much_harm(harmed.town.crime);
			harmed.town.crime.*alone = true;
			CHECK(run(harmed) != without);
		}
	}
}

TEST("crime: how much is reported changes nothing that anyone does, with harm and approval on")
{
	uint64_t numbers[2] = {};
	std::vector<true_offence> lists[2];
	size_t reported[2] = {};
	for (int all : { 0, 1 })
	{
		simulation_options options = a_town({ measure::MASKS, measure::NO_MIXING, measure::SHUT_HOSPITALITY });
		options.town.approval.on = true;
		crime_settings& crime = options.town.crime;
		much_harm(crime);
		crime.wary_trips = 0.5;
		crime.breaches = crime.effects = crime.wariness = true;
		crime.by_approval = crime.by_hardship = crime.by_friends = 5;
		crime.reports_arson = all;
		for (double& chance : crime.reports) chance = all;
		Simulation simulation(options);
		numbers[all] = three_days_of(simulation);
		lists[all] = simulation.crime->all();
		for (const true_offence& one : lists[all]) reported[all] += one.reported >= 0;
	}
	CHECK_EQUAL(numbers[0], numbers[1]);
	CHECK_EQUAL(reported[0], 0u);
	CHECK(reported[1] > 0);
	CHECK_EQUAL(lists[0].size(), lists[1].size());
	size_t differ = 0;
	for (size_t i = 0; i < std::min(lists[0].size(), lists[1].size()); i++)
	{
		const true_offence& a = lists[0][i], & b = lists[1][i];
		differ += a.what != b.what || a.result != b.result || a.minute != b.minute || a.offender != b.offender || a.place != b.place
			|| a.victim != b.victim || a.household != b.household || a.arson != b.arson || a.rule != b.rule || a.known != b.known
			|| a.discovered != b.discovered || a.never_found != b.never_found || a.hurt != b.hurt;
	}
	CHECK_EQUAL(differ, 0u);
}
