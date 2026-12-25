#include <map>
#include <sstream>

#include "harness.h"

#include "Editor.h"
#include "EditorCommands.h"
#include "Simulation.h"

using harness::temp_file;
using harness::Results;
using harness::run_program;

namespace
{
	using B = building_type;

	scenario build(const std::vector<std::string>& commands, uint32_t people)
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

	// A town with a hospital, where the disease runs its course in days rather than weeks.
	scenario quick_illness(uint32_t people = 400, const std::string& hospital = "place hospital 20 20 staff=40 capacity=400")
	{
		scenario town = build({ "fill house 0 0 9 9 large", hospital }, people);
		town.disease.latent_min = 60;
		town.disease.latent_max = 120;
		town.disease.infectious_mean = 1440;
		town.disease.infectious_sd = 120;
		town.disease.immunity_time = 100 * 1440;
		return town;
	}

	// Everyone catches it at once, so that outcomes can be counted without waiting for an outbreak to spread.
	void make_everyone_ill(Simulation& simulation)
	{
		simulation.infection->start_them_off(simulation.agents);
	}

	// The patients in hospital, not counting the people working there.
	size_t in_hospital(const Simulation& simulation)
	{
		size_t patients = 0;
		for (size_t place = 0; place < simulation.places.count(); place++)
		{
			for (Agent* agent : simulation.places.at(place).inside) patients += agent->in_hospital() ? 1 : 0;
		}
		return patients;
	}
}

TEST("health: nobody dies of a disease that does not kill")
{
	simulation_options options;
	options.seed = 50;
	options.town = quick_illness();
	CHECK_EQUAL(change_scenario(options.town, "disease.death_chance", "0,0,0,0,0"), "");
	Simulation simulation(options);
	make_everyone_ill(simulation);
	for (int minute = 0; minute < 20 * 1440; minute++) simulation.step();
	CHECK_EQUAL(simulation.infection->num_dead(), 0u);
	CHECK_EQUAL(simulation.infection->num_recovered(), 400u);
}

TEST("health: older people are far more likely to die of it")
{
	auto deaths_among = [](const std::string& ages)
	{
		simulation_options options;
		options.seed = 51;
		options.town = quick_illness(600);
		CHECK_EQUAL(change_scenario(options.town, "ages", ages), "");
		Simulation simulation(options);
		make_everyone_ill(simulation);
		for (int minute = 0; minute < 20 * 1440; minute++) simulation.step();
		return simulation.infection->num_dead();
	};
	unsigned int young = deaths_among("0,0,100,0,0");  // all aged 18 to 49
	unsigned int old = deaths_among("0,0,0,0,100");    // all aged 65 and over
	std::cout << "    of 600 who caught it: " << young << " deaths among the young, " << old << " among the old\n";
	CHECK(old > young * 5);
	CHECK(old < 600u);
}

TEST("health: the dead stay where they are and give it to nobody")
{
	simulation_options options;
	options.seed = 52;
	options.town = quick_illness(100);
	CHECK_EQUAL(change_scenario(options.town, "disease.death_chance", "1,1,1,1,1"), ""); // everyone who catches it dies
	Simulation simulation(options);
	make_everyone_ill(simulation);
	for (int minute = 0; minute < 10 * 1440; minute++) simulation.step();
	CHECK_EQUAL(simulation.infection->num_dead(), 100u);
	CHECK_EQUAL(simulation.infection->num_infected(), 0u);
	CHECK_EQUAL(in_hospital(simulation), 0u); // the hospital does not keep them

	// They do not wander about either.
	std::vector<std::pair<unsigned int, unsigned int>> resting;
	for (auto& agent : simulation.agents) resting.push_back(agent->get_location());
	for (int minute = 0; minute < 120; minute++) simulation.step();
	size_t moved = 0;
	for (size_t i = 0; i < simulation.agents.size(); i++) moved += simulation.agents[i]->get_location() == resting[i] ? 0 : 1;
	CHECK_EQUAL(moved, 0u);
}

TEST("health: those who need it are taken into hospital")
{
	simulation_options options;
	options.seed = 53;
	options.town = quick_illness();
	CHECK_EQUAL(change_scenario(options.town, "disease.hospital_chance", "1,1,1,1,1"), ""); // everyone who catches it needs a bed
	Simulation simulation(options);
	make_everyone_ill(simulation);

	size_t most_at_once = 0;
	for (int minute = 0; minute < 10 * 1440; minute++)
	{
		simulation.step();
		most_at_once = std::max(most_at_once, in_hospital(simulation));
	}
	std::cout << "    " << most_at_once << " of 400 were in hospital at once\n";
	CHECK(most_at_once > 100);
	CHECK_EQUAL(in_hospital(simulation), 0u); // and all of them have left again by the end
}

