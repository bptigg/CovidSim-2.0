#include <map>
#include <set>
#include <sstream>

#include "harness.h"

#include "Editor.h"
#include "EditorCommands.h"
#include "Places.h"
#include "Simulation.h"

namespace
{
	using B = building_type;
	using Day = CONSTANTS::DAY_OF_THE_WEEK;

	scenario town_from(const std::vector<std::string>& commands, uint32_t people = 200)
	{
		scenario_editor editor;
		editor.start(scenario());
		std::ostringstream out;
		for (auto& command : commands)
		{
			std::string problem = run_command(editor, command, out);
			if (!problem.empty()) std::cout << "    the test's own town is wrong: " << command << ": " << problem << "\n";
		}
		scenario town = editor.town();
		town.people = people;
		return town;
	}

	// Everyone is an adult working at the one workplace, and two to a house.
	scenario commuter_town(uint32_t people = 20)
	{
		scenario town = town_from({ "fill house 0 0 9 0 small", "place work 20 20 staff=1000 capacity=1000" }, people);
		change_scenario(town, "ages", "0,0,100,0,0");
		return town;
	}

	// Places are numbered in the order the scenario lists them, which is easy to miscount, so the tests look them up.
	size_t find_place(const Simulation& simulation, B type)
	{
		for (size_t i = 0; i < simulation.places.count(); i++)
		{
			if (!simulation.places.at(i).station && simulation.places.at(i).type == type) return i;
		}
		std::cout << "    the test's own town has no " << type_name(type) << "\n";
		return 0;
	}

	size_t find_station(const Simulation& simulation)
	{
		for (size_t i = 0; i < simulation.places.count(); i++)
		{
			if (simulation.places.at(i).station) return i;
		}
		std::cout << "    the test's own town has no station\n";
		return 0;
	}

	size_t indoors(const Simulation& simulation)
	{
		size_t inside = 0;
		for (size_t i = 0; i < simulation.places.count(); i++) inside += simulation.places.at(i).inside.size();
		return inside;
	}

	// Runs to a time of day on the first Monday, and says how many people are inside each kind of building.
	std::map<B, size_t> at_time(Simulation& simulation, int minute)
	{
		while (simulation.minute_of_day() != minute) simulation.step();
		std::map<B, size_t> counts;
		for (size_t i = 0; i < simulation.places.count(); i++) counts[simulation.places.at(i).type] += simulation.places.at(i).inside.size();
		return counts;
	}
}

TEST("movement: people walk towards where they are going, whichever way it is")
{
	// Four corners, so a direction that is never taken shows up as a journey that never ends.
	for (auto [to_x, to_y] : { std::pair{ 30u, 30u }, std::pair{ 30u, 2u }, std::pair{ 2u, 30u }, std::pair{ 2u, 2u } })
	{
		scenario town = town_from({ "set grid_size 40" });
		simulation_options options;
		options.seed = 7;
		options.town = town;
		Simulation simulation(options);
		auto& walker = simulation.agents[0];
		simulation.world->edit_agent_location({ 16, 16 }, *walker);
		walker->set_task_state(Agent::task_state::TRANSIT);
		walker->set_target_location({ to_x, to_y });

		int minutes = 0;
		while (walker->get_location() != std::make_pair(to_x, to_y) && minutes < 400)
		{
			simulation.walk(0);
			minutes++;
		}
		std::cout << "    " << to_x << "," << to_y << " reached after " << minutes << " minutes\n";
		CHECK(minutes < 400);
	}
}

TEST("places: opening hours say when a building is in use")
{
	Places places(town_from({ "place work 1 1 hours=09:00-17:00", "place house 2 2", "place pub 3 3 hours=11:00-23:00" }));
	CHECK_EQUAL(places.count(), 3u);
	CHECK(!places.within_hours(0, 8 * 60, Day::MONDAY));
	CHECK(places.within_hours(0, 12 * 60, Day::MONDAY));
	CHECK(!places.within_hours(0, 12 * 60, Day::SATURDAY)); // an office keeps to weekdays
	CHECK(places.within_hours(1, 3 * 60, Day::SUNDAY));     // home is always open
	CHECK(places.within_hours(2, 12 * 60, Day::SATURDAY));  // the pub opens at the weekend
	CHECK(!places.within_hours(2, 2 * 60, Day::SATURDAY));
}

