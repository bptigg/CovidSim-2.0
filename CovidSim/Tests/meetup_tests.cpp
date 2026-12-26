#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <sstream>

#include "harness.h"

#include "Behaviour.h"
#include "Editor.h"
#include "EditorCommands.h"
#include "Simulation.h"

// Friends asking friends along: to the pub in half an hour, to the park on Saturday. These watch a town going about
// its life and look at what gets arranged, who says yes, and whether they turn up.

namespace
{
	using B = building_type;
	using Day = CONSTANTS::DAY_OF_THE_WEEK;

	// Homes, work, a school, and places indoors and out where friends might meet.
	scenario sociable_town(uint32_t people = 400)
	{
		scenario_editor editor;
		editor.start(scenario());
		std::ostringstream out;
		for (auto& command : std::vector<std::string>{
			"fill house 0 0 11 9",
			"place work 20 20 staff=120 capacity=120",
			"place primary-school 18 18 staff=10 capacity=120",
			"place shop 16 20 staff=6 capacity=50 hours=09:00-17:30",
			"place cafe 17 16 staff=8 capacity=40 hours=08:00-18:00",
			"place pub 18 14 staff=10 capacity=120 hours=11:00-23:00",
			"place restaurant 15 16 staff=10 capacity=60 hours=11:00-23:00",
			"place park 12 12",
			"place sports-ground 14 12",
			"place place-of-worship 14 14",
			"place cinema 21 18 staff=10 capacity=200 hours=12:00-23:00" })
		{
			std::string problem = run_command(editor, command, out);
			if (!problem.empty()) std::cout << "    the test's own town is wrong: " << command << ": " << problem << "\n";
		}
		scenario town = editor.town();
		town.people = people;
		town.meet_ups = 1;
		town.disease.infection_chance = 0; // nobody falls ill unless a test makes them
		return town;
	}

	simulation_options options_for(const scenario& town, unsigned int seed)
	{
		simulation_options options;
		options.seed = seed;
		options.town = town;
		return options;
	}

	// The weather is drawn once, when a town is made, so a wet draw would mean nobody met out of doors all run. This
	// finds a seed that gives a fine spell, whatever random numbers the compiler has.
	simulation_options in_fine_weather(const scenario& town, unsigned int seed)
	{
		for (;; seed++)
		{
			Simulation simulation(options_for(town, seed));
			const Enviroment& world = *simulation.world;
			double weather = (simulation.world->get_weather_score() - world.min_weather_score)
				/ (world.max_weather_score - world.min_weather_score);
			if (weather > 0.6) return options_for(town, seed);
		}
	}

	// One arrangement, as it stood just before it was due to begin, and what came of it.
	struct arrangement
	{
		Behaviour::meeting plan;
		uint32_t first_seen = 0;   // the minute it was arranged
		size_t most_together = 0;  // the most of its people who were there at once
		std::map<uint32_t, uint32_t> there_until; // the last minute each was seen there
	};

	uint32_t starts_at(const Behaviour::meeting& plan) { return (uint32_t)plan.day_arranged * 1440 + plan.starts; }

	// Runs the town, keeping a note of everything friends arrange.
	std::map<uint32_t, arrangement> watch(Simulation& simulation, int days)
	{
		std::map<uint32_t, arrangement> seen;
		for (uint32_t minute = 0; minute < (uint32_t)days * 1440; minute++)
		{
			simulation.step();
			for (const auto& [id, plan] : simulation.behaviour.meet_ups())
			{
				auto [found, is_new] = seen.try_emplace(id);
				if (is_new) found->second.first_seen = minute;
				if (minute + 60 <= starts_at(plan) || is_new || minute < found->second.first_seen + 2) found->second.plan = plan;
				size_t together = 0;
				for (uint32_t who : plan.who)
				{
					if (simulation.agents[who]->get_inside() != plan.where) continue;
					together++;
					if (minute >= starts_at(plan)) found->second.there_until[who] = minute;
				}
				if (minute + 10 >= starts_at(plan)) found->second.most_together = std::max(found->second.most_together, together);
			}
			}
		return seen;
	}