TEST("health: with no beds to be had, more of the sick die")
{
	auto deaths_with = [](const std::string& hospital)
	{
		simulation_options options;
		options.seed = 54;
		options.town = quick_illness(400, hospital);
		CHECK_EQUAL(change_scenario(options.town, "disease.hospital_chance", "1,1,1,1,1"), "");
		CHECK_EQUAL(change_scenario(options.town, "disease.death_chance", "0.2,0.2,0.2,0.2,0.2"), "");
		Simulation simulation(options);
		make_everyone_ill(simulation);
		for (int minute = 0; minute < 20 * 1440; minute++) simulation.step();
		return simulation.infection->num_dead();
	};
	unsigned int with_beds = deaths_with("place hospital 20 20 staff=40 capacity=400");
	unsigned int without = deaths_with("place hospital 20 20 staff=4 capacity=5"); // five beds for four hundred people
	std::cout << "    " << with_beds << " died with beds for everyone, " << without << " with five beds\n";
	CHECK(without > with_beds);
}

TEST("health: a hospital patient does not go to work")
{
	scenario town = build({ "fill house 0 0 9 9 large", "place hospital 20 20 staff=40 capacity=400",
		"place work 25 25 staff=200 capacity=200" }, 300);
	town.disease.latent_min = 60;
	town.disease.latent_max = 120;
	town.disease.infectious_mean = 4320;
	town.disease.infectious_sd = 120;
	change_scenario(town, "ages", "0,0,100,0,0");
	change_scenario(town, "disease.hospital_chance", "1,1,1,1,1");
	change_scenario(town, "disease.death_chance", "0,0,0,0,0");
	simulation_options options;
	options.seed = 55;
	options.town = town;
	Simulation simulation(options);
	make_everyone_ill(simulation);

	size_t patients_at_work = 0;
	for (int minute = 0; minute < 3 * 1440; minute++)
	{
		simulation.step();
		for (size_t place = 0; place < simulation.places.count(); place++)
		{
			if (simulation.places.at(place).vehicle || simulation.places.at(place).station) continue;
			if (simulation.places.at(place).type != B::GENERIC_WORK) continue;
			for (Agent* agent : simulation.places.at(place).inside)
			{
				if (agent->in_hospital()) patients_at_work++;
			}
		}
	}
	CHECK_EQUAL(patients_at_work, 0u);
	CHECK(in_hospital(simulation) > 50);
}

TEST("health: everyone is counted, alive or dead")
{
	simulation_options options;
	options.seed = 56;
	options.town = quick_illness(200);
	Simulation simulation(options);
	make_everyone_ill(simulation);
	size_t wrong = 0;
	for (int minute = 0; minute < 15 * 1440; minute++)
	{
		simulation.step();
		if (minute % 89 != 0) continue;
		unsigned int all = simulation.infection->num_sucept() + simulation.infection->num_latent()
			+ simulation.infection->num_infected() + simulation.infection->num_recovered() + simulation.infection->num_dead();
		if (all != 200) wrong++;
	}
	CHECK_EQUAL(wrong, 0u);
}

TEST("health: a ward spreads it less than a room full of the same people would")
{
	// Two crowds of the same size with the same number of infectious among them, for the same hour: one in a
	// hospital, one in a hall. The hospital should be the safer of the two, because it is wards of a few beds
	// rather than one room, and because someone in a bed is kept apart from the others.
	auto caught_in = [](const std::string& place_command, B type)
	{
		scenario town = build({ "fill house 0 0 9 9", place_command }, 60);
		change_scenario(town, "ages", "0,0,100,0,0");
		simulation_options options;
		options.seed = 64;
		options.town = town;
		options.town.disease.infection_chance = 0.0004;
		Simulation simulation(options);
		size_t where = 0;
		for (size_t i = 0; i < simulation.places.count(); i++)
		{
			if (!simulation.places.at(i).station && simulation.places.at(i).type == type) { where = i; break; }
		}
		for (auto& agent : simulation.agents)
		{
			simulation.places.leave(*agent);
			simulation.places.enter(where, *agent, false);
		}
		std::vector<std::shared_ptr<Agent>> ill(simulation.agents.begin(), simulation.agents.begin() + 6);
		simulation.infection->start_them_off(ill);
		for (int minute = 0; minute < 120; minute++) simulation.infection->run_infection(Infection::infection_type::INDOORS);
		return simulation.infection->num_latent();
	};
	unsigned int in_a_hall = caught_in("place place-of-worship 25 25 capacity=100 staff=0", B::PLACE_OF_WORSHIP);
	unsigned int on_a_ward = caught_in("place hospital 25 25 capacity=100 staff=0", B::HOSPITAL);
	std::cout << "    two hours with six infectious: " << in_a_hall << " caught it in the hall, "
		<< on_a_ward << " on the ward\n";
	CHECK(in_a_hall > 0);
	CHECK(on_a_ward < in_a_hall);
}

TEST("health: the run writes down admissions and deaths")
{
	std::string path = temp_file("covidsim_health.cvsn");
	scenario town = quick_illness(200);
	CHECK_EQUAL(save_scenario(town, path), "");
	Results run = run_program("health", "--seed 1 --scenario \"" + path + "\" --days 6");
	CHECK_EQUAL(run.count("hospital"), 1u);
	CHECK_EQUAL(run.count("dead"), 1u);
	CHECK_EQUAL(run["dead"].size(), 6u * 1440u);
	std::filesystem::remove(path);
}
