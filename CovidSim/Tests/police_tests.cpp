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
#include "Police.h"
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

namespace
{
	const uint32_t EIGHT = 480; // when the first of two officers comes on, until four, when the second does

	// A town with police that is never stepped: a test puts people where it wants them, and calls the police itself. It is a
	// Friday, which every one of two officers works.
	struct desk
	{
		Simulation simulation;
		size_t police_station = 0;
		std::vector<size_t> officers; // in the order their shifts begin
		std::vector<size_t> others;   // grown-ups who are not officers, none of them friends
		DAY today = DAY::FRIDAY;

		explicit desk(const std::function<void(crime_settings&)>& change = [](crime_settings&) {}, int staff = 2, bool governed = true)
			: simulation(setup(change, staff, governed))
		{
			for (size_t i = 0; i < simulation.places.count(); i++)
			{
				if (simulation.places.at(i).is_a_police_station()) police_station = i;
			}
			const std::vector<person_plan>& people = simulation.population.people;
			for (size_t i = 0; i < people.size(); i++)
			{
				if (people[i].staff && people[i].daily_place == (int)police_station) officers.push_back(i);
			}
			std::stable_sort(officers.begin(), officers.end(), [&](size_t a, size_t b) { return people[a].shift_starts < people[b].shift_starts; });
			for (size_t i = 0; i < people.size() && others.size() < 12; i++)
			{
				if (people[i].age < 18 || std::find(officers.begin(), officers.end(), i) != officers.end()) continue;
				bool known = false;
				for (size_t other : others) known = known || friends(i, other) || friends(other, i);
				if (!known) others.push_back(i);
			}
			for (size_t i = 0; i < people.size(); i++) simulation.places.leave(agent(i));
		}
		static simulation_options setup(const std::function<void(crime_settings&)>& change, int staff, bool governed)
		{
			simulation_options options = a_policed_town("place police 3 9 staff=" + std::to_string(staff));
			crime_settings& crime = options.town.crime;
			crime.offences = crime.police = true;
			for (double& rate : crime.rates) rate = 0;
			for (double& chance : crime.reports) chance = 1;
			crime.near = 1000;
			crime.injury = 0;
			crime.staff_notice = crime.victim_sees = crime.other_sees = 0;
			change(crime);
			if (!governed)
			{
				options.town.government.model = government_model::NONE;
				options.government = nullptr;
			}
			return options;
		}
		Agent& agent(size_t i) { return *simulation.agents[i]; }
		bool friends(size_t one, size_t other) const
		{
			const auto& list = simulation.behaviour.friends_of(one);
			return std::find(list.begin(), list.end(), (uint32_t)other) != list.end();
		}
		Police& police() { return *simulation.police; }
		void on(size_t officer) { CHECK(simulation.places.enter(police_station, agent(officers[officer]), true)); }
		void off(size_t officer) { simulation.places.leave(agent(officers[officer])); }
		crime_view looking()
		{
			return { simulation.places, *simulation.world, simulation.cars, simulation.behaviour, simulation.governance.get(),
				simulation.approval.get(), simulation.money.get(), simulation.agents };
		}
		police_view acting() { return { simulation.places, *simulation.world, simulation.cars, simulation.behaviour, simulation.agents }; }
		crime_moment moment(uint32_t count) const { return { count, (int)(count % A_DAY), today }; }

		// Something done out of doors at this minute by one of the others to another: a theft, unless said.
		void done(uint32_t count, offence what = offence::THEFT, size_t offender = 0, size_t victim = 1)
		{
			for (size_t who : { others[offender], others[victim] })
			{
				simulation.places.leave(agent(who));
				simulation.world->edit_agent_location({ 1, 14 }, agent(who));
			}
			CHECK(simulation.crime->attempt(others[offender], what, moment(count), looking()).has_value());
			for (size_t who : { others[offender], others[victim] }) simulation.world->edit_agent_location({ 2, 14 + (uint32_t)who % 2 }, agent(who));
		}
		void work(uint32_t from, uint32_t until)
		{
			for (uint32_t count = from; count < until; count++) police().work(moment(count), *simulation.crime, acting());
		}
		const police_case& file(size_t i) { return police().cases().at(i); }
	};

