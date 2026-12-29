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

		explicit desk(const std::function<void(crime_settings&)>& change = [](crime_settings&) {}, int staff = 2, bool governed = true,
			const std::function<void(simulation_options&)>& also = [](simulation_options&) {})
			: simulation(setup(change, staff, governed, also))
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
		static simulation_options setup(const std::function<void(crime_settings&)>& change, int staff, bool governed,
			const std::function<void(simulation_options&)>& also = [](simulation_options&) {})
		{
			simulation_options options = a_policed_town("place police 3 9 staff=" + std::to_string(staff));
			crime_settings& crime = options.town.crime;
			crime.offences = crime.police = true;
			crime.prison_on = false; //its guards work at the station too, and these tests are of the officers alone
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
			also(options);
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
		police_view acting()
		{
			return { simulation.places, *simulation.world, simulation.cars, simulation.behaviour, simulation.agents, simulation.money.get(),
				simulation.approval.get(), simulation.governance.get() };
		}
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

TEST("police: with no time kept for casework, new cases are screened first, then the priority, then a named suspect, then the oldest")
{
	desk town([](crime_settings& c) { c.casework_time = 0; c.found_unseen = 1; c.withdraw = c.withdraw_assault = 0; c.victim_sees = 0; });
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
	desk named([](crime_settings& c) { c.casework_time = 0; c.found_unseen = 1; c.withdraw = 0; c.victim_sees = 1; c.found_stranger = 1; });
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
		options.town.crime.prison_on = false; //a prison takes guards from their jobs, which is no part of looking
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
		CHECK_EQUAL(said("(level x officer hours a week / residents) / (0.5 x 80 / 600)"), town > 0);
		CHECK_EQUAL(said("no police station"), town == 2);
		CHECK_EQUAL(said("not recorded"), town == 2);
		if (town == 2) CHECK(said("police capacity never bound"));
		CHECK_EQUAL(files.count("police.csv") > 0, town > 0);
		CHECK_EQUAL(files.count("police cases.csv") > 0, town > 0);
		if (town == 0 || files["police.csv"].empty() || files["police cases.csv"].empty()) continue;

		const std::vector<std::string>& daily = files["police.csv"];
		CHECK_EQUAL(daily[0], "day,taken on,open,officer hours,hours working,minutes bound,days waiting,nothing to go on,withdrawn,"
			"not identified,not caught,suspect died,out of time,arrests,held,no action,fined,prison,hours held with no officer,"
			"held infectious,caught in the station,no adult left at home,pay lost,rules noticed,rules fined");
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

TEST("police: nobody comes to know someone held")
{
	//officers and visitors are about the station, and get to know whoever else they find in it, but not those in the cells
	simulation_options options = a_policed_town();
	options.town.government.model = government_model::NONE;
	options.government = nullptr;
	Simulation simulation(options);
	size_t police_station = station_in(simulation.places);
	run(simulation, 600);
	std::vector<size_t> held, friends;
	for (size_t i = 0; i < simulation.population.people.size() && held.size() < 40; i++)
	{
		const person_plan& plan = simulation.population.people[i];
		if (plan.age < 18 || plan.daily_place == (int)police_station) continue;
		lock_up(simulation, i, police_station);
		held.push_back(i);
		friends.push_back(simulation.behaviour.friends_of(i).size());
	}
	run(simulation, 4 * 1440);
	size_t got_to_know = 0;
	for (size_t j = 0; j < held.size(); j++) got_to_know += simulation.behaviour.friends_of(held[j]).size() - friends[j];
	CHECK_EQUAL(got_to_know, 0u);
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

namespace
{
	// A desk at which whoever is seen is found at once, and the case is ready for an arrest after two minutes of work.
	void quick(crime_settings& crime)
	{
		crime.victim_sees = 1;
		crime.found_stranger = 1;
		crime.withdraw = crime.withdraw_assault = 0;
		crime.screen_minutes = 0;
		crime.case_minutes = 0;
	}

	size_t house_of(const Simulation& simulation, size_t person)
	{
		return simulation.population.houses[(size_t)simulation.population.people[person].house];
	}

	// At home, out of anyone's way.
	void go_home(desk& town, size_t person)
	{
		Agent& agent = town.agent(person);
		const Places::building& home = town.simulation.places.at(house_of(town.simulation, person));
		town.simulation.places.leave(agent);
		town.simulation.world->edit_agent_location({ home.x, home.y }, agent);
		CHECK(town.simulation.places.enter(house_of(town.simulation, person), agent, false));
	}

	// Whether everyone alive is on the list of the square they are on, once, and on no other. (Whoever got off a bus or out of a
	// car straight into a place keeps the square they got on at, so being inside says nothing of the square.)
	void check_squares(const Simulation& simulation, int grid)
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
			const Agent& agent = *simulation.agents[i];
			if (agent.get_infection_state() == Agent::infection_state::DEAD) continue;
			astray += found[i] != 1;
			if (agent.get_inside() == NOWHERE || !simulation.places.at((size_t)agent.get_inside()).is_a_police_station()) continue;
			const Places::building& place = simulation.places.at((size_t)agent.get_inside());
			astray += simulation.behaviour.held(i) && agent.get_location() != std::make_pair(place.x, place.y);
		}
		CHECK_EQUAL(astray, 0u);
	}
}

TEST("police: only someone indoors, off work, not travelling and well enough can be arrested")
{
	desk town(quick);
	Simulation& simulation = town.simulation;
	size_t who = town.others[0];
	Agent& agent = town.agent(who);
	auto can = [&]() { return town.police().can_be_arrested(who, town.acting()); };
	auto put = [&](size_t place, bool as_staff)
	{
		simulation.places.leave(agent);
		simulation.world->edit_agent_location({ simulation.places.at(place).x, simulation.places.at(place).y }, agent);
		CHECK(simulation.places.enter(place, agent, as_staff));
		agent.set_in_hospital(false);
	};
	auto of_type = [&](building_type type)
	{
		for (size_t i = 0; i < simulation.places.count(); i++)
		{
			const Places::building& place = simulation.places.at(i);
			if (!place.station && !place.vehicle && place.type == type) return i;
		}
		CHECK(false);
		return (size_t)0;
	};
	CHECK(!can()); //out of doors, where the desk left them
	put(house_of(simulation, who), false);
	CHECK(can());
	agent.set_infection_state(Agent::infection_state::INFECTED); //mildly ill at home does not save them
	CHECK(can());
	agent.set_hurt(true); //nor mildly hurt
	CHECK(can());
	agent.set_hurt_needs_bed(true);
	CHECK(!can());
	agent.set_hurt_needs_bed(false);
	agent.set_hurt(false);
	agent.set_needs_care(true);
	CHECK(can()); //not yet bad enough to be taken in
	agent.set_ready_for_care(true);
	CHECK(!can());
	agent.set_needs_care(false);
	agent.set_ready_for_care(false);
	put(of_type(building_type::GENERIC_WORK), true);
	CHECK(!can());
	put(of_type(building_type::GENERIC_WORK), false);
	CHECK(can());
	put(of_type(building_type::HOSPITAL), false); //even as a visitor
	CHECK(!can());
	agent.set_in_injury_bed(true);
	CHECK(!can());
	agent.set_in_injury_bed(false);
	size_t car = simulation.places.add_car(4), bus = simulation.places.add_vehicle(transport_type::BUS, 30);
	for (size_t vehicle : { car, bus })
	{
		simulation.places.leave(agent);
		CHECK(simulation.places.enter(vehicle, agent, false));
		CHECK(!can());
	}
	for (size_t i = 0; i < simulation.places.count(); i++)
	{
		if (!simulation.places.at(i).station) continue;
		put(i, false);
		CHECK(!can());
		break;
	}
	put(house_of(simulation, who), false);
	simulation.behaviour.hold(who, town.police_station);
	CHECK(!can());
	simulation.behaviour.let_go(who);
	agent.set_infection_state(Agent::infection_state::DEAD);
	CHECK(!can());
}

TEST("police: someone waiting for a lift is not arrested")
{
	simulation_options options = a_policed_town();
	options.town.crime.offences = options.town.crime.police = true;
	for (double& rate : options.town.crime.rates) rate = 0;
	options.town.cars.owned = 1;
	Simulation simulation(options);
	police_view view{ simulation.places, *simulation.world, simulation.cars, simulation.behaviour, simulation.agents };
	size_t waiting = 0, taken = 0;
	for (int minute = 0; minute < 3 * 1440; minute++)
	{
		simulation.step();
		for (size_t i = 0; i < simulation.agents.size(); i++)
		{
			if (!simulation.cars.waiting(i)) continue;
			waiting++;
			taken += simulation.police->can_be_arrested(i, view);
		}
	}
	CHECK(waiting > 0);
	CHECK_EQUAL(taken, 0u);
}

TEST("police: an officer who takes a case with a suspect has them in a cell at once, and they are let go within the day")
{
	desk town(quick);
	Simulation& simulation = town.simulation;
	size_t who = town.others[0];
	town.done(EIGHT);
	town.on(0);
	town.work(EIGHT, EIGHT + 2);
	CHECK_EQUAL((int)town.file(0).stage, (int)case_stage::TO_ARREST);
	town.work(EIGHT + 2, EIGHT + 5); //they are out of doors
	CHECK_EQUAL((int)town.file(0).stage, (int)case_stage::TO_ARREST);
	go_home(town, who);
	town.work(EIGHT + 5, EIGHT + 6);
	CHECK_EQUAL((int)town.file(0).stage, (int)case_stage::HELD);
	CHECK_EQUAL(town.file(0).arrested, (int)EIGHT + 5);
	CHECK_EQUAL(town.agent(who).get_inside(), (int)town.police_station);
	CHECK(simulation.behaviour.held(who));
	check_squares(simulation, 40);
	CHECK_EQUAL(town.police().held().size(), 1u);
	if (town.police().held().size() != 1) return;
	detainee one = town.police().held()[0];
	CHECK_EQUAL(one.person, (uint32_t)who);
	CHECK(one.until - one.since >= 6 * 60 && one.until - one.since <= 22 * 60);
	//the officer spends two hours on duty at half their time on it, and is then free, with the suspect still held
	town.work(EIGHT + 6, EIGHT + 5 + 239);
	CHECK(town.file(0).officer != NOWHERE);
	town.work(EIGHT + 5 + 239, EIGHT + 5 + 240);
	CHECK_EQUAL(town.file(0).officer, NOWHERE);
	CHECK_EQUAL((int)town.file(0).stage, (int)case_stage::HELD);

	town.police().end_what_is_over(one.until - 1, *simulation.crime, town.acting());
	CHECK(simulation.behaviour.held(who));
	town.police().end_what_is_over(one.until, *simulation.crime, town.acting());
	CHECK(!simulation.behaviour.held(who));
	CHECK_EQUAL(town.agent(who).get_inside(), NOWHERE);
	CHECK(town.police().held().empty());
	CHECK_EQUAL((int)town.file(0).stage, (int)case_stage::CLOSED);
	CHECK_EQUAL(town.file(0).let_go, (int)one.until);
}

TEST("police: someone held who falls badly ill is out at once and looks for a bed, and the dead free their cell")
{
	for (bool dies : { false, true })
	{
		desk town(quick);
		Simulation& simulation = town.simulation;
		size_t who = town.others[0];
		town.done(EIGHT);
		go_home(town, who);
		town.on(0);
		town.work(EIGHT, EIGHT + 3);
		CHECK_EQUAL(town.police().held().size(), 1u);
		if (dies) town.agent(who).set_infection_state(Agent::infection_state::DEAD);
		else
		{
			town.agent(who).set_infection_state(Agent::infection_state::INFECTED);
			town.agent(who).set_needs_care(true);
			town.agent(who).set_ready_for_care(true);
		}
		town.police().end_what_is_over(EIGHT + 3, *simulation.crime, town.acting());
		CHECK(town.police().held().empty());
		CHECK(!simulation.behaviour.held(who));
		CHECK_EQUAL((int)town.file(0).stage, (int)case_stage::CLOSED);
		CHECK_EQUAL(town.file(0).officer, NOWHERE);
		if (dies) CHECK_EQUAL((int)town.file(0).end, (int)case_end::SUSPECT_DIED);
		else
		{
			int minute = 0;
			while (minute < 120 && !town.agent(who).in_hospital()) { simulation.step(); minute++; }
			CHECK(town.agent(who).in_hospital());
		}
	}
}

TEST("police: a suspect goes to the nearest station with a free cell")
{
	simulation_options options = desk::setup(quick, 2, true);
	scenario_editor editor;
	editor.start(options.town);
	std::ostringstream out;
	CHECK_EQUAL(run_command(editor, "change 3 9 capacity=1", out), "");
	CHECK_EQUAL(run_command(editor, "place police 30 30 capacity=1", out), "");
	options.town = editor.town();
	Simulation simulation(options);
	std::vector<size_t> stations, officers, suspects;
	for (size_t i = 0; i < simulation.places.count(); i++) if (simulation.places.at(i).is_a_police_station()) stations.push_back(i);
	CHECK_EQUAL(stations.size(), 2u);
	police_view view{ simulation.places, *simulation.world, simulation.cars, simulation.behaviour, simulation.agents };
	for (size_t i = 0; i < simulation.population.people.size() && suspects.size() < 3; i++)
	{
		const person_plan& plan = simulation.population.people[i];
		if (plan.age >= 18 && plan.daily_place != (int)stations[0] && plan.daily_place != (int)stations[1]) suspects.push_back(i);
	}
	for (size_t i : suspects)
	{
		size_t station = simulation.police->station_for(i, view).value_or(999);
		if (i == suspects[2]) { CHECK_EQUAL(station, 999u); break; } //both cells are taken
		const Places::building& home = simulation.places.at(house_of(simulation, i));
		auto away = [&](size_t which) { return std::hypot((double)simulation.places.at(which).x - home.x, (double)simulation.places.at(which).y - home.y); };
		size_t nearest = away(stations[0]) <= away(stations[1]) ? stations[0] : stations[1];
		if (i == suspects[0]) CHECK_EQUAL(station, nearest);
		else CHECK(station != simulation.police->held().front().police_station);
		simulation.police->arrest(i, 0, view);
		CHECK_EQUAL(simulation.agents[i]->get_inside(), (int)station);
	}
}

TEST("police: with many arrests no cell is over full, nobody is held over a day, and nobody is stranded")
{
	simulation_options options = a_policed_town("place police 3 9 staff=6 capacity=3");
	options.town.people = 260; // more than the houses hold, so some have no home
	options.town.parking.limits = true;
	options.town.cars.owned = 0.8;
	crime_settings& crime = options.town.crime;
	crime.offences = crime.police = true;
	for (double& rate : crime.rates) rate = 0.125;
	crime.near = 1000;
	crime.found_stranger = crime.found_unseen = 1;
	crime.withdraw = crime.withdraw_assault = 0;
	crime.screen_minutes = crime.case_minutes = 1;
	crime.arrest_minutes = 10;
	crime.police_level = 1;
	crime.held_from = 1;
	crime.held_to = 24;
	Simulation simulation(options);
	size_t police_station = station_in(simulation.places);
	std::map<uint32_t, int> out_of_doors; // for those let go: minutes on end with nowhere to be
	std::map<uint32_t, uint32_t> was_held;
	std::map<uint32_t, std::pair<unsigned int, unsigned int>> last_seen;
	size_t arrests = 0, over = 0, long_held = 0, stuck = 0, not_there = 0;
	for (uint32_t minute = 0; minute < 6 * 1440; minute++)
	{
		simulation.step();
		std::set<uint32_t> now;
		for (const detainee& one : simulation.police->held())
		{
			now.insert(one.person);
			arrests += was_held.count(one.person) == 0 || was_held[one.person] != one.since;
			was_held[one.person] = one.since;
			long_held += minute - one.since > 1440;
			not_there += simulation.agents[one.person]->get_inside() != (int)police_station
				&& simulation.agents[one.person]->get_infection_state() != Agent::infection_state::DEAD;
		}
		over += now.size() > 3;
		for (auto& [person, since] : was_held)
		{
			const Agent& agent = *simulation.agents[person];
			int inside = agent.get_inside();
			//Someone with no home may well be out all day and night, so out of doors they are only stranded if they stay put.
			bool stayed_put = last_seen.count(person) && last_seen[person] == agent.get_location();
			last_seen[person] = agent.get_location();
			bool outdoors = inside == NOWHERE && (simulation.population.people[person].house != NOWHERE || stayed_put);
			bool nowhere = !now.count(person) && agent.get_infection_state() != Agent::infection_state::DEAD
				&& (outdoors || simulation.cars.waiting(person) || (inside != NOWHERE && simulation.places.at((size_t)inside).car)
					|| (inside == (int)police_station && !agent.working_here()));
			out_of_doors[person] = nowhere ? out_of_doors[person] + 1 : 0;
			stuck += out_of_doors[person] == 1440;
		}
		if (minute % 360 == 0) check_squares(simulation, options.town.grid_size);
	}
	std::cout << "    " << arrests << " arrests in 6 days\n";
	CHECK(arrests >= 20);
	CHECK_EQUAL(over, 0u);
	CHECK_EQUAL(long_held, 0u);
	CHECK_EQUAL(not_there, 0u);
	CHECK_EQUAL(stuck, 0u);
}

TEST("police: half are let off, prison is only for the serious and the repeat, and its share never changes who is let off")
{
	struct row { double luck; bool serious, repeat; case_end expected; };
	for (const row& each : { row{ 0.0, false, false, case_end::FINE }, { 0.1, false, false, case_end::FINE }, { 0.1, true, false, case_end::PRISON },
		{ 0.1, false, true, case_end::PRISON }, { 0.3, true, true, case_end::FINE }, { 0.49, false, false, case_end::FINE },
		{ 0.5, true, true, case_end::NO_ACTION }, { 0.99, false, false, case_end::NO_ACTION } })
	{
		CHECK_EQUAL((int)how_it_ends(each.luck, 0.5, 0.2, each.serious, each.repeat), (int)each.expected);
	}
	size_t changed = 0;
	for (int i = 0; i < 1000; i++)
	{
		for (double prison : { 0.0, 0.2, 0.5 })
		{
			changed += (how_it_ends(i / 1000.0, 0.5, prison, true, false) == case_end::NO_ACTION) != (i >= 500);
		}
	}
	CHECK_EQUAL(changed, 0u);
	police_record record;
	for (size_t i = 0; i < crime_settings::DRAWN; i++)
	{
		record.what = (offence)i;
		record.arson = record.injury = false;
		CHECK_EQUAL(serious(record), record.what == offence::BURGLARY);
		record.injury = true;
		CHECK_EQUAL(serious(record), record.what == offence::BURGLARY || record.what == offence::ASSAULT);
		record.injury = false;
		record.arson = record.what == offence::DAMAGE;
		CHECK_EQUAL(serious(record), record.what == offence::BURGLARY || record.what == offence::DAMAGE);
	}
}

namespace
{
	// Has the suspect at home and an officer on until they are in a cell, then lets the holding end.
	void take_and_let_go(desk& town, uint32_t from)
	{
		go_home(town, town.others[0]);
		for (uint32_t count = from; count < from + 3000 && town.police().held().empty(); count++) town.work(count, count + 1);
		CHECK_EQUAL(town.police().held().size(), 1u);
		if (town.police().held().empty()) return;
		town.police().end_what_is_over(town.police().held()[0].until, *town.simulation.crime, town.acting());
	}
}

TEST("police: one holding ends every case against them one way, and a fine is taken from the household once")
{
	desk town([](crime_settings& c) { quick(c); c.punished = 1; c.prison = 1; c.fine = 3; });
	size_t who = town.others[0];
	Money& money = *town.simulation.money;
	for (uint32_t i = 0; i < 3; i++) town.done(EIGHT + i);
	town.on(0);
	town.work(EIGHT + 3, EIGHT + 60);
	double hardship = money.hardship(who), lost = money.lost(who);
	Money expected = money;
	expected.take(who, 3);
	take_and_let_go(town, EIGHT + 60);
	for (size_t i = 0; i < 3; i++) CHECK_EQUAL((int)town.file(i).end, (int)case_end::FINE); //no prison for a first small crime
	CHECK(money.hardship(who) > hardship);
	CHECK_EQUAL(money.hardship(who), expected.hardship(who));
	CHECK_EQUAL(money.lost(who), lost);
	//but having been fined, the next one is prison's
	town.done(EIGHT + 2000);
	town.on(0);
	town.work(EIGHT + 2000, EIGHT + 2060);
	hardship = money.hardship(who);
	take_and_let_go(town, EIGHT + 2060);
	CHECK_EQUAL((int)town.file(3).end, (int)case_end::PRISON);
	CHECK_EQUAL(money.hardship(who), hardship);
	CHECK(!town.simulation.behaviour.held(who)); //there being no prison yet, they are let go
	uint32_t fined = 0, prison = 0;
	for (const police_day& day : town.police().days()) { fined += day.fined; prison += day.prison; }
	CHECK_EQUAL(fined, 3u);
	CHECK_EQUAL(prison, 1u);
}

TEST("police: a day's pay is lost by whoever is held when their shift begins")
{
	for (bool resting : { false, true })
	{
		desk town([](crime_settings& c) { c.held_from = c.held_to = 24; });
		size_t who = 0;
		for (size_t i : town.others) if (town.simulation.population.people[i].staff) { who = i; break; }
		const person_plan& plan = town.simulation.population.people[who];
		CHECK(plan.staff);
		for (int day = 0; day < 7; day++) if (plan.rests_on((DAY)day) == resting) { town.today = (DAY)day; break; }
		Money& money = *town.simulation.money;
		go_home(town, who);
		uint32_t begins = plan.shift_starts;
		town.police().arrest(who, (begins + A_DAY - 30) % A_DAY, town.acting());
		double before = money.hardship(who), lost = money.lost(who);
		Money expected = money;
		if (!resting) expected.take(who, 1);
		uint32_t from = (begins + A_DAY - 30) % A_DAY;
		for (uint32_t count = from; count < from + 120; count++) town.work(count, count + 1);
		CHECK_EQUAL(money.hardship(who), expected.hardship(who));
		CHECK_EQUAL(money.hardship(who) > before, !resting);
		CHECK_EQUAL(money.lost(who), lost);
	}
}

TEST("money: whoever is held when their shift begins is not paid for that day")
{
	for (bool damaged : { false, true }) for (bool resting : { false, true })
	{
		desk town([](crime_settings& c) { c.held_from = c.held_to = 24; }, 2, false,
			[](simulation_options& options) { options.town.budget.on = true;
				options.town.disease.infection_chance = 0; }); //money and not illness, so nobody has it or catches it
		town.simulation.infection->start_them_off({});
		town.agent(0).set_infection_state(Agent::infection_state::SUCEPTIBLE);
		size_t who = 0;
		for (size_t i : town.others) if (town.simulation.population.people[i].staff) { who = i; break; }
		const person_plan& plan = town.simulation.population.people[who];
		CHECK(plan.staff);
		for (int day = 0; day < 7; day++) if (plan.rests_on((DAY)day) == resting) { town.today = (DAY)day; break; }
		Money& money = *town.simulation.money;
		go_home(town, who);
		if (damaged) town.simulation.places.damage((size_t)plan.daily_place, true); //they are not at home working either
		town.police().arrest(who, (plan.shift_starts + A_DAY - 30) % A_DAY, town.acting());
		Money free = money;
		uint32_t from = (plan.shift_starts + A_DAY - 30) % A_DAY;
		for (uint32_t count = from; count < from + 120; count++) town.work(count, count + 1);
		for (int day = 0; day < 2; day++) //the shift may have begun on the second day
		{
			money.end_the_day(town.simulation.places, town.today, town.simulation.agents);
			free.end_the_day(town.simulation.places, town.today, town.simulation.agents);
		}
		double missed = free.home(who).came_in - money.home(who).came_in;
		CHECK(std::abs(missed - (resting ? 0 : money.wage(who))) < 1e-9);
	}
}

namespace
{
	// Police who notice every breach, in a town where the only rule is masks, and there is approval.
	struct mask_town
	{
		desk town;
		size_t who = 0, shop = 0, police_on_duty = 0;

		explicit mask_town(const std::function<void(crime_settings&)>& change)
			: town([&](crime_settings& c) { c.breaches = c.rule_fines = true; c.rule_noticed = 1; change(c); }, 2, true,
				[](simulation_options& options)
				{
					options.town.approval.on = true;
					orders what;
					what.in_force[(size_t)measure::MASKS] = true;
					options.government = [what](const government_settings&) { return std::make_unique<Says>(what); };
				})
		{
			Simulation& simulation = town.simulation;
			simulation.governance->pass_a_minute(0, simulation.places, simulation.agents);
			for (size_t i = 0; i < simulation.places.count(); i++)
			{
				const Places::building& place = simulation.places.at(i);
				if (!place.station && !place.vehicle && place.type == building_type::SUPERMARKET) shop = i;
			}
			//someone who does as told, and is not too frightened to go without a mask
			for (size_t i : town.others)
			{
				if (simulation.governance->keeps_to(i, measure::MASKS) && !simulation.approval->masks_unasked(i)) { who = i; break; }
			}
		}
		// They take their mask off at this place, and the police see to it if they can.
		void breaks_the_rule(uint32_t count, size_t place)
		{
			Simulation& simulation = town.simulation;
			Agent& agent = town.agent(who);
			simulation.places.leave(agent);
			CHECK(simulation.places.enter(place, agent, false));
			std::optional<true_offence> done = simulation.crime->attempt(who, offence::RULE_BREAKING, town.moment(count), town.looking());
			CHECK(done && done->result == came_to::DONE && done->rule == (int)choice::MASKS);
			simulation.governance->break_rule(agent, simulation.places, choice::MASKS); //as Harm does
			town.police().catch_breaches(town.moment(count), *simulation.crime, town.acting());
		}
		uint32_t noticed() { uint32_t n = 0; for (const police_day& day : town.police().days()) n += day.rules_noticed; return n; }
		uint32_t fined() { uint32_t n = 0; for (const police_day& day : town.police().days()) n += day.rules_fined; return n; }
	};
}

TEST("police: a fine stops a breach at once and costs the household, and a warning leaves it going")
{
	for (bool fine : { false, true })
	{
		mask_town each([&](crime_settings& c) { c.rule_fined = fine; c.rule_fine = 3; });
		Simulation& simulation = each.town.simulation;
		Money& money = *simulation.money;
		each.town.on(0);
		Money expected = money;
		if (fine) expected.take(each.who, 3);
		Approval before = *simulation.approval;
		each.breaks_the_rule(EIGHT, each.shop);
		CHECK_EQUAL(each.noticed(), 1u);
		CHECK_EQUAL(each.fined(), fine ? 1u : 0u);
		CHECK_EQUAL(simulation.governance->breaking(each.who), !fine);
		CHECK_EQUAL(each.town.agent(each.who).lets_out() < 1, fine); //the mask is back on
		CHECK_EQUAL(money.hardship(each.who), expected.hardship(each.who));
		CHECK(!simulation.behaviour.held(each.who));
		CHECK(each.town.police().cases().empty());
		CHECK_EQUAL(each.town.police().officers()[0].busy_until + each.town.police().officers()[1].busy_until, EIGHT + 15);

		//the next morning only those fined feel less fairly treated
		Approval after = *simulation.approval;
		std::vector<person_news> news(simulation.agents.size());
		for (Approval* one : { &before, &after }) one->start_the_day(1, orders(), town_news(), news);
		CHECK_EQUAL(after.part(each.who, approval_part::FAIRNESS) < before.part(each.who, approval_part::FAIRNESS), fine);
		size_t other = each.town.others[0] == each.who ? each.town.others[1] : each.town.others[0];
		CHECK_EQUAL(after.part(other, approval_part::FAIRNESS), before.part(other, approval_part::FAIRNESS));
	}
}

TEST("police: a breach is not seen to at home, with no officer free, or with rule fines off")
{
	enum { AT_HOME, NOBODY_ON, BUSY, OFF };
	for (int why : { AT_HOME, NOBODY_ON, BUSY, OFF })
	{
		mask_town each([&](crime_settings& c) { c.rule_fined = 1; c.rule_fines = why != OFF; });
		if (why != NOBODY_ON) each.town.on(0);
		if (why == BUSY)
		{
			each.town.done(EIGHT); //which the officer takes up
			each.town.work(EIGHT, EIGHT + 1);
		}
		each.breaks_the_rule(EIGHT + 1, why == AT_HOME ? house_of(each.town.simulation, each.who) : each.shop);
		CHECK_EQUAL(each.noticed(), 0u);
		CHECK(each.town.simulation.governance->breaking(each.who));
	}
	CHECK(!plan_for(crime_settings(), false).rule_fines);
}

TEST("police: deterrence cuts only what people are pushed to, by how much police time there is for each resident")
{
	auto pushed_on_the_first_day = [](double deterrence, bool station, double& usual, double& strength)
	{
		simulation_options options = station ? a_policed_town() : a_town({ measure::MASKS });
		options.town.approval.on = true;
		crime_settings& crime = options.town.crime;
		crime.offences = crime.police = true;
		crime.deterrence = deterrence;
		crime.by_approval = 5;
		for (double& rate : crime.rates) rate = 0.02;
		Simulation simulation(options);
		simulation.step();
		strength = simulation.police->deterrence_strength();
		double pushed = 0;
		usual = 0;
		for (size_t o = 0; o < crime_settings::DRAWN; o++)
		{
			usual += simulation.crime->days()[0].usual[o];
			pushed += simulation.crime->days()[0].pushed[o];
		}
		return pushed;
	};
	double usual, strength, usual_without, none;
	double without = pushed_on_the_first_day(0, true, usual_without, strength);
	CHECK(without > 0);
	//two officers, forty hours each, half of it on crime, for 200 people: three times two for 600
	CHECK(std::abs(strength - 3) < 1e-9);
	for (auto [deterrence, left] : { std::pair<double, double>{ 0.1, 0.7 }, { 0.25, 0.25 }, { 1, 0 } })
	{
		double pushed = pushed_on_the_first_day(deterrence, true, usual, none);
		CHECK_EQUAL(usual, usual_without);
		CHECK(std::abs(pushed - without * left) < 1e-9);
	}
	//with nowhere for police to be, nobody is put off
	double unpoliced = pushed_on_the_first_day(1, false, usual, strength);
	CHECK_EQUAL(strength, 0.0);
	CHECK(unpoliced > 0);
}

TEST("police: less is reported as approval falls, and only ever less of the same")
{
	// Which of many thefts, burglaries and damage to a shop get reported.
	auto reported = [](bool police, double by_approval, bool unpopular, std::vector<double>& moods)
	{
		desk town([&](crime_settings& c)
			{
				c.police = police;
				c.reports_by_approval = by_approval;
				for (double& chance : c.reports) chance = 0.8;
				c.victim_sees = c.other_sees = 1;
				c.reach = 0;
				c.about_halves = 0;
				c.arson = 0;
				c.someone_in = 1;
			}, 2, true, [](simulation_options& options) { options.town.approval.on = true; });
		Simulation& simulation = town.simulation;
		Approval& approval = *simulation.approval;
		std::vector<person_news> news(simulation.agents.size());
		approval.start_the_day(0, orders(), town_news(), news);
		if (unpopular)
		{
			for (size_t i = 0; i < simulation.agents.size(); i++)
			{
				for (size_t part = 0; part < (size_t)approval_part::COUNT; part++) approval.nudge(i, (approval_part)part, -0.3);
			}
			approval.start_the_day(1, orders(), town_news(), news);
		}
		size_t thief = town.others[0], victim = town.others[1], burglar = town.others[2], resident = 0;
		//someone whose home neither the burglar nor any friend of theirs lives in
		std::set<size_t> friendly = { house_of(simulation, burglar) };
		for (uint32_t friend_of : simulation.behaviour.friends_of(burglar))
		{
			if (simulation.population.people[friend_of].house != NOWHERE) friendly.insert(house_of(simulation, friend_of));
		}
		while (simulation.population.people[resident].age < 18 || simulation.population.people[resident].house == NOWHERE
			|| friendly.count(house_of(simulation, resident))) resident++;
		size_t house = house_of(simulation, resident), shop = 0;
		for (size_t i = 0; i < simulation.places.count(); i++)
		{
			const Places::building& place = simulation.places.at(i);
			if (!place.station && !place.vehicle && place.type == building_type::SHOP) shop = i;
		}
		auto stand_at = [&](size_t person, size_t place)
		{
			simulation.places.leave(town.agent(person));
			simulation.world->edit_agent_location({ simulation.places.at(place).x, simulation.places.at(place).y }, town.agent(person));
		};
		simulation.places.leave(town.agent(resident));
		CHECK(simulation.places.enter(house, town.agent(resident), false));
		double household = 0;
		size_t at_home = 0;
		for (size_t i = 0; i < simulation.agents.size(); i++)
		{
			if (simulation.population.people[i].age < 18 || simulation.population.people[i].house == NOWHERE || house_of(simulation, i) != house) continue;
			household += approval.of(i);
			at_home++;
		}
		double everyone = 0;
		size_t adults = 0;
		for (size_t i = 0; i < simulation.agents.size(); i++)
		{
			if (simulation.population.people[i].age < 18) continue;
			everyone += approval.of(i);
			adults++;
		}
		moods = { approval.of(victim), household / (double)at_home, everyone / (double)adults };
		std::vector<bool> told;
		for (uint32_t day = 0; day < 600; day++)
		{
			uint32_t count = day * A_DAY + 720;
			town.done(count);
			told.push_back(simulation.crime->all().back().reported >= 0);
			stand_at(burglar, house);
			CHECK(simulation.crime->attempt(burglar, offence::BURGLARY, town.moment(count), town.looking()).has_value());
			CHECK_EQUAL(simulation.crime->all().back().household, (int)house);
			told.push_back(simulation.crime->all().back().reported >= 0);
			stand_at(thief, shop);
			stand_at(victim, shop); //somebody to see it
			CHECK(simulation.crime->attempt(thief, offence::DAMAGE, town.moment(count), town.looking()).has_value());
			CHECK_EQUAL(simulation.crime->all().back().place, (int)shop);
			told.push_back(simulation.crime->all().back().reported >= 0);
		}
		return told;
	};
	std::vector<double> moods, low;
	std::vector<bool> all = reported(true, 0, true, low), liked = reported(true, 1, false, moods), disliked = reported(true, 1, true, low);
	std::vector<bool> off = reported(false, 1, true, low);
	CHECK_EQUAL(all.size(), 1800u);
	CHECK(off == all); //without police nothing falls with approval
	size_t more = 0;
	for (size_t i = 0; i < all.size(); i++) more += (disliked[i] && !liked[i]) || (liked[i] && !all[i]);
	CHECK_EQUAL(more, 0u);
	for (size_t kind = 0; kind < 3; kind++)
	{
		double told = 0;
		for (size_t day = 0; day < 600; day++) told += disliked[day * 3 + kind];
		double expected = 0.8 * (1 - std::max(0.0, 0.5 - low[kind]) / 0.5);
		CHECK(low[kind] < 0.45);
		CHECK(std::abs(told / 600 - expected) < 0.07);
	}
}

TEST("police: warnings alone change nothing that anyone does, however often or however hard police work, and fines do")
{
	auto run = [](double noticed, double level, double fined, uint32_t& seen, std::vector<true_offence>& list)
	{
		simulation_options options = a_policed_town();
		options.town.approval.on = false;
		crime_settings& crime = options.town.crime;
		crime.offences = crime.breaches = crime.police = crime.rule_fines = true;
		for (double& rate : crime.rates) rate = 0;
		crime.rates[(size_t)offence::RULE_BREAKING] = 0.25;
		crime.rule_noticed = noticed;
		crime.rule_fined = fined;
		crime.police_level = level;
		crime.deterrence = 0;
		Simulation simulation(options);
		fingerprint so_far;
		for (int hour = 0; hour < 3 * 24; hour++)
		{
			for (int minute = 0; minute < 60; minute++) simulation.step();
			so_far.add_everyone(simulation);
		}
		so_far.add_next_draw();
		list = simulation.crime->all();
		seen = 0;
		for (const police_day& day : simulation.police->days()) seen += day.rules_noticed;
		return so_far.value();
	};
	auto same = [](const std::vector<true_offence>& a, const std::vector<true_offence>& b)
	{
		if (a.size() != b.size()) return false;
		for (size_t i = 0; i < a.size(); i++)
		{
			if (a[i].what != b[i].what || a[i].result != b[i].result || a[i].minute != b[i].minute || a[i].offender != b[i].offender
				|| a[i].place != b[i].place || a[i].rule != b[i].rule) return false;
		}
		return true;
	};
	uint32_t seen = 0;
	std::vector<true_offence> first, list;
	uint64_t unwatched = run(0, 0.2, 0, seen, first);
	CHECK_EQUAL(seen, 0u);
	CHECK(first.size() > 30);
	for (auto [noticed, level] : { std::pair<double, double>{ 0, 0.8 }, { 1, 0.2 }, { 1, 0.8 } })
	{
		CHECK_EQUAL(run(noticed, level, 0, seen, list), unwatched);
		CHECK(same(list, first));
		CHECK_EQUAL(seen > 0, noticed > 0);
	}
	CHECK(run(1, 0.8, 1, seen, list) != unwatched);
	CHECK(seen > 0);
}

TEST("police: someone held who is infectious can infect an officer, the more so with the multiplier")
{
	auto caught = [](double chance, double spread)
	{
		desk town([&](crime_settings& c) { c.station_spread = spread; c.held_from = c.held_to = 24; }, 2, true,
			[&](simulation_options& options) { options.town.disease.infection_chance = chance; });
		Simulation& simulation = town.simulation;
		size_t who = town.others[0];
		go_home(town, who);
		town.police().arrest(who, EIGHT, town.acting());
		town.on(0);
		Agent& officer = town.agent(town.officers[0]);
		size_t times = 0;
		for (int i = 0; i < 4000; i++)
		{
			town.agent(who).set_infection_state(Agent::infection_state::INFECTED);
			officer.set_infection_state(Agent::infection_state::SUCEPTIBLE);
			simulation.infection->run_infection(Infection::infection_type::EVERYWHERE);
			town.police().note_infections(simulation.infection->just_caught_it(), EIGHT, town.acting());
			//by the list, as one caught before may fall ill on a later count, whatever their state was put back to
			const std::vector<Agent*>& fresh = simulation.infection->just_caught_it();
			times += std::find(fresh.begin(), fresh.end(), &officer) != fresh.end();
		}
		uint32_t noted = 0;
		for (const police_day& day : town.police().days()) noted += day.caught_in_station;
		CHECK_EQUAL((size_t)noted, times);
		return times;
	};
	CHECK(caught(1, 1) > 0);
	size_t alone = caught(0.02, 1), many = caught(0.02, 28);
	std::cout << "    an officer caught it " << alone << " times in 4000 at 1, " << many << " at 28\n";
	CHECK(many > alone * 10);
}

TEST("police: hours held with no officer in, those held while infectious and homes left with no grown-up are counted")
{
	desk town([](crime_settings& c) { c.held_from = c.held_to = 24; });
	Simulation& simulation = town.simulation;
	const std::vector<person_plan>& people = simulation.population.people;
	//a grown-up who is the only one in a house with a child in it
	size_t parent = people.size();
	for (size_t i = 0; i < people.size() && parent == people.size(); i++)
	{
		if (people[i].age < 18 || people[i].house == NOWHERE) continue;
		size_t adults = 0, children = 0;
		for (size_t other = 0; other < people.size(); other++)
		{
			if (people[other].house == people[i].house) (people[other].age < 18 ? children : adults)++;
		}
		if (children > 0 && adults >= 1) parent = i;
	}
	CHECK(parent < people.size());
	if (parent == people.size()) return;
	//the other grown-ups there are in bed, if there are any
	for (size_t other = 0; other < people.size(); other++)
	{
		if (other != parent && people[other].house == people[parent].house && people[other].age >= 18) town.agent(other).set_in_hospital(true);
	}
	go_home(town, parent);
	town.agent(parent).set_infection_state(Agent::infection_state::INFECTED);
	town.police().arrest(parent, EIGHT, town.acting());
	town.work(EIGHT, EIGHT + 60);
	town.on(0);
	town.work(EIGHT + 60, EIGHT + 120);
	const police_day& day = town.police().days()[0];
	CHECK(std::abs(day.hours_with_no_officer - 1) < 0.001);
	CHECK_EQUAL(day.held_infectious, 1u);
	CHECK_EQUAL(day.no_adult_at_home, 1u);
	CHECK_EQUAL(day.held, 1u);
}

namespace
{
	struct share_run
	{
		size_t screened = 0, investigated = 0, arrested = 0;
		double casework = 0; // the share of the minutes worked that were not screening
	};

	// One officer, on for good, and far more new cases than they could ever screen. Every suspect can be found, and is at home.
	share_run overloaded(double casework_time)
	{
		desk town([&](crime_settings& c)
		{
			c.casework_time = casework_time;
			c.victim_sees = 1;
			c.found_stranger = 1;
			c.withdraw = 0;
		});
		for (uint32_t i = 0; i < 700; i++) town.done(EIGHT + i);
		town.on(0);
		auto work = [&](uint32_t from, uint32_t until)
		{
			for (uint32_t count = from; count < until; count++)
			{
				town.police().end_what_is_over(count, *town.simulation.crime, town.acting());
				town.police().work(town.moment(count), *town.simulation.crime, town.acting());
			}
		};
		const uint32_t START = EIGHT + 700, THEN = START + 8 * A_DAY;
		work(START, THEN); // the suspect is out of doors all this while
		share_run run;
		double screening = 0, other = 0;
		for (const police_case& one : town.police().cases())
		{
			bool screened = one.stage != case_stage::NEW;
			run.screened += screened;
			run.investigated += one.stage == case_stage::TO_ARREST;
			screening += screened ? 20 : one.minutes; // 10 minutes at half their time
			other += screened ? one.minutes - 20 : 0;
		}
		if (screening + other > 0) run.casework = other / (screening + other);
		go_home(town, town.others[0]);
		work(THEN, THEN + 2 * A_DAY);
		for (const police_case& one : town.police().cases()) run.arrested += one.arrested >= 0;
		return run;
	}
}

TEST("police: overloaded police still investigate and arrest, in the share of their time kept for it")
{
	share_run third = overloaded(1.0 / 3), half = overloaded(0.5);
	std::cout << "    casework took " << third.casework << " of the time at a third and " << half.casework << " at a half, with "
		<< third.arrested << " and " << half.arrested << " arrests\n";
	CHECK(third.investigated > 0);
	CHECK(third.arrested > 0);
	CHECK(third.casework > 0.27 && third.casework < 0.40);
	CHECK(half.casework > 0.43 && half.casework < 0.57);
}

TEST("police: with no time kept for casework, overloaded police only screen")
{
	share_run none = overloaded(0);
	CHECK(none.screened > 0);
	CHECK_EQUAL(none.investigated, 0u);
	CHECK_EQUAL(none.arrested, 0u);
}

TEST("police: time kept for casework with nothing to investigate goes to screening, and the other way round")
{
	for (double share : { 0.0, 1.0 / 3, 1.0 })
	{
		//nothing to investigate until the first is screened, and nothing to screen after the second
		desk town([&](crime_settings& c) { c.casework_time = share; c.found_unseen = 1; c.withdraw = 0; c.case_minutes = 100; });
		town.done(EIGHT);
		town.done(EIGHT);
		town.on(0);
		town.work(EIGHT, EIGHT + 20);
		CHECK_EQUAL((int)town.file(0).stage, (int)case_stage::SCREENED);
		town.work(EIGHT + 20, EIGHT + 440); //two screenings of 20 minutes and two jobs of 200
		for (size_t i = 0; i < 2; i++) CHECK_EQUAL((int)town.file(i).stage, (int)case_stage::TO_ARREST);
		CHECK(std::abs(town.police().days().back().hours_working - 440.0 / 60) < 0.001);
	}
}
