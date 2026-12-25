#include <map>
#include <set>
#include <sstream>

#include "harness.h"

#include "Behaviour.h"
#include "Editor.h"
#include "EditorCommands.h"
#include "Simulation.h"

namespace
{
	using B = building_type;
	using Day = CONSTANTS::DAY_OF_THE_WEEK;

	// A town with homes, work, a school and somewhere to go of an evening.
	scenario lively_town(uint32_t people = 300)
	{
		scenario_editor editor;
		editor.start(scenario());
		std::ostringstream out;
		for (auto& command : std::vector<std::string>{
			"fill house 0 0 9 9",                                  // 100 houses, four each
			"place work 20 20 staff=120 capacity=120",
			"place primary-school 18 18 staff=10 capacity=120",
			"place supermarket 15 20 staff=20 capacity=200 hours=08:00-20:00",
			"place shop 16 20 staff=6 capacity=50 hours=09:00-17:30",
			"place cafe 17 20 staff=6 capacity=20 hours=08:00-17:00",
			"place pub 18 20 staff=8 capacity=60 hours=11:00-23:00",
			"place park 12 12",
			"place cinema 21 18 staff=10 capacity=200 hours=12:00-23:00" })
		{
			std::string problem = run_command(editor, command, out);
			if (!problem.empty()) std::cout << "    the test's own town is wrong: " << command << ": " << problem << "\n";
		}
		scenario town = editor.town();
		town.people = people;
		return town;
	}

	struct week
	{
		std::map<size_t, std::set<B>> visited;   // which kinds of place each person went to
		std::map<size_t, size_t> minutes_out;    // how long each person spent somewhere that was not home, work or school
		std::map<B, size_t> visits;              // how many people-minutes each kind saw, not counting its staff
		size_t at_home_at_three = 0;
		size_t people = 0;
	};

	// Runs a week, watching where everyone is.
	week watch_a_week(Simulation& simulation, int days = 7)
	{
		week seen;
		seen.people = simulation.agents.size();
		std::map<Agent*, size_t> number;
		for (size_t i = 0; i < simulation.agents.size(); i++) number[simulation.agents[i].get()] = i;

		for (int minute = 0; minute < days * 1440; minute++)
		{
			int now = simulation.minute_of_day();
			simulation.step();
			for (size_t place = 0; place < simulation.places.count(); place++)
			{
				const Places::building& here = simulation.places.at(place);
				if (here.station) continue;
				for (Agent* agent : here.inside)
				{
					if (here.type == B::HOUSE && now == 3 * 60) seen.at_home_at_three++;
					if (agent->working_here()) continue; // the people behind the counter are at work, not out
					seen.visited[number[agent]].insert(here.type);
					seen.visits[here.type]++;
					bool somewhere_else = here.type != B::HOUSE && here.type != B::GENERIC_WORK && here.type != B::PRIMARY_SCHOOL;
					if (somewhere_else) seen.minutes_out[number[agent]]++;
				}
			}
		}
		return seen;
	}

	bool went_out(const week& seen, size_t person)
	{
		for (B type : seen.visited.count(person) ? seen.visited.at(person) : std::set<B>{})
		{
			if (type != B::HOUSE && type != B::GENERIC_WORK && type != B::PRIMARY_SCHOOL) return true;
		}
		return false;
	}
}

TEST("behaviour: everyone is tucked up at home in the small hours")
{
	simulation_options options;
	options.seed = 30;
	options.town = lively_town();
	Simulation simulation(options);
	week seen = watch_a_week(simulation, 3);
	// Three nights, 300 people: nearly everyone should be home each time.
	CHECK(seen.at_home_at_three > 3 * 270);
}

TEST("behaviour: people go out during the week, to all sorts of places")
{
	simulation_options options;
	options.seed = 31;
	options.town = lively_town();
	Simulation simulation(options);
	week seen = watch_a_week(simulation);

	size_t went = 0;
	for (size_t i = 0; i < simulation.agents.size(); i++) went += went_out(seen, i) ? 1 : 0;
	std::cout << "    " << went << " of 300 went somewhere other than home, work or school in a week\n";
	CHECK(went > 150);
	for (B type : { B::SUPERMARKET, B::SHOP, B::CAFE, B::PUB, B::PARK, B::CINEMA })
	{
		if (seen.visits[type] == 0) std::cout << "    nobody went to the " << type_name(type) << " all week\n";
		CHECK(seen.visits[type] > 0);
	}
}

TEST("behaviour: sociable people go out more than unsociable ones")
{
	simulation_options options;
	options.seed = 32;
	options.town = lively_town();
	Simulation simulation(options);
	week seen = watch_a_week(simulation);

	size_t sociable_minutes = 0, sociable = 0, quiet_minutes = 0, quiet = 0;
	for (size_t i = 0; i < simulation.agents.size(); i++)
	{
		double how_sociable = simulation.behaviour.traits(i).sociability;
		size_t minutes = seen.minutes_out.count(i) ? seen.minutes_out[i] : 0;
		if (how_sociable > 0.75) { sociable++; sociable_minutes += minutes; }
		if (how_sociable < 0.25) { quiet++; quiet_minutes += minutes; }
	}
	CHECK(sociable > 20);
	CHECK(quiet > 20);
	double sociable_hours = (double)sociable_minutes / sociable / 60, quiet_hours = (double)quiet_minutes / quiet / 60;
	std::cout << "    sociable people were out " << sociable_hours << " hours in the week, quiet ones " << quiet_hours << "\n";
	CHECK(sociable_hours > quiet_hours * 1.2);
}

