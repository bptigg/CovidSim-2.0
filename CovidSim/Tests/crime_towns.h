#pragma once

// The towns that the tests of crime and of the police are tried in.

#include <algorithm>
#include <memory>
#include <optional>
#include <sstream>

#include "harness.h"

#include "Crime.h"
#include "Editor.h"
#include "EditorCommands.h"
#include "Scenario.h"
#include "Simulation.h"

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
