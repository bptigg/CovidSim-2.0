#include <cstdlib>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "harness.h"

#include "Agent.h"
#include "Constants.h"
#include "Enviroment.h"
#include "Infection.h"
#include "Movement.h"
#include "Random.h"
#include "Editor.h"
#include "EditorCommands.h"
#include "Scenario.h"
#include "Simulation.h"
#include "clock.h"

using harness::temp_file;
using harness::Results;
using harness::run_program;

namespace
{
	using Agents = std::vector<std::shared_ptr<Agent>>;
	using State = Agent::infection_state;

	// The default disease, but anyone in range always catches it.
	disease_profile certain() { disease_profile disease; disease.infection_chance = 1; return disease; }

	// A small still world: nobody moves unless a test moves them.
	struct World
	{
		Agents agents;
		std::shared_ptr<Enviroment> enviroment;
		std::shared_ptr<Infection> infection;

		World(const std::vector<std::pair<int, int>>& places, unsigned int infected)
		{
			for (auto& place : places)
			{
				agents.push_back(std::make_shared<Agent>());
				agents.back()->set_location(place);
			}
			auto bt = std::make_shared<Matrix<double>>(5, 5, 0.2);
			auto tm = std::make_shared<Matrix<double>>(4, 4, 0.25);
			auto wm = std::make_shared<Matrix<double>>(4, 4, 0.25);
			enviroment = std::make_shared<Enviroment>(20, (unsigned int)places.size(), CONSTANTS::DAY_OF_THE_WEEK::MONDAY,
				std::make_unique<world_clock>(), std::make_unique<weather>(bt, tm, wm));
			enviroment->initilise_agent_location(agents);

			infection = std::make_shared<Infection>(enviroment, infected);
			infection->set_square_size(3); //a square of this world is a few paces across, so two on one are together
			Agents first;
			for (unsigned int i = 0; i < infected; i++) first.push_back(agents[i]);
			infection->start_them_off(first);
			for (unsigned int i = 0; i < infected; i++)
			{
				agents[i]->set_recovery_time(1000000); //ill for as long as the test needs
				agents[i]->set_gives_off(1.0);         //and gives off an ordinary amount, not a drawn one
			}
		}

		void step(int times = 1)
		{
			for (int i = 0; i < times; i++) infection->run_infection(Infection::infection_type::OUTDOORS);
		}
	};
}

TEST("random: a chance comes off when the luck of the draw is below it, and takes one draw whatever it is")
{
	for (unsigned int seed = 1; seed <= 200; seed++)
	{
		double chance = (seed % 21) / 20.0;
		rng::set_seed(seed);
		bool came_off = rng::Chance(chance);
		unsigned int next = rng::Random_number(0, 1000000);
		rng::set_seed(seed);
		double luck = rng::Luck();
		CHECK(luck >= 0 && luck < 1);
		CHECK_EQUAL(luck < chance, came_off);
		CHECK_EQUAL(rng::Random_number(0, 1000000), next);
		rng::set_seed(seed);
		CHECK_EQUAL(rng::Chance(0), false);
		CHECK_EQUAL(rng::Random_number(0, 1000000), next);
	}
}

TEST("someone next to an infected person catches it")
{
	World world({ {5, 5}, {6, 5} }, 1);
	world.infection->set_disease(certain());
	world.step(1);
	CHECK(world.agents[1]->get_infection_state() == State::LATENT);
}

TEST("someone outside the infection radius does not catch it")
{
	World world({ {5, 5}, {7, 7} }, 1);
	world.infection->set_disease(certain());
	world.step(300);
	CHECK(world.agents[1]->get_infection_state() == State::SUCEPTIBLE);
}

TEST("outdoors, a breath reaches the same ground however the town is cut into squares")
{
	// With people anywhere on their squares, the number within reach of someone is how thickly they stand times the
	// area of a circle, pi r squared. The squares looked at, times the chance charged on each, has to come to that.
	for (double radius : { 0.5, 1.0, 2.0, 3.0, 7.5 })
	{
		for (uint32_t metres : { 1u, 2u, 3u, 5u, 10u, 50u, 80u, 1000u })
		{
			outdoor_reach reach = reach_outdoors(radius, metres);
			double squares = (2.0 * reach.squares + 1) * (2.0 * reach.squares + 1);
			double ground = squares * reach.share * metres * metres;
			double circle = 3.14159265 * radius * radius;
			if (std::abs(ground / circle - 1) > 1e-6)
			{
				std::cout << "    a radius of " << radius << " m on squares of " << metres << " m is charged as "
					<< ground / circle << " times the ground it covers\n";
			}
			CHECK(std::abs(ground / circle - 1) < 1e-6);
			CHECK(reach.share <= 1);
		}
	}
	CHECK_EQUAL(reach_outdoors(0, 80).share, 0.0);
}

