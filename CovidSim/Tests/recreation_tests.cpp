#include "harness.h"

#include "Editor.h"
#include "EditorCommands.h"
#include "Scenario.h"
#include "Simulation.h"

#include <filesystem>
#include <sstream>

// Places that are open to the sky: parks, playgrounds, playing fields, nature reserves and people's own gardens.
// They need nobody to work in them, so they stay open when everything else shuts, and the air they share is the
// open air, which carries the disease far less readily than a room does.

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
}

TEST("open air: the editor knows the places that are open to the sky")
{
	for (const char* name : { "playground", "sports-ground", "nature-reserve" })
	{
		B type = B::HOUSE;
		CHECK(find_type(name, type));
		CHECK_EQUAL(type_name(type), std::string(name));
		uint32_t room = usual_capacity(type, building_size::MEDIUM);
		CHECK(room > 0);
		CHECK_EQUAL(usual_staff(type, room), 0u); // nobody has to work there, so it stays open when work stops
	}
}

TEST("open air: parks and playing fields are open to the sky, rooms are not")
{
	for (B type : { B::PARK, B::PLAYGROUND, B::SPORTS_GROUND, B::NATURE_RESERVE }) CHECK(open_to_the_sky(type));
	for (B type : { B::HOUSE, B::PUB, B::HOSPITAL, B::GENERIC_WORK, B::SHOP, B::PLACE_OF_WORSHIP })
	{
		CHECK(!open_to_the_sky(type));
	}
}

TEST("open air: a house can be given a garden")
{
	scenario town = town_from({ "place house 0 0 garden", "place house 1 0" }, 10);
	CHECK_EQUAL(town.buildings.size(), 2u);
	CHECK(town.buildings[0].garden);
	CHECK(!town.buildings[1].garden);

	// a script of the town says so, and reading the script back gives the same town
	std::string script = write_script(town);
	CHECK(script.find("garden") != std::string::npos);
	std::ostringstream out;
	std::istringstream lines(script);
	scenario_editor again;
	again.start(scenario());
	for (std::string line; std::getline(lines, line);)
	{
		if (!line.empty()) run_command(again, line, out);
	}
	CHECK_EQUAL(again.town().buildings[0].garden, true);
	CHECK_EQUAL(again.town().buildings[1].garden, false);
}

TEST("open air: a saved town remembers which houses have gardens")
{
	scenario town = town_from({ "place house 0 0 garden", "place house 1 0", "place house 2 0 garden" }, 10);
	std::string path = harness::temp_file("covidsim_gardens.cvsn");
	std::string problem = save_scenario(town, path);
	CHECK_EQUAL(problem, std::string());
	scenario read;
	problem = load_scenario(read, path);
	CHECK_EQUAL(problem, std::string());
	std::filesystem::remove(path);
	CHECK_EQUAL(read.buildings.size(), 3u);
	if (read.buildings.size() != 3) return; // nothing to look at, and the checks above say why
	CHECK(read.buildings[0].garden);
	CHECK(!read.buildings[1].garden);
	CHECK(read.buildings[2].garden);
}

TEST("open air: how catching the open air is can be set and saved")
{
	scenario town = town_from({ "fill house 0 0 4 0", "place park 5 0" }, 10);
	CHECK(town.disease.outdoor_multiplier < town.disease.indoor_multiplier); // the open air is the safer place
	CHECK(change_scenario(town, "disease.outdoor_multiplier", "0.2").empty());
	CHECK(town.disease.outdoor_multiplier == 0.2);

	std::string path = harness::temp_file("covidsim_openair.cvsn");
	CHECK_EQUAL(save_scenario(town, path), std::string());
	scenario read;
	CHECK_EQUAL(load_scenario(read, path), std::string());
	std::filesystem::remove(path);
	CHECK(read.disease.outdoor_multiplier == 0.2);
}

