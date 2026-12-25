// Plain test program: each TEST registers itself, and main() runs them all.
#include <cstdlib>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <string>
#include <vector>

#include "Agent.h"
#include "Constants.h"
#include "Enviroment.h"
#include "Infection.h"
#include "Movement.h"
#include "Random.h"
#include "Simulation.h"
#include "clock.h"

namespace
{
	struct Test { std::string name; std::function<void()> body; };
	std::vector<Test>& tests() { static std::vector<Test> all; return all; }
	int failures = 0;

	struct Register { Register(const char* name, std::function<void()> body) { tests().push_back({ name, body }); } };

	template<typename A, typename B>
	void check_equal(const A& actual, const B& expected, const char* what, int line)
	{
		if (!(actual == expected))
		{
			failures++;
			std::cout << "    line " << line << ": " << what << " was " << actual << ", expected " << expected << "\n";
		}
	}
}

#define JOIN_(a, b) a##b
#define JOIN(a, b) JOIN_(a, b)
#define TEST(name) static void JOIN(test_, __LINE__)(); static Register JOIN(reg_, __LINE__)(name, JOIN(test_, __LINE__)); static void JOIN(test_, __LINE__)()
#define CHECK_EQUAL(actual, expected) check_equal((actual), (expected), #actual, __LINE__)
#define CHECK(condition) check_equal(static_cast<bool>(condition), true, #condition, __LINE__)

namespace
{
	using Agents = std::vector<std::shared_ptr<Agent>>;
	using State = Agent::infection_state;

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
			infection->set_radius(2);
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
	world.infection->set_infection_probability(1);
	world.step(1);
	CHECK(world.agents[1]->get_infection_state() == State::LATENT);
}

TEST("someone outside the infection radius does not catch it")
{
	World world({ {5, 5}, {7, 7} }, 1);
	world.infection->set_infection_probability(1);
	world.step(300);
	CHECK(world.agents[1]->get_infection_state() == State::SUCEPTIBLE);
}

TEST("someone exposed to several infected people is counted once")
{
	std::vector<std::pair<int, int>> crowd(41, { 5, 5 });
	World world(crowd, 40);
	world.infection->set_infection_probability(1);
	world.step(2);
	CHECK_EQUAL(world.infection->num_latent(), 1u);
	CHECK_EQUAL(world.infection->num_sucept(), 0u);
}

TEST("the infectious period does not have the latent period taken off it")
{
	World world({ {5, 5}, {5, 5} }, 1);
	world.infection->set_infection_probability(1);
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
	world.step(CONSTANTS::REINFECTION_TIME - 10);
	CHECK_EQUAL(world.infection->num_recovered(), 200u);
	world.step(20);
	// 40% of 200 is 80; the range is about five standard deviations either way.
	CHECK(world.infection->num_sucept() > 45);
	CHECK(world.infection->num_sucept() < 115);
	unsigned int after = world.infection->num_sucept();
	world.step(CONSTANTS::REINFECTION_TIME);
	CHECK_EQUAL(world.infection->num_sucept(), after);
}

TEST("someone infected a second time goes through the whole illness again")
{
	World world({ {5, 5}, {5, 5} }, 1);
	world.infection->set_infection_probability(1);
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
	double r0 = in_range * CONSTANTS::AVG_INFECTION_TIME * CONSTANTS::INFECTION_PROBABILTY;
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
	for (auto& test : tests())
	{
		int before = failures;
		test.body();
		bool passed = failures == before;
		if (!passed) failed_tests++;
		std::cout << (passed ? "PASS  " : "FAIL  ") << test.name << "\n";
	}
	std::cout << tests().size() - failed_tests << " of " << tests().size() << " tests passed\n";
	return failed_tests == 0 ? 0 : 1;
}