TEST("outdoors, as many people catch it as are within reach, in the middle of town or at its edge")
{
	// The same thing through the model itself: 1,000 people on every square around one infectious person.
	for (int middle : { 10, 0 })
	{
		std::vector<std::pair<int, int>> crowd{ { middle, middle } };
		for (int x = std::max(0, middle - 1); x <= middle + 1; x++)
			for (int y = std::max(0, middle - 1); y <= middle + 1; y++)
				crowd.insert(crowd.end(), 1000, { x, y });
		World world(crowd, 1);
		disease_profile disease = certain();
		disease.outdoor_multiplier = 1;
		disease.outside_the_home = 50; // a square of 80 m has 0.00196 of itself within 2 m, so about 98 catch it
		world.infection->set_disease(disease);
		world.infection->set_square_size(80);
		world.step(1);
		unsigned int caught = world.infection->num_latent();
		std::cout << "    " << caught << " caught it, where 98 are expected\n";
		CHECK(caught > 98 - 60); // luck moves it by about nine
		CHECK(caught < 98 + 60);
	}
}

TEST("someone exposed to several infected people is counted once")
{
	std::vector<std::pair<int, int>> crowd(41, { 5, 5 });
	World world(crowd, 40);
	world.infection->set_disease(certain());
	world.step(2);
	CHECK_EQUAL(world.infection->num_latent(), 1u);
	CHECK_EQUAL(world.infection->num_sucept(), 0u);
}

TEST("the infectious period does not have the latent period taken off it")
{
	World world({ {5, 5}, {5, 5} }, 1);
	world.infection->set_disease(certain());
	while (world.agents[1]->get_infection_state() == State::SUCEPTIBLE) world.step();
	world.agents[1]->set_latent_time(30);
	world.agents[1]->set_recovery_time(100);
	int latent = 0, infectious = 0;
	for (int i = 0; i < 1000; i++)
	{
		world.step();
		if (world.agents[1]->get_infection_state() == State::LATENT) latent++;
		if (world.agents[1]->get_infection_state() == State::INFECTED) infectious++;
	}
	CHECK_EQUAL(latent, 29);
	CHECK_EQUAL(infectious, 100);
}

TEST("some recovered people become susceptible again once immunity wears off")
{
	std::vector<std::pair<int, int>> crowd(200, { 5, 5 });
	World world(crowd, 200);
	for (auto& agent : world.agents) agent->set_recovery_time(1);
	world.step(disease_profile().immunity_time - 10);
	CHECK_EQUAL(world.infection->num_recovered(), 200u);
	world.step(20);
	// 40% of 200 is 80; the range is about five standard deviations either way.
	CHECK(world.infection->num_sucept() > 45);
	CHECK(world.infection->num_sucept() < 115);
	unsigned int after = world.infection->num_sucept();
	world.step(disease_profile().immunity_time);
	CHECK_EQUAL(world.infection->num_sucept(), after);
}

TEST("someone infected a second time goes through the whole illness again")
{
	World world({ {5, 5}, {5, 5} }, 1);
	world.infection->set_disease(certain());
	auto& agent = world.agents[1];
	// As if they had already been ill once and lost their immunity.
	agent->set_infected_time(20000);
	agent->set_recovered_time(20160);
	while (agent->get_infection_state() == State::SUCEPTIBLE) world.step();
	agent->set_latent_time(30);
	agent->set_recovery_time(100);
	world.step(30);
	CHECK(agent->get_infection_state() == State::INFECTED);
	world.step(100);
	CHECK(agent->get_infection_state() == State::REMOVED);
	CHECK_EQUAL(agent->get_recoverd_time(), 0u);
}

TEST("a day is 1,440 minutes long")
{
	world_clock clock;
	clock.set_up_clock(CONSTANTS::DAY_OF_THE_WEEK::MONDAY);
	int minutes = 0;
	bool new_day = false;
	while (!new_day) { new_day = clock.update_clock(); minutes++; }
	CHECK_EQUAL(minutes, 1440);
	CHECK(clock.day == CONSTANTS::DAY_OF_THE_WEEK::TUESDAY);
	CHECK_EQUAL(clock.day_count, 0);
}

