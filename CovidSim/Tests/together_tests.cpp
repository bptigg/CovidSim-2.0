// What has to hold where cars, friends' meet-ups and the government meet: each was built without the others, and each
// is right on its own.

#include <algorithm>
#include <functional>
#include <iostream>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "../Tools/setting_kind.h"
#include "Editor.h"
#include "EditorCommands.h"
#include "Simulation.h"
#include "harness.h"

namespace
{
	using B = building_type;

	scenario town_from(const std::vector<std::string>& commands, uint32_t people)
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
		town.disease.infection_chance = 0; // these are about where people go
		return town;
	}

	// Everybody lives near everything, and asks their friends along whenever they can.
	scenario sociable_town(uint32_t people = 600)
	{
		scenario town = town_from({ "fill house 0 0 14 11", "place work 20 20 staff=250 capacity=250", "place supermarket 16 20 staff=9 capacity=80",
			"place cafe 17 16 staff=8 capacity=80 hours=08:00-18:00", "place pub 18 14 staff=10 capacity=150 hours=11:00-23:00",
			"place restaurant 15 16 staff=10 capacity=80 hours=11:00-23:00", "place park 12 13", "place sports-ground 14 13",
			"place cinema 21 18 staff=10 capacity=200 hours=12:00-23:00" }, people);
		town.meet_ups = 1;
		return town;
	}

	// Two estates far from everything and from each other, so that nobody gets anywhere without a car.
	scenario spread_out_town(uint32_t people)
	{
		scenario town = town_from({ "set grid_size 80", "fill house 0 0 9 9", "fill house 60 60 69 69", "place work 40 5 staff=150 capacity=150",
			"place supermarket 40 40 staff=20 capacity=200 hours=08:00-20:00", "place pub 44 40 staff=8 capacity=150 hours=11:00-23:00",
			"place cafe 42 40 staff=8 capacity=150 hours=11:00-23:00", "place park 30 30" }, people);
		town.cars.owned = 0.6;
		town.cars.family_lifts = town.cars.friend_lifts = 1;
		return town;
	}

	// Orders these measures from one day on, and nothing before it.
	class FromDay : public Government
	{
		std::vector<measure> m_measures;
		uint32_t m_first;
	public:
		FromDay(std::vector<measure> measures, uint32_t first) : m_measures(std::move(measures)), m_first(first) {}
		orders decide(const situation& today) override
		{
			orders what;
			for (measure each : m_measures) what.in_force[(size_t)each] = (uint32_t)today.day >= m_first;
			return what;
		}
	};

	simulation_options under(const scenario& town, const std::vector<measure>& measures, unsigned int seed, uint32_t from_day = 0)
	{
		simulation_options options;
		options.seed = seed;
		options.town = town;
		options.government = [=](const government_settings&) { return std::make_unique<FromDay>(measures, from_day); };
		return options;
	}

	int home_of(const Simulation& simulation, size_t person)
	{
		int house = simulation.population.people[person].house;
		return house == NOWHERE ? NOWHERE : (int)simulation.population.houses[(size_t)house];
	}

	uint32_t starts_at(const Behaviour::meeting& plan) { return (uint32_t)plan.day_arranged * 1440 + plan.starts; }
}

TEST("together: nobody who keeps to a ban on mixing meets up with friends")
{
	auto arranged = [](const std::vector<measure>& measures, double compliance)
	{
		scenario town = sociable_town();
		town.government.compliance = compliance;
		Simulation simulation(under(town, measures, 701));
		std::set<uint32_t> seen;
		size_t should_not_have = 0;
		for (int minute = 0; minute < 5 * 1440; minute++)
		{
			simulation.step();
			for (const auto& [id, plan] : simulation.behaviour.meet_ups())
			{
				seen.insert(id);
				for (uint32_t who : plan.who) should_not_have += simulation.behaviour.may_meet(who) ? 0 : 1;
			}
		}
		CHECK_EQUAL(should_not_have, 0u);
		return seen.size();
	};
	size_t usual = arranged({}, 1), ignored = arranged({ measure::NO_MIXING }, 0);
	std::cout << "    " << usual << " meet-ups usually, " << ignored << " when a ban is ignored\n";
	CHECK(usual > 50);
	CHECK(ignored > 50);
	CHECK_EQUAL(arranged({ measure::NO_MIXING }, 1), 0u);
	CHECK_EQUAL(arranged({ measure::STAY_AT_HOME }, 1), 0u);
	CHECK(arranged({ measure::NO_MIXING }, 0.5) > 5);
}