TEST("places: a building is never fuller than its capacity, and nobody is in two at once")
{
	// A house takes a few visitors beyond the people who live there, so that friends can call on one another; a
	// shop or an office is full when it is full.
	Places places(town_from({ "place house 0 0 small", "place house 1 1", "place shop 2 2 capacity=2" }));
	std::vector<std::shared_ptr<Agent>> people;
	for (int i = 0; i < 8; i++) people.push_back(std::make_shared<Agent>());
	for (int i = 0; i < 5; i++) CHECK(places.enter(0, *people[i], false)); // two live there, three are visiting
	CHECK(!places.enter(0, *people[5], false));
	CHECK_EQUAL(places.at(0).inside.size(), 5u);
	CHECK(places.enter(2, *people[6], false));
	CHECK(places.enter(2, *people[7], false));
	CHECK(!places.enter(2, *people[5], false)); // the shop holds two and no more
	for (int i = 1; i < 5; i++) places.leave(*people[i]);

	CHECK(places.enter(1, *people[0], false)); // moving house
	CHECK_EQUAL(places.at(0).inside.size(), 0u);
	CHECK_EQUAL(places.at(1).inside.size(), 1u);
	places.leave(*people[0]);
	CHECK_EQUAL(places.at(1).inside.size(), 0u);
	places.leave(*people[0]); // leaving twice does no harm
	CHECK_EQUAL(places.at(1).inside.size(), 0u);
}

TEST("routine: workers are at work in the day and home at night")
{
	scenario town = commuter_town();
	simulation_options options;
	options.seed = 1;
	options.town = town;
	Simulation simulation(options);

	CHECK_EQUAL(at_time(simulation, 3 * 60)[B::HOUSE], 20u);

	// Everyone who is well is at work at noon. One person starts the outbreak, and a careful person who feels ill
	// stays at home, so we count the well ones rather than the heads in each building.
	at_time(simulation, 12 * 60);
	size_t well_at_work = 0, well_elsewhere = 0;
	for (auto& agent : simulation.agents)
	{
		if (agent->get_infection_state() == Agent::infection_state::INFECTED) continue;
		int where = agent->get_inside();
		bool at_work = where >= 0 && simulation.places.at(where).type == B::GENERIC_WORK;
		(at_work ? well_at_work : well_elsewhere)++;
	}
	CHECK(well_at_work >= 19);
	CHECK_EQUAL(well_elsewhere, 0u);

	CHECK_EQUAL(at_time(simulation, 21 * 60)[B::HOUSE], 20u);
}

TEST("routine: nobody goes to work at the weekend")
{
	simulation_options options;
	options.seed = 2;
	options.town = commuter_town();
	Simulation simulation(options);
	while (simulation.day() != Day::SATURDAY || simulation.minute_of_day() != 12 * 60) simulation.step();
	//Most will be at home, though one may be out on the way somewhere: this is about work, not about staying in.
	CHECK(indoors(simulation) >= 18u);
	for (size_t i = 0; i < simulation.places.count(); i++)
	{
		if (simulation.places.at(i).type == B::GENERIC_WORK) CHECK_EQUAL(simulation.places.at(i).inside.size(), 0u);
	}
}

TEST("routine: children are at school and their parents at work")
{
	scenario town = town_from({ "fill house 0 0 9 1 large", "place primary-school 15 15", "place work 20 20 staff=1000 capacity=1000" }, 100);
	change_scenario(town, "ages", "0,50,50,0,0"); // half children aged 5 to 17, half adults
	simulation_options options;
	options.seed = 3;
	options.town = town;
	Simulation simulation(options);
	std::map<B, size_t> counts = at_time(simulation, 12 * 60);
	CHECK(counts[B::PRIMARY_SCHOOL] > 10);
	CHECK(counts[B::GENERIC_WORK] > 10);
	CHECK_EQUAL(counts[B::PRIMARY_SCHOOL] + counts[B::GENERIC_WORK] + counts[B::HOUSE], 100u);
}

TEST("routine: everyone is either indoors or out in the town, never both and never lost")
{
	scenario town = town_from({ "fill house 0 0 9 1 large", "place primary-school 15 15", "place work 20 20 staff=500 capacity=500",
		"place pub 25 25 hours=11:00-23:00" }, 150);
	simulation_options options;
	options.seed = 4;
	options.town = town;
	Simulation simulation(options);
	for (int minute = 0; minute < 3 * 1440; minute++)
	{
		simulation.step();
		if (minute % 97 != 0) continue;
		CHECK(indoors(simulation) <= 150u);
		std::set<Agent*> seen;
		for (size_t i = 0; i < simulation.places.count(); i++)
		{
			for (Agent* agent : simulation.places.at(i).inside) CHECK(seen.insert(agent).second);
		}
	}
}