TEST("behaviour: children are not found in the pub")
{
	simulation_options options;
	options.seed = 33;
	options.town = lively_town();
	Simulation simulation(options);
	size_t children_out = 0;
	for (int minute = 0; minute < 7 * 1440; minute++)
	{
		simulation.step();
		for (size_t place = 0; place < simulation.places.count(); place++)
		{
			const Places::building& here = simulation.places.at(place);
			if (here.type != B::PUB && here.type != B::CINEMA) continue;
			for (Agent* agent : here.inside)
			{
				if (here.type == B::PUB && agent->age < 18) children_out++;
			}
		}
	}
	CHECK_EQUAL(children_out, 0u);
}

TEST("behaviour: nobody gets into a place that is shut, full, or unstaffed")
{
	simulation_options options;
	options.seed = 34;
	options.town = lively_town();
	Simulation simulation(options);
	size_t wrong = 0;
	for (int minute = 0; minute < 5 * 1440; minute++)
	{
		int now = simulation.minute_of_day();
		Day today = simulation.day();
		simulation.step();
		for (size_t place = 0; place < simulation.places.count(); place++)
		{
			const Places::building& here = simulation.places.at(place);
			// a house takes visitors beyond the people who live there; nowhere else does
			uint32_t room = here.type == B::HOUSE ? here.capacity + 3 : here.capacity;
			if (here.inside.size() > room) wrong++;
			if (here.type == B::HOUSE || here.inside.empty()) continue;
			// nobody is in a public place outside its hours, staff included
			if (!simulation.places.within_hours(place, now, today)) wrong++;
		}
	}
	CHECK_EQUAL(wrong, 0u);
}

TEST("behaviour: what people want stays within bounds")
{
	simulation_options options;
	options.seed = 35;
	options.town = lively_town(100);
	Simulation simulation(options);
	for (int minute = 0; minute < 10 * 1440; minute++) simulation.step();
	size_t out_of_bounds = 0;
	for (size_t i = 0; i < simulation.agents.size(); i++)
	{
		const person_needs& wants = simulation.behaviour.needs(i);
		for (double value : { wants.tiredness, wants.hunger, wants.company, wants.supplies })
		{
			if (value < 0 || value > 1) out_of_bounds++;
		}
	}
	CHECK_EQUAL(out_of_bounds, 0u);
}

TEST("behaviour: careful people stay at home when they feel ill")
{
	// The same town twice: once where everyone is careful, once where nobody is.
	auto days_at_work = [](double caution)
	{
		scenario town = lively_town(200);
		change_scenario(town, "ages", "0,0,100,0,0");
		simulation_options options;
		options.seed = 36;
		options.town = town;
		Simulation simulation(options);
		simulation.behaviour.set_caution_for_everyone(caution);
		// make a tenth of the town infectious, so there is plenty of illness about
		for (size_t i = 0; i < 20; i++)
		{
			simulation.agents[i]->set_infection_state(Agent::infection_state::INFECTED);
			simulation.agents[i]->set_recovery_time(1000000);
		}
		size_t minutes_at_work = 0;
		for (int minute = 0; minute < 5 * 1440; minute++)
		{
			simulation.step();
			for (size_t place = 0; place < simulation.places.count(); place++)
			{
				if (simulation.places.at(place).type != B::GENERIC_WORK) continue;
				for (Agent* agent : simulation.places.at(place).inside)
				{
					if (agent->get_infection_state() == Agent::infection_state::INFECTED) minutes_at_work++;
				}
			}
		}
		return minutes_at_work;
	};
	size_t careful = days_at_work(1.0), careless = days_at_work(0.0);
	std::cout << "    careful " << careful << " minutes at work while ill, careless " << careless << "\n";
	CHECK(careful < careless / 2);
}

TEST("behaviour: the old fixed timetable is still there to compare against")
{
	simulation_options options;
	options.seed = 37;
	options.town = lively_town();
	CHECK_EQUAL(change_scenario(options.town, "behaviour", "timetable"), "");
	Simulation simulation(options);
	week seen = watch_a_week(simulation, 3);
	CHECK_EQUAL(seen.visits[B::PUB], 0u);  // visits counts customers, and on this setting there are none
	CHECK_EQUAL(seen.visits[B::PARK], 0u);
	// but people still go to work: at noon on the next weekday the workplace is busy
	while (simulation.minute_of_day() != 12 * 60) simulation.step();
	size_t at_work = 0;
	for (size_t place = 0; place < simulation.places.count(); place++)
	{
		if (simulation.places.at(place).type == B::GENERIC_WORK) at_work = simulation.places.at(place).inside.size();
	}
	CHECK(at_work > 0);
}
