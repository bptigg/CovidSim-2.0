#include <cstdlib>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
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
#include "Scenario.h"
#include "Simulation.h"
#include "clock.h"

using harness::temp_file;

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
			Agents first;
			for (unsigned int i = 0; i < infected; i++)
			{
				agents[i]->set_infection_state(State::INFECTED);
				agents[i]->set_recovery_time(1000000);
				first.push_back(agents[i]);
			}
			infection->set_infection_vector(first);
		}

		void step(int times = 1)
		{
			for (int i = 0; i < times; i++) infection->run_infection(Infection::infection_type::OUTDOORS);
		}
	};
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

namespace
{
	using Results = std::map<std::string, std::vector<long long>>;

	// Runs the real program in its own folder and reads back what it saved.
	Results run_program(const std::string& name, const std::string& options)
	{
		namespace fs = std::filesystem;
		fs::path start = fs::current_path();
		fs::path folder = fs::temp_directory_path() / ("covidsim_test_" + name);
		fs::remove_all(folder);
		fs::create_directories(folder);
		fs::current_path(folder);
		std::string command = std::string("\"") + COVIDSIM_EXE + "\" " + options;
#ifdef _WIN32
		command = "\"" + command + " > run.txt\"";
#else
		command = "timeout 60 " + command + " > run.txt";
#endif
		CHECK_EQUAL(std::system(command.c_str()), 0);

		Results results;
		if (fs::exists("Output"))
		{
			for (auto& entry : fs::recursive_directory_iterator("Output"))
			{
				if (entry.path().extension() != ".CVO") continue;
				std::ifstream file(entry.path());
				long long number;
				auto& column = results[entry.path().stem().string()];
				while (file >> number) column.push_back(number);
			}
		}
		fs::current_path(start);
		fs::remove_all(folder);
		return results;
	}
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
	Movement movement(20, world.enviroment);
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
	Movement movement(20, world.enviroment);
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

TEST("in the default town, one case infects about three others if nobody is immune")
{
	// Expected infections = people in range per minute x infectious minutes x chance per minute.
	rng::set_seed(1);
	std::vector<std::pair<int, int>> places;
	for (int i = 0; i < 200; i++) places.push_back({ rng::Random_number(0, 40), rng::Random_number(0, 40) });
	Agents agents;
	for (auto& place : places) { agents.push_back(std::make_shared<Agent>()); agents.back()->set_location(place); }
	auto weather_matrix = [](int size) { return std::make_shared<Matrix<double>>(size, size, 1.0 / size); };
	auto world = std::make_shared<Enviroment>(40, 200, CONSTANTS::DAY_OF_THE_WEEK::MONDAY, std::make_unique<world_clock>(),
		std::make_unique<weather>(weather_matrix(5), weather_matrix(4), weather_matrix(4)));
	world->initilise_agent_location(agents);
	Movement movement(40, world);

	double pairs = 0;
	const int minutes = 5000;
	for (int minute = 0; minute < minutes; minute++)
	{
		for (auto& agent : agents) movement.update_agent(agent);
		if (minute < 1000) continue; // let the starting positions wash out
		for (size_t a = 0; a < agents.size(); a++)
			for (size_t b = 0; b < agents.size(); b++)
			{
				auto [ax, ay] = agents[a]->get_location();
				auto [bx, by] = agents[b]->get_location();
				if (a != b && std::hypot((double)ax - bx, (double)ay - by) < 2) pairs++;
			}
	}
	double in_range = pairs / (minutes - 1000) / agents.size();
	double r0 = in_range * disease_profile().infectious_mean * disease_profile().infection_chance;
	std::cout << "    people in range " << in_range << ", R0 " << r0 << "\n";
	CHECK(r0 > 2.7);
	CHECK(r0 < 3.3);
}

TEST("a full 21-day run finishes and everyone is accounted for every minute")
{
	Results run = run_program("full", "--seed 1");
	CHECK_EQUAL(run.size(), 4u);
	CHECK_EQUAL(run["suceptible"].size(), 21u * 1440u);
	size_t wrong = 0;
	for (size_t i = 0; i < run["suceptible"].size(); i++)
	{
		if (run["latent"].size() <= i || run["infected"].size() <= i || run["recovered"].size() <= i
			|| run["suceptible"][i] + run["latent"][i] + run["infected"][i] + run["recovered"][i] != 200) wrong++;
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
	CHECK_EQUAL(bytes.size(), 344u);
	CHECK_EQUAL(hash, 4037586158u);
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
	options.town.disease.infection_chance = 1;
	options.town.disease.infection_radius = 100; // everyone in town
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

int main()
{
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
	return failed_tests == 0 ? 0 : 1;
}