	uint32_t closed_on(const police_day& day)
	{
		return day.nothing_to_go_on + day.withdrawn + day.not_identified + day.not_caught + day.suspect_died + day.out_of_time
			+ day.no_action + day.fined + day.prison;
	}
}

TEST("police: each way a case can end before an arrest")
{
	struct ending { case_end end; case_stage stage; std::function<void(crime_settings&)> change; };
	const ending endings[] = {
		{ case_end::NOTHING_TO_GO_ON, case_stage::CLOSED, [](crime_settings& c) { c.found_unseen = 0; } },
		{ case_end::WITHDRAWN, case_stage::CLOSED, [](crime_settings& c) { c.found_unseen = 1; c.withdraw = 1; } },
		{ case_end::NOT_IDENTIFIED, case_stage::CLOSED, [](crime_settings& c) { c.victim_sees = 1; c.found_stranger = 0; c.withdraw = 0; } },
		{ case_end::NOT_CAUGHT, case_stage::CLOSED, [](crime_settings& c) { c.victim_sees = 1; c.found_stranger = 1; c.withdraw = 0; c.case_days = 1; } },
	};
	for (const ending& each : endings)
	{
		desk town(each.change);
		CHECK_EQUAL(town.officers.size(), 2u);
		town.on(0);
		town.done(EIGHT);
		town.work(EIGHT, EIGHT + 4 * A_DAY);
		CHECK_EQUAL(town.police().cases().size(), 1u);
		CHECK_EQUAL((int)town.file(0).stage, (int)each.stage);
		CHECK_EQUAL((int)town.file(0).end, (int)each.end);
		CHECK(town.file(0).ended > EIGHT);
		CHECK_EQUAL(town.file(0).officer, NOWHERE);
	}
	//nobody works it, so it is left until it is too old
	desk idle([](crime_settings& c) { c.case_days = 1; });
	idle.done(EIGHT);
	idle.work(EIGHT, EIGHT + A_DAY);
	CHECK_EQUAL((int)idle.file(0).stage, (int)case_stage::NEW);
	idle.work(EIGHT + A_DAY, EIGHT + A_DAY + 61);
	CHECK_EQUAL((int)idle.file(0).end, (int)case_end::OUT_OF_TIME);
	//and the one who was known to have done it dies
	desk died([](crime_settings& c) { c.victim_sees = 1; c.found_stranger = 1; c.withdraw = 0; c.case_minutes = 100; });
	died.on(0);
	died.done(EIGHT);
	died.work(EIGHT, EIGHT + 600);
	CHECK_EQUAL((int)died.file(0).stage, (int)case_stage::TO_ARREST);
	CHECK_EQUAL(died.file(0).record.suspect, (int)died.others[0]);
	died.agent(died.others[0]).set_infection_state(Agent::infection_state::DEAD);
	died.work(EIGHT + 600, EIGHT + 661);
	CHECK_EQUAL((int)died.file(0).end, (int)case_end::SUSPECT_DIED);
}

TEST("police: a job takes its minutes over the level of duty spent on crime, and police with no government use the usual one")
{
	for (bool governed : { true, false })
	{
		desk town([](crime_settings& c) { c.police_level = 0.2; c.found_unseen = 1; c.withdraw = 0; }, 2, governed);
		town.done(EIGHT);
		town.on(0);
		uint32_t needed = governed ? 50 : 20; //10 minutes at 0.2, or at 0.5
		town.work(EIGHT, EIGHT + needed - 1);
		CHECK_EQUAL((int)town.file(0).stage, (int)case_stage::NEW);
		town.work(EIGHT + needed - 1, EIGHT + needed);
		CHECK_EQUAL((int)town.file(0).stage, (int)case_stage::SCREENED);
	}
	crime_settings settings;
	settings.police_level = 0.8;
	settings.rule_fines = true;
	for (double& first : settings.police_first) first = 1;
	police_plan governed = plan_for(settings, true), alone = plan_for(settings, false);
	CHECK_EQUAL(governed.level, 0.8);
	CHECK(governed.rule_fines && governed.first[(size_t)offence::THEFT]);
	CHECK_EQUAL(alone.level, 0.5);
	CHECK(!alone.rule_fines && !alone.first[(size_t)offence::THEFT] && alone.first[(size_t)offence::ASSAULT]);
}