	bool knows(const Simulation& simulation, uint32_t one, uint32_t other)
	{
		const std::vector<uint32_t>& friends = simulation.behaviour.friends_of(one);
		return std::find(friends.begin(), friends.end(), other) != friends.end();
	}
}

TEST("meet-ups: friends ask friends along, indoors and out, and they turn up")
{
	Simulation simulation(in_fine_weather(sociable_town(), 81));
	auto seen = watch(simulation, 14);

	size_t with_company = 0, came_together = 0, indoors = 0, outdoors = 0, strangers = 0, soon = 0, another_day = 0;
	for (const auto& [id, what] : seen)
	{
		if (what.plan.who.size() < 2) continue; // nobody could come, so it was only an outing
		with_company++;
		if (what.most_together >= 2) came_together++;
		(open_to_the_sky(simulation.places.at((size_t)what.plan.where).type) ? outdoors : indoors)++;
		(starts_at(what.plan) / 1440 == what.first_seen / 1440 ? soon : another_day)++;
		for (size_t i = 1; i < what.plan.who.size(); i++)
		{
			if (!knows(simulation, what.plan.who[0], what.plan.who[i])) strangers++;
		}
	}
	std::cout << "    in a fortnight 400 people arranged to meet " << with_company << " times (" << outdoors
		<< " out of doors, " << another_day << " for another day), and " << came_together << " came off\n";
	CHECK(with_company > 50);
	CHECK(indoors > 5);
	CHECK(outdoors > 5);
	CHECK(soon > 5);
	CHECK(another_day > 5);
	CHECK_EQUAL(strangers, 0u);
	CHECK(came_together * 2 > with_company); // people mostly do what they said they would
}

TEST("meet-ups: they are arranged for a time to come, when the place is open and nobody is due at work")
{
	Simulation simulation(options_for(sociable_town(), 82));
	auto seen = watch(simulation, 14);

	size_t in_the_past = 0, shut = 0, at_work = 0, looked_at = 0;
	for (const auto& [id, what] : seen)
	{
		looked_at++;
		uint32_t starts = starts_at(what.plan);
		Day day = (Day)(what.plan.day_arranged % 7); // every run begins on a Monday
		if (starts <= what.first_seen) in_the_past++;
		if (!simulation.places.within_hours((size_t)what.plan.where, what.plan.starts, day)) shut++;
		for (uint32_t who : what.plan.who)
		{
			const person_plan& plan = simulation.population.people[who];
			if (plan.daily_place != NOWHERE && !plan.rests_on(day)
				&& between_times(what.plan.starts, plan.shift_starts, plan.shift_ends)) at_work++;
		}
	}
	CHECK(looked_at > 50);
	CHECK_EQUAL(in_the_past, 0u);
	CHECK_EQUAL(shut, 0u);
	CHECK_EQUAL(at_work, 0u);
}

TEST("meet-ups: nobody promises to be in two places at once")
{
	Simulation simulation(options_for(sociable_town(), 89));
	size_t promises = 0, clashes = 0;
	for (uint32_t minute = 0; minute < 14 * 1440; minute++)
	{
		simulation.step();
		if (minute % 15 != 0) continue;
		// what each person has in front of them at this moment; anything called off is already gone
		std::map<uint32_t, std::vector<uint32_t>> starts_for;
		for (const auto& [id, plan] : simulation.behaviour.meet_ups())
		{
			if (starts_at(plan) <= minute) continue;
			for (uint32_t who : plan.who) starts_for[who].push_back(starts_at(plan));
		}
		for (auto& [who, starts] : starts_for)
		{
			std::sort(starts.begin(), starts.end());
			for (size_t i = 1; i < starts.size(); i++)
			{
				promises++;
				if (starts[i] < starts[i - 1] + 40) clashes++; // the shortest anyone plans to be out is longer
			}
		}
	}
	std::cout << "    looked at " << promises << " pairs of promises, " << clashes << " of them clashing\n";
	CHECK(promises > 100);
	// Someone turned away at the door before the rest arrive is free to make other plans, so a very few may overlap.
	CHECK(clashes * 50 < promises);
}