TEST("random draws made close together are not all the same")
{
	std::vector<unsigned int> draws;
	for (int i = 0; i < 20; i++) draws.push_back(rng::Random_number(0, 1000));
	bool all_same = true;
	for (auto draw : draws) if (draw != draws[0]) all_same = false;
	CHECK(!all_same);
}

TEST("agents are numbered in the order they are made, not by memory address")
{
	Agent first, second;
	CHECK_EQUAL(std::stoul(second.agent_id), std::stoul(first.agent_id) + 1);
	CHECK(first.agent_id.find('x') == std::string::npos);
}

TEST("people keep their place and health when the town they were in is gone")
{
	std::shared_ptr<Agent> agent;
	{
		World world({ {3, 4}, {3, 4} }, 1);
		agent = world.agents[0];
		world.enviroment->edit_agent_location({ 7, 8 }, *agent);
	}
	CHECK(agent->get_location() == std::make_pair(7u, 8u));
	CHECK(agent->get_infection_state() == State::INFECTED);
}

TEST("people wander in every direction equally often, one square at a time")
{
	rng::set_seed(1);
	World world({ {10, 10} }, 0);
	Routes routes;
	Movement movement(20, world.enviroment, routes);
	std::map<std::pair<int, int>, int> steps;
	const int total = 40000;
	for (int i = 0; i < total; i++)
	{
		world.enviroment->edit_agent_location({ 10, 10 }, *world.agents[0]);
		movement.update_agent(world.agents[0]);
		auto [x, y] = world.agents[0]->get_location();
		steps[{ (int)x - 10, (int)y - 10 }]++;
	}
	CHECK_EQUAL(steps.size(), 4u);
	// 10,000 each way is expected; 400 is more than four standard deviations.
	for (auto step : { std::pair{1, 0}, std::pair{-1, 0}, std::pair{0, 1}, std::pair{0, -1} })
		CHECK(std::abs(steps[step] - total / 4) < 400);
}

TEST("nobody walks off the edge of the town")
{
	World world({ {0, 0}, {19, 19} }, 0);
	Routes routes;
	Movement movement(20, world.enviroment, routes);
	bool outside = false;
	for (int i = 0; i < 20000; i++)
		for (auto& agent : world.agents)
		{
			movement.update_agent(agent);
			auto [x, y] = agent->get_location();
			if (x > 19 || y > 19) outside = true;
		}
	CHECK(!outside);
}

TEST("the disease is as catching as the households it was fitted to")
{
	// How catching the disease is, is fitted to this one measured figure: of the people living with a case, about
	// three in ten catch it. Tools/calibrate.cpp does the fitting over thousands of households; this checks that
	// the figure in the scenario still gives the right answer, over as many households as a test can afford.
	scenario_editor editor;
	editor.start(scenario());
	std::ostringstream out;
	run_command(editor, "set grid_size 22", out);
	run_command(editor, "fill house 0 0 19 19", out);
	simulation_options options;
	options.seed = 90;
	options.town = editor.town();
	options.town.people = 400 * 4;
	options.town.behaviour = behaviour_model::TIMETABLE; // nobody goes anywhere, so the house is the only risk
	options.town.disease.immunity_time = 1000 * 1440;
	Simulation simulation(options);

	std::vector<std::shared_ptr<Agent>> first_cases;
	std::vector<bool> has_a_case(simulation.places.count(), false);
	for (size_t i = 0; i < simulation.agents.size(); i++)
	{
		int house = simulation.population.people[i].house;
		if (house < 0 || has_a_case[(size_t)house]) continue;
		has_a_case[(size_t)house] = true;
		first_cases.push_back(simulation.agents[i]);
	}
	simulation.infection->start_them_off(first_cases);
	for (int minute = 0; minute < 20 * 1440; minute++) simulation.step();

	size_t others = 0, caught = 0;
	std::vector<bool> brought_it(simulation.agents.size(), false);
	for (auto& agent : first_cases) brought_it[agent->number()] = true;
	for (size_t i = 0; i < simulation.agents.size(); i++)
	{
		if (simulation.population.people[i].house < 0 || brought_it[i]) continue;
		others++;
		caught += simulation.agents[i]->get_infection_state() != Agent::infection_state::SUCEPTIBLE ? 1 : 0;
	}
	double attack_rate = others == 0 ? 0 : (double)caught / (double)others;
	std::cout << "    of " << others << " people living with a case, " << caught << " caught it ("
		<< attack_rate * 100 << "%)\n";
	CHECK(attack_rate > 0.20); // studies of COVID-19 report between a fifth and two fifths
	CHECK(attack_rate < 0.42);
}