TEST("police: new cases are screened first, then the priority, then a named suspect, then the oldest")
{
	desk town([](crime_settings& c) { c.found_unseen = 1; c.withdraw = c.withdraw_assault = 0; c.victim_sees = 0; });
	town.done(EIGHT, offence::THEFT);         // case 0: the oldest
	town.done(EIGHT + 1, offence::THEFT);     // case 1
	town.done(EIGHT + 2, offence::ASSAULT);   // case 2: comes first of all once screened
	town.on(0);
	std::vector<size_t> screened, worked;
	std::vector<case_stage> before(3, case_stage::NEW);
	for (uint32_t count = EIGHT + 2; count < EIGHT + 5 * A_DAY; count++)
	{
		town.police().work(town.moment(count), *town.simulation.crime, town.acting());
		for (size_t i = 0; i < 3; i++)
		{
			case_stage now = town.file(i).stage;
			if (now == before[i]) continue;
			(before[i] == case_stage::NEW ? screened : worked).push_back(i);
			before[i] = now;
		}
	}
	CHECK(screened == (std::vector<size_t>{ 0, 1, 2 }));
	CHECK(worked == (std::vector<size_t>{ 2, 0, 1 }));

	//of two alike, the one with a name goes before an older one without
	desk named([](crime_settings& c) { c.found_unseen = 1; c.withdraw = 0; c.victim_sees = 1; c.found_stranger = 1; });
	size_t me = 0, you = 0;
	for (size_t i = 0; i < named.simulation.population.people.size() && me == you; i++)
	{
		for (uint32_t other : named.simulation.behaviour.friends_of(i))
		{
			if (named.simulation.population.people[i].age >= 18 && named.simulation.population.people[other].age >= 18) { me = i; you = other; break; }
		}
	}
	CHECK(me != you);
	named.done(EIGHT, offence::THEFT);
	named.others.push_back(me);
	named.others.push_back(you);
	named.done(EIGHT + 1, offence::THEFT, named.others.size() - 2, named.others.size() - 1);
	named.on(0);
	named.work(EIGHT + 1, EIGHT + 41);  // both screened
	named.work(EIGHT + 41, EIGHT + 42); // and the first minute of casework
	CHECK(named.file(1).record.suspect >= 0);
	CHECK_EQUAL(named.file(0).officer, NOWHERE);
	CHECK(named.file(1).officer != NOWHERE);
}

TEST("police: when a shift ends the next officer goes on with the case")
{
	desk town([](crime_settings& c) { c.found_unseen = 1; c.found_stranger = 1; c.withdraw = 0; c.case_minutes = 400; });
	town.done(EIGHT);
	town.on(0);
	town.work(EIGHT, EIGHT + 480); // 20 minutes of screening, then 460 of 800
	CHECK_EQUAL((int)town.file(0).stage, (int)case_stage::SCREENED);
	CHECK_EQUAL(town.file(0).officer, (int)town.officers[0]);
	CHECK(std::abs(town.file(0).done - 230) < 0.001);
	town.off(0);
	town.work(EIGHT + 480, EIGHT + 481);
	CHECK_EQUAL(town.file(0).officer, NOWHERE);
	CHECK(std::abs(town.file(0).done - 230) < 0.001);
	town.on(1);
	town.work(960, 960 + 340); // the rest
	CHECK_EQUAL((int)town.file(0).stage, (int)case_stage::TO_ARREST);
}

TEST("police: with no officer on duty nothing is screened, and cases close after 28 days")
{
	desk town([](crime_settings& c) { c.found_unseen = 1; });
	town.done(EIGHT);
	town.agent(town.officers[0]).set_infection_state(Agent::infection_state::DEAD);
	town.on(0); // however they got there
	town.work(EIGHT, EIGHT + 27 * A_DAY);
	CHECK_EQUAL((int)town.file(0).stage, (int)case_stage::NEW);
	CHECK_EQUAL(town.file(0).done, 0.0);
	town.work(EIGHT + 27 * A_DAY, EIGHT + 28 * A_DAY + 61);
	CHECK_EQUAL((int)town.file(0).end, (int)case_end::OUT_OF_TIME);
	CHECK(!town.police().ever_bound());
}

