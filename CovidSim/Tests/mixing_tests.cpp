#include "harness.h"

#include "Editor.h"
#include "EditorCommands.h"
#include "Scenario.h"
#include "Simulation.h"

#include <sstream>

// The air a person breathes indoors is the air of the few people around them, not of the whole building. What a
// building could hold says nothing about how catching it is; how many are there, and how closely they mix, do.

using B = building_type;

namespace
{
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
		return town;
	}

	size_t find_place(const Simulation& simulation, B type)
	{
		for (size_t i = 0; i < simulation.places.count(); i++)
		{
			if (!simulation.places.at(i).station && simulation.places.at(i).type == type) return i;
		}
		std::cout << "    the test's own town has no " << type_name(type) << "\n";
		return 0;
	}

	// Shuts everyone in one place with a few infectious among them, and counts who catches it.
	unsigned int caught_in(B type, const std::string& place_command, uint32_t people, size_t infectious, int minutes)
	{
		scenario town = town_from({ "fill house 0 0 19 19", place_command }, people);
		change_scenario(town, "ages", "0,0,100,0,0");
		simulation_options options;
		options.seed = 71;
		options.town = town;
		options.town.disease.infection_chance = 0.0004; // gentle enough that the counts measure a rate, not a ceiling
		Simulation simulation(options);
		size_t venue = find_place(simulation, type);
		for (auto& agent : simulation.agents)
		{
			simulation.places.leave(*agent);
			simulation.places.enter(venue, *agent, false);
		}
		std::vector<std::shared_ptr<Agent>> ill(simulation.agents.begin(), simulation.agents.begin() + (long)infectious);
		simulation.infection->start_them_off(ill);
		for (int minute = 0; minute < minutes; minute++)
		{
			simulation.infection->run_infection(Infection::infection_type::INDOORS);
		}
		return simulation.infection->num_latent();
	}
}

TEST("mixing: the same crowd is safer in a bigger hall")
{
	// The same crowd, the same disease, the same hour: only the size of the hall around them differs. A bigger
	// room holds more air to breathe the virus into, so the risk from the shared air falls, while the risk from
	// the people close enough to talk to does not change at all.
	unsigned int in_a_small_hall = caught_in(B::PLACE_OF_WORSHIP, "place place-of-worship 25 25 capacity=100 staff=0", 50, 5, 120);
	unsigned int in_a_big_hall = caught_in(B::PLACE_OF_WORSHIP, "place place-of-worship 25 25 capacity=1000 staff=0", 50, 5, 120);
	std::cout << "    two hours with five infectious: " << in_a_small_hall << " caught it in the small hall, "
		<< in_a_big_hall << " in the big one\n";
	CHECK(in_a_small_hall > 0);
	CHECK(in_a_big_hall < in_a_small_hall);
	CHECK(in_a_big_hall > 0); // but never nothing, because people still stand together in it
}

TEST("mixing: one infectious person passes it on at a rate the place sets, not the size of the crowd")
{
	// Someone infectious mixes with the few people around them, so a bigger crowd in the same school does not mean
	// proportionally more cases, as dividing by the building would have it.
	unsigned int among_fifty = caught_in(B::PRIMARY_SCHOOL, "place primary-school 25 25 capacity=1000 staff=0", 50, 1, 5 * 6 * 60);
	unsigned int among_three_hundred = caught_in(B::PRIMARY_SCHOOL, "place primary-school 25 25 capacity=1000 staff=0", 300, 1, 5 * 6 * 60);
	std::cout << "    one infectious pupil in a school week gave it to " << among_fifty << " of fifty, "
		<< among_three_hundred << " of three hundred\n";
	CHECK(among_fifty > 0);
	CHECK(among_three_hundred < 3 * among_fifty); // not six times as many, as the crowd is six times the size
}

TEST("mixing: a crowded pub is more catching than a supermarket")
{
	// The same crowd and the same hour in each, so what differs is how closely people mix in the two.
	unsigned int in_the_pub = caught_in(B::PUB, "place pub 25 25 capacity=100 staff=0", 40, 2, 60);
	unsigned int in_the_supermarket = caught_in(B::SUPERMARKET, "place supermarket 25 25 capacity=100 staff=0", 40, 2, 60);
	std::cout << "    an hour in the pub gave " << in_the_pub << " cases, in the supermarket "
		<< in_the_supermarket << "\n";
	CHECK(in_the_pub > in_the_supermarket);
}