TEST("a full 21-day run finishes and everyone is accounted for every minute")
{
	Results run = run_program("full", "--seed 1");
	CHECK_EQUAL(run.size(), 6u);
	CHECK_EQUAL(run["suceptible"].size(), 21u * 1440u);
	size_t wrong = 0;
	for (size_t i = 0; i < run["suceptible"].size(); i++)
	{
		if (run["latent"].size() <= i || run["infected"].size() <= i || run["recovered"].size() <= i
			|| run["dead"].size() <= i
			|| run["suceptible"][i] + run["latent"][i] + run["infected"][i] + run["recovered"][i]
				+ run["dead"][i] != 200) wrong++;
	}
	CHECK_EQUAL(wrong, 0u);
}

TEST("the same seed gives the same run")
{
	Results first = run_program("same_a", "--seed 7 --days 14");
	CHECK_EQUAL(first["suceptible"].size(), 14u * 1440u);
	CHECK(first == run_program("same_b", "--seed 7 --days 14"));
}

TEST("a different seed gives a different run")
{
	CHECK(run_program("diff_a", "--seed 7 --days 14") != run_program("diff_b", "--seed 8 --days 14"));
}

TEST("the town grows with the number of people, so it stays as crowded")
{
	Results run = run_program("people", "--seed 1 --days 1 --people 5000");
	CHECK_EQUAL(run["suceptible"].size(), 1440u);
	CHECK(!run["suceptible"].empty() && run["suceptible"][0] == 4999);
	CHECK_EQUAL(town_size(200), 40u);
	CHECK_EQUAL(town_size(5000), 200u);
}

namespace
{
	scenario busy_town()
	{
		scenario town;
		town.name = "Llanfair \xC3\xB4 town";
		town.people = 1234;
		town.days = 60;
		town.grid_size = 100;
		town.disease.name = "Test disease";
		town.disease.infection_chance = 0.1 + 0.2; // not exact in decimal
		town.population_pyramid = "uk_ages";
		town.child_medical_data = "children";
		town.buildings.push_back({ building_type::PUB, building_size::LARGE, 99, 0, 12, 150, 1080, 1410 });
		town.buildings.push_back({ building_type::HOUSE, building_size::SMALL, 3, 4, 0, 5, 0, 0 });
		town.stations.push_back({ { transport_type::BUS, transport_type::TRAIN }, 10, 11, 40, 900 });
		town.stations.push_back({ { transport_type::BUS }, 50, 51, 2, 60 });
		town.lines.push_back({ "Number 7", transport_type::BUS, 255, 128, 0, true, { 0, 1 } });
		return town;
	}

	std::string read_bytes(const std::string& path)
	{
		std::ifstream file(path, std::ios::binary);
		return { std::istreambuf_iterator<char>(file), {} };
	}
	void write_bytes(const std::string& path, const std::string& bytes)
	{
		std::ofstream(path, std::ios::binary) << bytes;
	}
}

TEST("a scenario comes back from disk exactly as it was saved")
{
	std::string path = temp_file("covidsim_round_trip.cvsn");
	CHECK_EQUAL(save_scenario(busy_town(), path), "");
	scenario loaded;
	CHECK_EQUAL(load_scenario(loaded, path), "");
	CHECK(loaded == busy_town());
	CHECK_EQUAL(read_bytes(path).substr(0, 4), "CVSN");
	std::filesystem::remove(path);
}

TEST("the file layout does not change by accident")
{
	// New sections may be added, and these numbers updated with them, because older programs skip what they do not know.
	// Any change to a section that already exists needs a higher format version instead.
	std::string path = temp_file("covidsim_layout.cvsn");
	save_scenario(busy_town(), path);
	std::string bytes = read_bytes(path);
	unsigned int hash = 2166136261u;
	for (unsigned char byte : bytes) hash = (hash ^ byte) * 16777619u;
	CHECK_EQUAL(bytes.size(), 531u);
	CHECK_EQUAL(hash, 1080740588u);
	std::filesystem::remove(path);
}