TEST("police: every case is open or closed one way, and raising the level or the officers finishes more when there are too many")
{
	simulation_options options = a_policed_town("place police 3 9 staff=6");
	crime_settings& crime = options.town.crime;
	crime.offences = crime.police = true;
	for (double& rate : crime.rates) rate = 0.05;
	Simulation simulation(options);
	for (int minute = 0; minute < 10 * 1440; minute++) simulation.step();

	uint32_t taken = 0, closed = 0;
	for (const police_day& day : simulation.police->days())
	{
		taken += day.taken_on;
		closed += closed_on(day);
		CHECK_EQUAL(taken, day.open + closed);
	}
	uint32_t crimes = 0;
	for (const police_record& one : simulation.crime->records()) crimes += one.what != offence::RULE_BREAKING;
	CHECK_EQUAL(simulation.police->cases().size(), (size_t)crimes);
	CHECK_EQUAL(taken, crimes);
	CHECK(closed > 0);

	//the same crimes, worked again by police who do more, or are more
	size_t police_station = 0;
	for (size_t i = 0; i < simulation.places.count(); i++) if (simulation.places.at(i).is_a_police_station()) police_station = i;
	std::vector<uint32_t> officers;
	for (const officer& one : simulation.police->officers()) officers.push_back(one.person);
	CHECK_EQUAL(officers.size(), 6u);
	std::stable_sort(officers.begin(), officers.end(), [&](uint32_t a, uint32_t b)
		{ return simulation.population.people[a].shift_starts < simulation.population.people[b].shift_starts; });
	for (uint32_t one : officers) simulation.places.leave(*simulation.agents[one]);
	auto finished = [&](double level, size_t many)
	{
		for (size_t i = 0; i < many; i++) CHECK(simulation.places.enter(police_station, *simulation.agents[officers[i]], true));
		options.town.crime.police_level = level;
		Police police(options.town, simulation.places, simulation.population, true, options.seed);
		police_view view{ simulation.places, *simulation.world, simulation.cars, simulation.behaviour, simulation.agents };
		for (uint32_t count = 0; count < 10 * 1440; count++)
		{
			police.work({ count, (int)(count % 1440), (DAY)(count / 1440 % 7) }, *simulation.crime, view);
		}
		for (size_t i = 0; i < many; i++) simulation.places.leave(*simulation.agents[officers[i]]);
		CHECK(police.ever_bound());
		size_t done = 0;
		for (const police_case& one : police.cases()) done += one.stage == case_stage::CLOSED || one.stage == case_stage::TO_ARREST;
		return done;
	};
	//every other officer, so that the two are not both on the same shift
	std::vector<uint32_t> by_shift = officers;
	officers = { by_shift[0], by_shift[2], by_shift[1], by_shift[3], by_shift[4], by_shift[5] };
	size_t low = finished(0.2, 2), high = finished(0.8, 2), more = finished(0.2, 6);
	std::cout << "    cases finished in 10 days: " << low << " at 0.2 with 2, " << high << " at 0.8, " << more << " with 6 officers, of " << crimes << "\n";
	CHECK(high * 2 >= low * 3);
	CHECK(more * 2 >= low * 3);
}

TEST("police: looking changes nothing that anyone does, with a government or none, and with approval")
{
	for (int town : { 0, 1, 2 }) //approval off, on, and no government
	{
		simulation_options options = a_policed_town();
		options.town.approval.on = town == 1;
		if (town == 2)
		{
			options.town.government.model = government_model::NONE;
			options.government = nullptr;
		}
		crime_settings& crime = options.town.crime;
		crime.offences = true;
		crime.uneven = 0;
		for (double& rate : crime.rates) rate = 0.125;
		crime.by_approval = crime.by_hardship = crime.by_friends = 5;
		uint64_t without = run_of(options);
		options.town.crime.police = true;
		options.town.crime.found_unseen = 0.5; //so that there is plenty to work
		Simulation simulation(options);
		fingerprint so_far;
		for (int hour = 0; hour < 3 * 24; hour++)
		{
			for (int minute = 0; minute < 60; minute++) simulation.step();
			so_far.add_everyone(simulation);
		}
		so_far.add_next_draw();
		CHECK_EQUAL(so_far.value(), without);
		size_t worked = 0, screened = 0;
		for (const police_case& one : simulation.police->cases())
		{
			worked += one.minutes > 0;
			screened += one.stage != case_stage::NEW;
		}
		CHECK(worked > 0 && screened > 0);
	}
}