TEST("meet-ups: sociable people are at more of them")
{
	Simulation simulation(options_for(sociable_town(), 83));
	auto seen = watch(simulation, 14);
	double sociable = 0, sociable_people = 0, quiet = 0, quiet_people = 0;
	std::vector<size_t> how_many(simulation.agents.size(), 0);
	for (const auto& [id, what] : seen)
	{
		if (what.plan.who.size() < 2) continue;
		for (uint32_t who : what.plan.who) how_many[who]++;
	}
	for (size_t i = 0; i < how_many.size(); i++)
	{
		double how_sociable = simulation.behaviour.traits(i).sociability;
		if (how_sociable > 0.7) { sociable += how_many[i]; sociable_people++; }
		if (how_sociable < 0.3) { quiet += how_many[i]; quiet_people++; }
	}
	std::cout << "    a sociable person was at " << sociable / sociable_people << " in a fortnight, a quiet one at "
		<< quiet / quiet_people << "\n";
	CHECK(sociable / sociable_people > 1.5 * quiet / quiet_people);
}

TEST("meet-ups: nobody under age is asked to the pub")
{
	scenario town = sociable_town();
	change_scenario(town, "ages", "0,40,40,10,10"); // plenty of teenagers with grown-up friends
	Simulation simulation(options_for(town, 84));
	auto seen = watch(simulation, 14);
	size_t under_age = 0, at_the_pub = 0;
	for (const auto& [id, what] : seen)
	{
		if (simulation.places.at((size_t)what.plan.where).type != B::PUB) continue;
		at_the_pub++;
		for (uint32_t who : what.plan.who) if (simulation.population.people[who].age < 18) under_age++;
	}
	CHECK(at_the_pub > 5);
	CHECK_EQUAL(under_age, 0u);
}

TEST("meet-ups: the ill and careful stay away, and the dead are not expected")
{
	// The same town twice, a third of it ill throughout: once where everyone is careful and once where nobody is.
	auto ill_people_who_met = [](double caution)
	{
		scenario town = sociable_town();
		change_scenario(town, "ages", "0,0,100,0,0");
		town.disease.hospital_chance = by_age();
		Simulation simulation(options_for(town, 85));
		simulation.behaviour.set_caution_for_everyone(caution);
		for (size_t i = 0; i < 120; i++)
		{
			simulation.agents[i]->set_infection_state(Agent::infection_state::INFECTED);
			simulation.agents[i]->set_recovery_time(1000000);
		}
		for (size_t i = 120; i < 160; i++) simulation.agents[i]->set_infection_state(Agent::infection_state::DEAD);
		auto seen = watch(simulation, 10);
		size_t ill = 0, dead = 0;
		for (const auto& [id, what] : seen)
		{
			if (what.plan.who.size() < 2) continue;
			for (uint32_t who : what.plan.who)
			{
				if (who < 120 && what.there_until.count(who)) ill++;
				if (who >= 120 && who < 160) dead++;
			}
		}
		CHECK_EQUAL(dead, 0u);
		return ill;
	};
	size_t careful = ill_people_who_met(1.0), careless = ill_people_who_met(0.0);
	std::cout << "    ill people went to " << careful << " meet-ups when careful, " << careless << " when not\n";
	CHECK(careless > 20);
	CHECK(careful * 5 < careless);
}

TEST("meet-ups: people leave when they have had enough, not all together")
{
	Simulation simulation(options_for(sociable_town(), 86));
	auto seen = watch(simulation, 14);
	size_t in_company = 0, left_apart = 0;
	for (const auto& [id, what] : seen)
	{
		if (what.most_together < 2 || what.there_until.size() < 2) continue;
		in_company++;
		uint32_t first = UINT32_MAX, last = 0;
		for (auto& [who, until] : what.there_until) { first = std::min(first, until); last = std::max(last, until); }
		if (last > first + 5) left_apart++;
	}
	std::cout << "    of " << in_company << " meet-ups, people drifted off separately from " << left_apart << "\n";
	CHECK(in_company > 30);
	CHECK(left_apart * 2 > in_company);
}