TEST("open air: the same crowd catches it far less in a park than in a hall")
{
	// The one thing that differs between the two runs is which place the crowd is standing in.
	auto caught_in = [](B type)
	{
		scenario town = town_from({ "fill house 0 0 9 9", "place park 15 15 capacity=200",
			"place place-of-worship 17 17 capacity=200" }, 60);
		change_scenario(town, "ages", "0,0,100,0,0");
		simulation_options options;
		options.seed = 11;
		options.town = town;
		options.town.disease.infection_chance = 0.1; // a catching disease, so an hour is enough to tell the two apart
		Simulation simulation(options);
		size_t venue = find_place(simulation, type);
		for (auto& agent : simulation.agents)
		{
			simulation.places.leave(*agent);
			simulation.places.enter(venue, *agent, false);
		}
		std::vector<std::shared_ptr<Agent>> ill(simulation.agents.begin(), simulation.agents.begin() + 10);
		simulation.infection->start_them_off(ill);
		for (int minute = 0; minute < 60; minute++) simulation.infection->run_infection(Infection::infection_type::INDOORS);
		return simulation.infection->num_latent();
	};
	unsigned int in_a_hall = caught_in(B::PLACE_OF_WORSHIP);
	unsigned int in_the_park = caught_in(B::PARK);
	std::cout << "    an hour in the hall gave " << in_a_hall << " new cases, in the park " << in_the_park << "\n";
	CHECK(in_a_hall > 5);
	CHECK(in_the_park * 3 < in_a_hall);
}

TEST("open air: a playground is for children, and grown-ups go elsewhere")
{
	scenario town = town_from({ "fill house 0 0 9 9", "place playground 15 15", "place sports-ground 17 17" }, 300);
	change_scenario(town, "ages", "20,25,30,15,10");
	simulation_options options;
	options.seed = 41;
	options.town = town;
	Simulation simulation(options);

	size_t children_in_the_playground = 0, grown_ups_in_the_playground = 0, on_the_sports_ground = 0;
	for (int minute = 0; minute < 7 * 1440; minute++)
	{
		simulation.step();
		for (size_t i = 0; i < simulation.agents.size(); i++)
		{
			int inside = simulation.agents[i]->get_inside();
			if (inside == NOWHERE) continue;
			B type = simulation.places.at((size_t)inside).type;
			bool child = simulation.population.people[i].age < 14;
			if (type == B::PLAYGROUND) (child ? children_in_the_playground : grown_ups_in_the_playground)++;
			if (type == B::SPORTS_GROUND) on_the_sports_ground++;
		}
	}
	std::cout << "    minutes in the playground: " << children_in_the_playground << " by children, "
		<< grown_ups_in_the_playground << " by grown-ups; " << on_the_sports_ground << " on the sports ground\n";
	CHECK(children_in_the_playground > 1000);
	CHECK(on_the_sports_ground > 1000);
	// Grown-ups are in the playground too. The model has nobody taking a child anywhere, so they stand in for the
	// parents who do, and the swings should still be mostly children.
	CHECK(children_in_the_playground > 2 * grown_ups_in_the_playground);
}

TEST("open air: people with a garden of their own go to the park less")
{
	// The two towns are the same but for the gardens, so the difference is the gardens.
	auto park_visits = [](bool gardens)
	{
		scenario town = town_from({ gardens ? "fill house 0 0 9 9 garden" : "fill house 0 0 9 9",
			"place park 15 15" }, 300);
		change_scenario(town, "ages", "0,0,100,0,0");
		simulation_options options;
		options.seed = 42;
		options.town = town;
		Simulation simulation(options);
		size_t visits = 0;
		int park = (int)find_place(simulation, B::PARK);
		std::vector<bool> there(simulation.agents.size(), false);
		for (int minute = 0; minute < 7 * 1440; minute++)
		{
			simulation.step();
			for (size_t i = 0; i < simulation.agents.size(); i++)
			{
				bool now = simulation.agents[i]->get_inside() == park;
				if (now && !there[i]) visits++;
				there[i] = now;
			}
		}
		return visits;
	};
	size_t from_flats = park_visits(false);
	size_t from_houses_with_gardens = park_visits(true);
	std::cout << "    park visits in the week: " << from_flats << " without gardens, "
		<< from_houses_with_gardens << " with them\n";
	CHECK(from_flats > 100);
	CHECK(from_houses_with_gardens * 4 < from_flats * 3); // a garden keeps a fair few at home
}