TEST("police: a run writes what the police did, warns of a town with no station, and writes nothing without police")
{
	namespace fs = std::filesystem;
	std::string path = temp_file("covidsim_police_run.cvsn");
	fs::path start = fs::current_path(), folder = fs::temp_directory_path() / "covidsim_police_run";
	for (int town : { 0, 1, 2 }) //police off, on, and on with no station
	{
		scenario saved = (town == 2 ? a_town({}) : a_policed_town()).town;
		saved.crime.offences = true;
		saved.crime.police = town > 0;
		for (double& rate : saved.crime.rates) rate = 0.125;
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
		CHECK_EQUAL(said("Police: "), town > 0);
		CHECK_EQUAL(said("no police station"), town == 2);
		CHECK_EQUAL(said("not recorded"), town == 2);
		if (town == 2) CHECK(said("police capacity never bound"));
		CHECK_EQUAL(files.count("police.csv") > 0, town > 0);
		CHECK_EQUAL(files.count("police cases.csv") > 0, town > 0);
		if (town == 0 || files["police.csv"].empty() || files["police cases.csv"].empty()) continue;

		const std::vector<std::string>& daily = files["police.csv"];
		CHECK(daily[0].rfind("day,taken on,open,officer hours,hours working,minutes bound,days waiting,nothing to go on,withdrawn,"
			"not identified,not caught,suspect died,out of time,arrests,held,no action,fined,prison", 0) == 0);
		CHECK_EQUAL(daily.size(), 3u);
		for (const std::string& line : daily) CHECK_EQUAL(std::count(line.begin(), line.end(), ','), std::count(daily[0].begin(), daily[0].end(), ','));
		const std::vector<std::string>& cases = files["police cases.csv"];
		CHECK_EQUAL(cases[0], "number,offence,reported,place,x,y,victim,description,suspect,stage,end,ended,officer minutes,arrested,let go");
		CHECK_EQUAL(cases.size() > 1, town == 1);
		for (const std::string& line : cases) CHECK_EQUAL(std::count(line.begin(), line.end(), ','), 14);
	}
	fs::current_path(start);
	fs::remove_all(folder);
	fs::remove(path);
}

namespace
{
	// Puts someone straight into the police station, as an arrest does, and has them held there.
	void lock_up(Simulation& simulation, size_t person, size_t police_station)
	{
		Agent& agent = *simulation.agents[person];
		const Places::building& place = simulation.places.at(police_station);
		simulation.behaviour.give_up(person);
		simulation.places.leave(agent);
		simulation.world->edit_agent_location({ place.x, place.y }, agent);
		simulation.places.enter(police_station, agent, false);
		simulation.behaviour.hold(person, police_station);
	}

	size_t station_in(const Places& places)
	{
		for (size_t i = 0; i < places.count(); i++) if (places.at(i).is_a_police_station()) return i;
		CHECK(false);
		return 0;
	}

	void run(Simulation& simulation, int minutes) { for (int i = 0; i < minutes; i++) simulation.step(); }
}