TEST("infection: being indoors together is how a household catches it")
{
	// One infectious adult in a house of four, nobody leaving: the others should catch it over the illness.
	scenario town = town_from({ "place house 0 0" }, 4);
	change_scenario(town, "ages", "0,0,0,0,100"); // retired, so nobody goes to work
	size_t caught = 0;
	const int RUNS = 40;
	const int DAYS = 12; // short enough that nobody has had time to lose their immunity and be counted as never ill
	for (unsigned seed = 1; seed <= RUNS; seed++)
	{
		simulation_options options;
		options.seed = seed;
		options.town = town;
		Simulation simulation(options);
		for (int minute = 0; minute < DAYS * 1440; minute++) simulation.step();
		caught += 4 - simulation.infection->num_sucept() - 1; // everyone but the first case
	}
	double each = (double)caught / RUNS / 3;
	std::cout << "    " << each * 100 << "% of the three others caught it\n";
	// The index case here never leaves the house, so this runs higher than a household where people go out. The
	// multiplier behind it is an assumption, and each compiler's random numbers differ, so this is a wide sanity check.
	CHECK(each > 0.2);
	CHECK(each < 0.85);
}

TEST("infection: people indoors are safe from an infectious person outside the door")
{
	scenario town = town_from({ "place house 0 0" }, 2);
	change_scenario(town, "ages", "0,0,0,0,100");
	simulation_options options;
	options.seed = 5;
	options.town = town;
	options.town.disease.infection_chance = 1; // certain, if they could meet at all
	Simulation simulation(options);
	// put the infectious one outside, right next to the house
	simulation.places.leave(*simulation.agents[0]);
	simulation.world->edit_agent_location({ 1, 0 }, *simulation.agents[0]);
	for (int minute = 0; minute < 500; minute++)
	{
		simulation.infection->run_infection(Infection::infection_type::OUTDOORS);
		simulation.infection->run_infection(Infection::infection_type::INDOORS);
	}
	CHECK_EQUAL(simulation.infection->num_latent(), 0u);
}

TEST("infection: a town with no buildings behaves as it did before")
{
	simulation_options options;
	options.seed = 6;
	Simulation simulation(options);
	CHECK_EQUAL(simulation.places.count(), 0u);
	for (int minute = 0; minute < 21 * 1440; minute++) simulation.step();
	unsigned int ever = 200 - simulation.infection->num_sucept();
	std::cout << "    " << ever << " people caught it in 21 days outdoors\n";
	// With nowhere indoors to share air, the disease barely moves: two people on the same square of open ground
	// are rarely within breathing distance of each other, and never for long.
	CHECK(ever < 10);
}

TEST("work: offices and schools are nine to five on weekdays")
{
	scenario town = town_from({ "fill house 0 0 9 1 large", "place work 20 20 staff=40 capacity=40" }, 60);
	change_scenario(town, "ages", "0,0,100,0,0");
	simulation_options options;
	options.seed = 20;
	options.town = town;
	Simulation simulation(options);
	CHECK(at_time(simulation, 12 * 60)[B::GENERIC_WORK] > 30);
	CHECK_EQUAL(at_time(simulation, 20 * 60)[B::GENERIC_WORK], 0u); // home for the evening
	while (simulation.day() != Day::SATURDAY || simulation.minute_of_day() != 12 * 60) simulation.step();
	CHECK_EQUAL(at_time(simulation, 12 * 60)[B::GENERIC_WORK], 0u);
}

TEST("work: a shop is staffed by shifts, every day of the week")
{
	scenario town = town_from({ "fill house 0 0 9 1 large", "place shop 20 20 staff=40 capacity=200 hours=08:00-20:00" }, 60);
	change_scenario(town, "ages", "0,0,100,0,0");
	simulation_options options;
	options.seed = 21;
	options.town = town;
	Simulation simulation(options);

	// Every day of the week, early and late, somebody is behind the counter.
	for (int day = 0; day < 7; day++)
	{
		for (int hour : { 9, 19 })
		{
			while (simulation.minute_of_day() != hour * 60) simulation.step();
			size_t working = simulation.places.at(find_place(simulation, B::SHOP)).inside.size();
			if (working == 0) std::cout << "    nobody in the shop on day " << day << " at " << hour << ":00\n";
			CHECK(working > 0);
			CHECK(simulation.places.serving(find_place(simulation, B::SHOP), simulation.minute_of_day(), simulation.day()));
		}
		while (simulation.minute_of_day() != 23 * 60) simulation.step();
		simulation.step();
	}
}