TEST("together: what friends had arranged is off as soon as it is banned, or its place is ordered shut")
{
	// Both orders come at midnight at the start of the fourth day, when there are evenings arranged for days to come.
	//In the towns of the last two seeds somebody on nights has suggested one, and is at work when the order comes.
	//Which seeds do that depends on the random streams of the compiler, so several are tried.
	for (measure order : { measure::NO_MIXING, measure::SHUT_HOSPITALITY })
	for (unsigned int seed : { 702, 703, 709 })
	{
		scenario town = sociable_town();
		town.government.compliance = 1;
		Simulation simulation(under(town, { order }, seed, 3));
		auto off = [&](const Behaviour::meeting& plan)
		{
			return order == measure::NO_MIXING || shut_by(simulation.places.at((size_t)plan.where).type) == measure::SHUT_HOSPITALITY;
		};
		//What has yet to begin. One that began the evening before is kept until it is over, and may be over at midnight
		//itself, when there is nothing left to call off.
		auto how_many = [&]
		{
			size_t count = 0;
			for (const auto& [id, plan] : simulation.behaviour.meet_ups()) count += off(plan) && starts_at(plan) > 3 * 1440 + 5 ? 1 : 0;
			return count;
		};
		for (int minute = 0; minute < 3 * 1440; minute++) simulation.step();
		size_t before = how_many();
		for (int minute = 0; minute < 5; minute++) simulation.step();
		std::cout << "    " << before << " arranged the evening before\n";
		CHECK(before > 3);
		CHECK_EQUAL(how_many(), 0u);
	}
}

TEST("together: people sent home from work are free to meet in the day")
{
	auto in_working_hours = [](const std::vector<measure>& measures)
	{
		scenario town = sociable_town();
		town.government.key_workers = 0;
		Simulation simulation(under(town, measures, 703));
		std::set<std::pair<uint32_t, uint32_t>> met;
		for (uint32_t minute = 0; minute < 5 * 1440; minute++) // Monday to Friday
		{
			simulation.step();
			for (const auto& [id, plan] : simulation.behaviour.meet_ups())
			{
				for (uint32_t who : plan.who)
				{
					const person_plan& them = simulation.population.people[who];
					if (them.daily_place == NOWHERE || simulation.places.at((size_t)them.daily_place).type != B::GENERIC_WORK) continue;
					auto day = (CONSTANTS::DAY_OF_THE_WEEK)((starts_at(plan) / 1440) % 7);
					if (!them.rests_on(day) && between_times(plan.starts, them.shift_starts, them.shift_ends)) met.insert({ id, who });
				}
			}
		}
		return met.size();
	};
	size_t usual = in_working_hours({}), sent_home = in_working_hours({ measure::WORK_FROM_HOME });
	std::cout << "    " << usual << " places taken at meet-ups in their working hours usually, " << sent_home << " when sent home\n";
	CHECK_EQUAL(usual, 0u);
	CHECK(sent_home > 20);
}