TEST("a damaged scenario file is always refused and never crashes")
{
	std::string path = temp_file("covidsim_damaged.cvsn");
	save_scenario(busy_town(), path);
	std::string good = read_bytes(path);
	CHECK(good.size() > 100);
	size_t accepted = 0;
	for (size_t i = 0; i < good.size(); i++)
	{
		std::string cut = good.substr(0, i), changed = good;
		changed[i] = (char)(changed[i] ^ 0x41);
		for (auto& bad : { cut, changed, good + "x" })
		{
			write_bytes(path, bad);
			scenario town;
			if (load_scenario(town, path).empty() || !(town == scenario())) accepted++;
		}
	}
	CHECK_EQUAL(accepted, 0u);
	std::filesystem::remove(path);
}

TEST("missing files and old text scenarios get a helpful message")
{
	scenario town;
	CHECK(load_scenario(town, temp_file("covidsim_not_there.cvsn")).find("could not be opened") != std::string::npos);
	std::string path = temp_file("covidsim_old.cvsn");
	write_bytes(path, "Tile_Size\n20\nNum_of_tiles\n9\n");
	CHECK(load_scenario(town, path).find("older version of CovidSim") != std::string::npos);
	std::filesystem::remove(path);
}

TEST("impossible scenarios cannot be saved")
{
	std::vector<std::function<void(scenario&)>> mistakes = {
		[](scenario& t) { t.people = 5; },
		[](scenario& t) { t.days = 0; },
		[](scenario& t) { t.grid_size = 0; },
		[](scenario& t) { t.disease.infection_chance = 1.5; },
		[](scenario& t) { t.disease.infection_chance = std::nan(""); },
		[](scenario& t) { t.disease.latent_min = t.disease.latent_max + 1; },
		[](scenario& t) { t.disease.infection_radius = -1; },
		[](scenario& t) { t.buildings[0].x = 100; },
		[](scenario& t) { t.buildings[0].opens = 1441; },
		[](scenario& t) { t.stations[0].types.clear(); },
		[](scenario& t) { t.lines[0].stops.push_back(2); },
		[](scenario& t) { t.lines[0].type = transport_type::TRAIN; }, // the second stop has no trains
	};
	std::string path = temp_file("covidsim_impossible.cvsn");
	for (size_t i = 0; i < mistakes.size(); i++)
	{
		scenario town = busy_town();
		mistakes[i](town);
		if (save_scenario(town, path).empty()) CHECK_EQUAL("mistake " + std::to_string(i), "refused");
		CHECK(!std::filesystem::exists(path));
	}
}

TEST("settings can be read and changed as text")
{
	scenario town;
	CHECK_EQUAL(change_scenario(town, "people", "5000"), "");
	CHECK_EQUAL(town.people, 5000u);
	CHECK_EQUAL(change_scenario(town, "disease.infection_chance", "0.0002"), "");
	CHECK_EQUAL(town.disease.infection_chance, 0.0002);
	CHECK(describe_scenario(town).find("disease.infection_chance = 0.0002\n") != std::string::npos);
	CHECK_EQUAL(change_scenario(town, "disease", "flu"), "");
	CHECK(town.disease.name.find("flu") != std::string::npos);
	CHECK(change_scenario(town, "peopel", "5").find("peopel") != std::string::npos);
	CHECK(!change_scenario(town, "people", "lots").empty());
	CHECK(!change_scenario(town, "people", "-5").empty());
	CHECK_EQUAL(town.people, 5000u);
}

TEST("the simulation uses the disease in the scenario")
{
	simulation_options options;
	options.seed = 3;
	options.town.disease.latent_min = options.town.disease.latent_max = 50;
	options.town.disease.infectious_mean = 100;
	options.town.disease.infectious_sd = 0;
	options.town.disease.immunity_time = 200;
	options.town.disease.immunity_loss_chance = 1;
	options.town.disease.death_chance = by_age(); // this test is about the timings, so nobody dies of it
	options.town.disease.infection_chance = 1;
	options.town.disease.infection_radius = 4000; // metres: the whole town, whatever its grid
	options.town.disease.outdoor_multiplier = 1000; // and catching enough that nobody in reach is spared, however
	options.town.disease.outside_the_home = 1000;   // little the first case happens to give off
	Simulation simulation(options);
	auto run = [&](int minutes) { for (int i = 0; i < minutes; i++) simulation.step(); };
	run(1);
	CHECK_EQUAL(simulation.infection->num_latent(), 199u);
	run(50);
	CHECK_EQUAL(simulation.infection->num_infected(), 200u);
	run(100);
	CHECK_EQUAL(simulation.infection->num_recovered(), 200u);
	run(200);
	CHECK_EQUAL(simulation.infection->num_sucept(), 200u);
}