TEST("work: shift workers do not live at work")
{
	scenario town = town_from({ "fill house 0 0 9 1 large", "place shop 20 20 staff=40 capacity=200 hours=08:00-20:00" }, 60);
	change_scenario(town, "ages", "0,0,100,0,0");
	simulation_options options;
	options.seed = 22;
	options.town = town;
	Simulation simulation(options);

	// A week of minutes, counting how long each person spends at work and how many days they get off.
	std::map<Agent*, size_t> minutes_at_work;
	std::map<Agent*, std::set<int>> days_worked;
	for (int minute = 0; minute < 7 * 1440; minute++)
	{
		simulation.step();
		int today = (int)simulation.day();
		for (Agent* agent : simulation.places.at(find_place(simulation, B::SHOP)).inside)
		{
			if (!agent->working_here()) continue; // customers are not on the rota
			minutes_at_work[agent]++;
			days_worked[agent].insert(today);
		}
	}
	size_t too_long = 0, no_days_off = 0;
	for (auto& [agent, minutes] : minutes_at_work)
	{
		if (minutes > 5 * 9 * 60) too_long++;              // nobody does more than nine hours on five days
		if (days_worked[agent].size() > 5) no_days_off++;  // and everybody gets two days off
	}
	CHECK_EQUAL(too_long, 0u);
	CHECK_EQUAL(no_days_off, 0u);
	CHECK(minutes_at_work.size() > 30); // most of the forty staff did work
}

TEST("work: a hospital is staffed right through the night")
{
	scenario town = town_from({ "fill house 0 0 9 1 large", "place hospital 20 20 staff=60 capacity=600" }, 90);
	change_scenario(town, "ages", "0,0,100,0,0");
	simulation_options options;
	options.seed = 23;
	options.town = town;
	Simulation simulation(options);
	for (int hour : { 3, 11, 19 })
	{
		while (simulation.minute_of_day() != hour * 60) simulation.step();
		size_t on_duty = simulation.places.at(find_place(simulation, B::HOSPITAL)).inside.size();
		if (on_duty == 0) std::cout << "    nobody in the hospital at " << hour << ":00\n";
		CHECK(on_duty > 0);
	}
}

TEST("work: stations need workers as well")
{
	scenario town = town_from({ "fill house 0 0 9 1 large", "station 20 20 bus,train staff=30 capacity=300" }, 60);
	change_scenario(town, "ages", "0,0,100,0,0");
	simulation_options options;
	options.seed = 24;
	options.town = town;
	Simulation simulation(options);
	CHECK_EQUAL(simulation.places.count(), 21u); // twenty houses and the station
	while (simulation.minute_of_day() != 12 * 60) simulation.step();
	CHECK(simulation.places.at(find_station(simulation)).inside.size() > 0);
}

TEST("work: a shop with nobody working is not open to anyone")
{
	Places places(town_from({ "place shop 1 1 staff=4 capacity=50 hours=08:00-20:00", "place park 2 2", "place house 3 3" }));
	CHECK(places.within_hours(0, 12 * 60, Day::SATURDAY));
	CHECK(!places.serving(0, 12 * 60, Day::SATURDAY)); // open, but nobody is behind the counter
	std::shared_ptr<Agent> worker = std::make_shared<Agent>();
	places.enter(0, *worker, true);
	CHECK(places.serving(0, 12 * 60, Day::SATURDAY));
	CHECK(!places.serving(0, 7 * 60, Day::SATURDAY));  // too early, whoever is inside
	CHECK(places.serving(1, 7 * 60, Day::SUNDAY));     // a park needs nobody
	CHECK(places.serving(2, 7 * 60, Day::SUNDAY));     // nor does a home
}

TEST("infection: the disease passes from person to person inside a town")
{
	// Houses and a workplace give enough contact for onward infection, but not for a runaway outbreak: until people
	// go shopping, visit friends and take the bus, one case leads to about one more, so this counts across runs.
	scenario town = town_from({ "fill house 0 0 9 9 large", "place work 20 20 staff=200 capacity=200",
		"place shop 22 20 staff=20 capacity=100 hours=08:00-20:00" }, 300);
	unsigned int ever = 0;
	const int RUNS = 10;
	for (unsigned seed = 1; seed <= RUNS; seed++)
	{
		simulation_options options;
		options.seed = seed;
		options.town = town;
		Simulation simulation(options);
		for (int minute = 0; minute < 40 * 1440; minute++) simulation.step();
		ever += 300 - simulation.infection->num_sucept();
	}
	std::cout << "    " << ever << " people caught it across " << RUNS << " runs of 40 days, starting from one case each\n";
	CHECK(ever > RUNS); // more than just the first case in each run
}