TEST("together: a club that cannot meet does not stop its members making other plans")
{
	// The clubs that would have met at the pub, the cafe or the restaurant are off, so their time is free. Few enough
	// people are in one that it takes a town with little work in it to see it often.
	auto clashes = [](const std::vector<measure>& measures)
	{
		scenario town = town_from({ "fill house 0 0 24 14", "place supermarket 16 20 staff=9 capacity=300", "place cafe 17 16 staff=20 capacity=300",
			"place pub 18 17 staff=20 capacity=300", "place restaurant 15 16 staff=20 capacity=300", "place park 10 16", "place sports-ground 12 16" }, 1500);
		town.meet_ups = 1;
		Simulation simulation(under(town, measures, 704));
		std::set<std::pair<uint32_t, uint32_t>> met;
		for (uint32_t minute = 0; minute < 14 * 1440; minute++)
		{
			simulation.step();
			if (minute % 10 != 0) continue;
			for (const Behaviour::meeting& club : simulation.behaviour.meetings())
			{
				if (shut_by(simulation.places.at((size_t)club.where).type) != measure::SHUT_HOSPITALITY) continue;
				for (const auto& [id, plan] : simulation.behaviour.meet_ups())
				{
					if ((club.on_days & (1 << ((starts_at(plan) / 1440) % 7))) == 0) continue;
					if (plan.starts >= club.starts + club.lasts || club.starts >= plan.starts + plan.lasts) continue;
					for (uint32_t who : plan.who)
					{
						if (std::find(club.who.begin(), club.who.end(), who) != club.who.end()) met.insert({ id, who });
					}
				}
			}
		}
		return met.size();
	};
	size_t usual = clashes({}), shut = clashes({ measure::SHUT_HOSPITALITY });
	std::cout << "    " << usual << " clashes with a club usually, " << shut << " when it cannot meet\n";
	CHECK_EQUAL(usual, 0u);
	CHECK(shut > 0); // about fifteen, and fewer in a wet spell
}

TEST("together: a ban on mixing stops lifts between households, whoever in the car is keeping to it")
{
	struct seen { size_t friends = 0, family = 0, should_not_have = 0; };
	auto lifts = [](const std::vector<measure>& measures, double compliance)
	{
		scenario town = spread_out_town(500);
		town.government.compliance = compliance;
		Simulation simulation(under(town, measures, 705));
		seen what;
		for (int minute = 0; minute < 4 * 1440; minute++)
		{
			simulation.step();
			for (const Cars::car& car : simulation.cars.all())
			{
				const std::vector<Agent*>& aboard = simulation.places.at(car.place).inside;
				for (Agent* one : aboard)
				{
					bool strangers = std::any_of(aboard.begin(), aboard.end(),
						[&](Agent* other) { return home_of(simulation, one->number()) != home_of(simulation, other->number()); });
					what.should_not_have += strangers && !simulation.behaviour.may_meet(one->number()) ? 1 : 0;
				}
			}
		}
		what.friends = simulation.cars.friend_lifts();
		what.family = simulation.cars.family_lifts();
		return what;
	};
	seen usual = lifts({}, 1), half = lifts({ measure::NO_MIXING }, 0.5), banned = lifts({ measure::NO_MIXING }, 1);
	std::cout << "    lifts for friends: " << usual.friends << " usually, " << half.friends << " when half keep to a ban, " << banned.friends << " when all do\n"
		<< "    lifts in the family: " << usual.family << " usually, " << banned.family << " when all keep to a ban\n";
	CHECK(usual.friends > 50);
	CHECK(half.friends > 5);
	CHECK(half.friends < usual.friends);
	CHECK_EQUAL(half.should_not_have, 0u);
	CHECK_EQUAL(banned.friends, 0u);
	CHECK(banned.family > 50);
}