TEST("people start at home, with the ages the scenario asks for")
{
	simulation_options options;
	options.seed = 12;
	options.town = scenario();
	options.town.people = 400;
	options.town.grid_size = 30;
	CHECK_EQUAL(change_scenario(options.town, "ages", "0,0,0,0,100"), ""); // everyone is 65 or over
	scenario_editor editor;
	editor.start(options.town);
	CHECK_EQUAL(editor.fill(building_type::HOUSE, { 0, 0, 9, 9 }, {}), ""); // 100 houses, capacity 4
	options.town = editor.town();

	Simulation simulation(options);
	CHECK_EQUAL(simulation.agents.size(), 400u);
	size_t young = 0, away_from_home = 0;
	for (auto& agent : simulation.agents)
	{
		if (agent->age < 65) young++;
		auto [x, y] = agent->get_location();
		if (x > 9 || y > 9) away_from_home++;
	}
	CHECK_EQUAL(young, 0u);
	CHECK_EQUAL(away_from_home, 0u);
}

TEST("with no houses, people are spread about the town as before")
{
	simulation_options options;
	options.seed = 13;
	Simulation simulation(options);
	std::set<std::pair<unsigned int, unsigned int>> squares;
	for (auto& agent : simulation.agents) squares.insert(agent->get_location());
	CHECK(squares.size() > 150);
}

TEST("the program runs a saved scenario")
{
	std::string path = temp_file("covidsim_run.cvsn");
	scenario town;
	town.people = 300;
	town.days = 2;
	CHECK_EQUAL(save_scenario(town, path), "");
	Results run = run_program("scenario", "--seed 1 --scenario \"" + path + "\"");
	CHECK_EQUAL(run["suceptible"].size(), 2u * 1440u);
	CHECK(!run["suceptible"].empty() && run["suceptible"][0] == 299);
	std::filesystem::remove(path);
}

TEST("a town too small to give everyone friends is refused")
{
	std::string command = std::string("\"") + COVIDSIM_EXE + "\" --people 5 --days 1";
	CHECK(std::system(command.c_str()) != 0);
}

TEST("an option the program does not know is refused")
{
	std::string command = std::string("\"") + COVIDSIM_EXE + "\" --sede 7";
	CHECK(std::system(command.c_str()) != 0);
}

#ifdef COVIDSIM_MAKE_FOLDER
//A tool left as it was when a class it uses changes size reads the wrong memory, and falls over as soon as it is run.
//Asks make what it would do if Behaviour.h had just been edited, without doing it. Only make sets COVIDSIM_MAKE_FOLDER,
//as CMake and Visual Studio work this out for themselves.
TEST("everything that uses a header is built again when the header changes")
{
	std::string plan = (std::filesystem::temp_directory_path() / "covidsim_make_plan.txt").string();
	for (std::string program : { "calibrate", "covidsim_tests" })
	{
		std::string command = std::string("MAKEFLAGS= make -n -C \"") + COVIDSIM_MAKE_FOLDER + "\" BUILD=" + COVIDSIM_BUILD
			+ " -W Source/Behaviour.h " + COVIDSIM_BUILD + "/" + program + " > \"" + plan + "\" 2>&1";
		CHECK_EQUAL(std::system(command.c_str()), 0);
		std::ifstream in(plan);
		std::string said((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
		std::string source = program == "calibrate" ? "Tools/calibrate.cpp" : "Tests/meetup_tests.cpp";
		CHECK(said.find("-c \"" + source) != std::string::npos);
	}
	std::filesystem::remove(plan);
}
#endif

//covidsim_tests [part of a name]: only the tests with that in their names, or all of them
int main(int argc, char* argv[])
{
	if (argc > 1) std::erase_if(harness::tests(), [&](auto& test) { return test.name.find(argv[1]) == std::string::npos; });
	int failed_tests = 0;
	for (auto& test : harness::tests())
	{
		int before = harness::failures;
		test.body();
		bool passed = harness::failures == before;
		if (!passed) failed_tests++;
		std::cout << (passed ? "PASS  " : "FAIL  ") << test.name << "\n";
	}
	std::cout << harness::tests().size() - failed_tests << " of " << harness::tests().size() << " tests passed\n";
	return failed_tests == 0 && !harness::tests().empty() ? 0 : 1;
}