TEST("meet-ups: what is over is forgotten, and the clubs carry on")
{
	Simulation simulation(options_for(sociable_town(), 87));
	size_t clubs = simulation.behaviour.meetings().size();
	size_t stale = 0, most_at_once = 0, arranged = 0, at_the_club = 0, wrong_time = 0;
	std::set<uint32_t> ids;
	const int DAYS = 28;
	for (uint32_t minute = 0; minute < DAYS * 1440; minute++)
	{
		simulation.step();
		if (minute % 30 != 0) continue;
		most_at_once = std::max(most_at_once, simulation.behaviour.meet_ups().size());
		for (const auto& [id, plan] : simulation.behaviour.meet_ups())
		{
			ids.insert(id);
			if (minute > starts_at(plan) + plan.lasts + 60) stale++; // an hour's grace for the clearing up
		}
		if (minute < (DAYS - 7) * 1440) continue;
		// in the last week, look in on every club an hour after it began, and find its own people there
		for (const Behaviour::meeting& club : simulation.behaviour.meetings())
		{
			if (!club.regular) wrong_time++;
			bool today = (club.on_days & (1 << (minute / 1440 % 7))) != 0;
			if (!today || minute % 1440 != (uint32_t)club.starts + 60) continue;
			for (uint32_t member : club.who) at_the_club += simulation.agents[member]->get_inside() == club.where ? 1 : 0;
		}
	}
	arranged = ids.size();
	std::cout << "    " << arranged << " meet-ups in four weeks, never more than " << most_at_once << " on the books, and "
		<< at_the_club << " people at their clubs in the last week\n";
	CHECK(clubs > 0);
	CHECK_EQUAL(simulation.behaviour.meetings().size(), clubs);
	CHECK_EQUAL(wrong_time, 0u);
	CHECK_EQUAL(stale, 0u);
	CHECK(arranged > 4 * most_at_once);
	CHECK(at_the_club > clubs);
}

TEST("meet-ups: nobody arranges anything under the old timetable")
{
	scenario town = sociable_town();
	town.behaviour = behaviour_model::TIMETABLE;
	Simulation simulation(options_for(town, 88));
	CHECK_EQUAL(watch(simulation, 3).size(), 0u);
}

TEST("meet-ups: a town that does not ask for them has none, and its file does not mention them")
{
	scenario town = sociable_town();
	CHECK_EQUAL(scenario().meet_ups, 0.0);
	town.meet_ups = 0;
	Simulation simulation(options_for(town, 3));
	size_t arranged = 0;
	for (int minute = 0; minute < 7 * 1440; minute++)
	{
		simulation.step();
		arranged += simulation.behaviour.meet_ups().size();
	}
	CHECK_EQUAL(arranged, 0u);

	std::string path = (std::filesystem::temp_directory_path() / "covidsim_meet_ups.cvsn").string();
	auto saved = [&path](const scenario& what)
	{
		CHECK_EQUAL(save_scenario(what, path), "");
		std::ifstream in(path, std::ios::binary);
		return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
	};
	CHECK(saved(town).find("MEET") == std::string::npos);
	town.meet_ups = 0.5;
	CHECK(saved(town).find("MEET") != std::string::npos);
	scenario loaded;
	CHECK_EQUAL(load_scenario(loaded, path), "");
	CHECK_EQUAL(loaded.meet_ups, 0.5);
	std::filesystem::remove(path);
}

TEST("meet-ups: they are switched on by name, as a chance")
{
	scenario_editor editor;
	editor.start(sociable_town());
	std::ostringstream out;
	CHECK_EQUAL(run_command(editor, "set meet_ups 0.25", out), "");
	CHECK_EQUAL(editor.town().meet_ups, 0.25);
	scenario town = editor.town();
	town.meet_ups = 1.5;
	CHECK(!check_scenario(town).empty());
}