TEST("together: a ban on mixing does not stop a friend driving someone to hospital")
{
	// Nobody at home can or will take them, so it is a friend or the long walk.
	scenario_editor editor;
	editor.start(spread_out_town(500));
	std::ostringstream out;
	CHECK_EQUAL(run_command(editor, "place hospital 36 8 staff=20 capacity=400", out), "");
	scenario town = editor.town();
	change_scenario(town, "ages", "0,0,100,0,0");
	town.cars.owned = town.cars.drivers = 1;
	town.cars.family_lifts = 0;
	town.government.compliance = 1;
	Simulation simulation(under(town, { measure::NO_MIXING }, 708));
	auto on_the_way = [](const Agent& agent) { return agent.needs_care() && agent.ready_for_care(); };
	size_t taken_there = 0, for_anything_else = 0;
	for (int minute = 0; minute < 3 * 1440; minute++)
	{
		if (minute == 1440 + 600)
		{
			for (size_t i = 0; i < 150; i++)
			{
				simulation.agents[i]->set_infection_state(Agent::infection_state::INFECTED);
				simulation.agents[i]->set_recovery_time(1000000);
				simulation.agents[i]->set_needs_care(true);
				simulation.agents[i]->set_ready_for_care(true);
			}
		}
		simulation.step();
		for (const Cars::car& car : simulation.cars.all())
		{
			// whoever is aboard shares it with their own household, or is being taken to hospital by a friend
			for (Agent* one : simulation.places.at(car.place).inside)
			{
				bool a_friend_drives = car.taken_by != NOWHERE && home_of(simulation, one->number()) != home_of(simulation, (size_t)car.taken_by);
				if (a_friend_drives) (on_the_way(*one) ? taken_there : for_anything_else)++;
			}
		}
	}
	std::cout << "    " << simulation.cars.friend_lifts() << " people were driven to hospital by a friend\n";
	CHECK(simulation.cars.friend_lifts() > 1); // about a dozen
	CHECK(taken_there > 0);
	CHECK_EQUAL(for_anything_else, 0u);
}

TEST("together: nobody waits for their lift inside a place the government has shut")
{
	// Shut in the early evening, when it is full of people who will all need fetching.
	Simulation simulation(under(spread_out_town(500), {}, 706));
	size_t waited = 0, inside_it = 0;
	for (int day = 0; day < 4; day++)
	{
		for (int minute = 0; minute < 1440; minute++)
		{
			for (size_t i = 0; i < simulation.places.count(); i++)
			{
				if (simulation.places.at(i).type != B::PUB && simulation.places.at(i).type != B::CAFE && simulation.places.at(i).type != B::SUPERMARKET) continue;
				simulation.places.order_shut(i, minute >= 18 * 60);
			}
			simulation.step();
			if (minute < 18 * 60) continue;
			for (size_t i = 0; i < simulation.agents.size(); i++)
			{
				if (!simulation.cars.waiting(i)) continue;
				waited++;
				int inside = simulation.agents[i]->get_inside();
				inside_it += inside != NOWHERE && simulation.places.at((size_t)inside).ordered_shut ? 1 : 0;
			}
		}
	}
	std::cout << "    " << waited << " minutes spent waiting after they were shut\n";
	CHECK(waited > 50);
	CHECK_EQUAL(inside_it, 0u);
}

TEST("together: what is caught in a car is not put down to public transport")
{
	scenario town = spread_out_town(200);
	std::ostringstream out;
	scenario_editor editor;
	editor.start(town);
	for (std::string command : { "station 20 5 bus", "station 20 30 bus", "line A bus", "stop A 20 5", "stop A 20 30" }) run_command(editor, command, out);
	Simulation simulation(under(editor.town(), {}, 707));
	CHECK(!simulation.cars.all().empty());
	CHECK(!simulation.transport.vehicles().empty());
	for (const Cars::car& car : simulation.cars.all()) CHECK_EQUAL(kind_of(simulation.places, (int)car.place), CARS);
	for (size_t bus : simulation.transport.vehicles()) CHECK_EQUAL(kind_of(simulation.places, (int)bus), TRANSPORT);
	CHECK_EQUAL(kind_of(simulation.places, NOWHERE), OUTDOORS);
}