TEST("police: someone held stays where they are, and does none of what the free do")
{
	simulation_options options = a_policed_town();
	options.town.government.model = government_model::NONE;
	options.government = nullptr;
	options.town.crime.offences = true;
	for (double& rate : options.town.crime.rates) rate = 0.125;
	options.town.crime.near = 1000;
	Simulation simulation(options);
	size_t police_station = station_in(simulation.places);
	//every grown-up with a job but the police, a few of them
	std::vector<size_t> held;
	for (size_t i = 0; i < simulation.population.people.size() && held.size() < 8; i++)
	{
		const person_plan& plan = simulation.population.people[i];
		if (plan.age >= 18 && plan.daily_place != NOWHERE && plan.daily_place != (int)police_station) held.push_back(i);
	}
	run(simulation, 600); //mid morning, when they are out and about
	std::vector<size_t> friends;
	for (size_t i : held)
	{
		lock_up(simulation, i, police_station);
		friends.push_back(simulation.behaviour.friends_of(i).size());
		CHECK(simulation.behaviour.held(i));
		CHECK(!simulation.behaviour.may_meet(i));
		CHECK(!simulation.behaviour.working_now(i, simulation.population.people[i].daily_place == NOWHERE ? 0
			: (int)simulation.places.count(), 600, DAY::MONDAY));
	}
	size_t offences = simulation.crime->all().size(), astray = 0, on_duty = 0, offended = 0;
	double rested = 0;
	for (int minute = 600; minute < 4 * 1440; minute++)
	{
		simulation.step();
		for (size_t i : held)
		{
			const Agent& agent = *simulation.agents[i];
			astray += agent.get_inside() != (int)police_station;
			on_duty += agent.working_here();
			on_duty += simulation.behaviour.expected_at(i).kind != appointment::what::NOTHING;
		}
		if (minute % 1440 == 1380) for (size_t i : held) rested -= simulation.behaviour.needs(i).tiredness;
		if (minute % 1440 == 360) for (size_t i : held) rested += simulation.behaviour.needs(i).tiredness;
	}
	for (size_t i = offences; i < simulation.crime->all().size(); i++)
	{
		const true_offence& one = simulation.crime->all()[i];
		offended += one.result != came_to::NO_SETTING && std::find(held.begin(), held.end(), one.offender) != held.end();
	}
	CHECK_EQUAL(astray, 0u);
	CHECK_EQUAL(on_duty, 0u);
	CHECK_EQUAL(offended, 0u);
	CHECK(rested < 0); //they sleep at night
	for (size_t j = 0; j < held.size(); j++) CHECK_EQUAL(simulation.behaviour.friends_of(held[j]).size(), friends[j]);

	//let go, they make their own way off
	for (size_t i : held) simulation.behaviour.let_go(i);
	std::set<size_t> home;
	for (int minute = 0; minute < 1440; minute++)
	{
		simulation.step();
		for (size_t i : held)
		{
			int house = simulation.population.people[i].house;
			if (house != NOWHERE && simulation.agents[i]->get_inside() == (int)simulation.population.houses[(size_t)house]) home.insert(i);
		}
	}
	CHECK_EQUAL(home.size(), held.size());
}

TEST("police: someone held forgets what they had arranged with friends")
{
	simulation_options options = a_policed_town();
	options.town.government.model = government_model::NONE;
	options.government = nullptr;
	options.town.meet_ups = 1;
	Simulation simulation(options);
	size_t police_station = station_in(simulation.places);
	//wait for somebody to have asked friends along to something a few hours off
	size_t who = 0;
	int where = NOWHERE, due = 0;
	for (int minute = 0; minute < 10 * 1440 && where == NOWHERE; minute++)
	{
		simulation.step();
		for (const auto& [number, plan] : simulation.behaviour.meet_ups())
		{
			int at = plan.day_arranged * 1440 + plan.starts;
			if (plan.day_arranged >= 0 && at > minute + 180 && !plan.who.empty()) { who = plan.who[0]; where = plan.where; due = at; }
		}
	}
	CHECK(where != NOWHERE);
	if (where == NOWHERE) return;
	lock_up(simulation, who, police_station);
	simulation.step();
	simulation.behaviour.let_go(who);
	size_t set_off = 0;
	for (int minute = 0; minute < 3 * 1440; minute++)
	{
		simulation.step();
		const appointment& expected = simulation.behaviour.expected_at(who);
		set_off += expected.kind == appointment::what::MEET_UP && expected.where == where && expected.due == due;
	}
	CHECK_EQUAL(set_off, 0u);
}

TEST("police: an officer held in their own station is not on duty")
{
	desk town([](crime_settings& c) { c.found_unseen = 1; });
	town.done(EIGHT);
	town.on(0);
	town.simulation.behaviour.hold(town.officers[0], town.police_station);
	town.work(EIGHT, EIGHT + 100);
	CHECK_EQUAL(town.file(0).minutes, 0.0);
	town.simulation.behaviour.let_go(town.officers[0]);
	town.work(EIGHT + 100, EIGHT + 110);
	CHECK_EQUAL(town.file(0).minutes, 10.0);
}
