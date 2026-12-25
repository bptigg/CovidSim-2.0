//#include "log.h"
#include "Matrix.h"
#include <random>

#include "clock.h"
#include "weather.h"
#include "Enviroment.h"
#include "Movement.h"
#include "Infection.h"
#include "Output.h"
#include "task_builder.h"
#include "friendship.h"


#ifdef _WIN32
#include <Windows.h>
#endif

//#include "Building.h"
#include "Building types/public_building.h"
//This is testing enviroment

struct run_options
{
	unsigned int seed = std::random_device{}();
	unsigned int days = 21;
};

bool read_options(int argc, char* argv[], run_options& options)
{
	for (int i = 1; i < argc; i += 2)
	{
		std::string name = argv[i];
		std::istringstream value(i + 1 < argc ? argv[i + 1] : "");
		unsigned int number = 0;
		if ((value >> number).fail() || value.peek() != std::istringstream::traits_type::eof() || std::string(argv[i + 1])[0] == '-')
		{
			return false;
		}

		if (name == "--seed") { options.seed = number; }
		else if (name == "--days") { options.days = number; }
		else { return false; }
	}
	return true;
}

bool escape_pressed()
{
#ifdef _WIN32
	return (GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0;
#else
	return false;
#endif
}

int main(int argc, char* argv[])
{
	run_options options;
	if (read_options(argc, argv, options) == false)
	{
		std::cout << "Usage: CovidSim [--seed number] [--days number]" << std::endl;
		return 1;
	}
	rng::set_seed(options.seed);
	std::cout << "Seed: " << options.seed << std::endl;

	//Log::info("Hello world");
	//Log::error("NO ERROR","CovidSim.cpp",6);

	//Matrix<int> test_matrix(3,3,9);
	//Matrix<int> test_2 = test_matrix + 4;
	//Matrix<int> test_3 = test_matrix + test_2;

	//test_matrix = test_matrix + 4;

	//std::cout << test_3 << std::endl;

	//auto row = test_matrix(2);


	std::vector<std::shared_ptr<Agent>> agents = {};
	for (int i = 0; i < 200; i++)
	{
		std::shared_ptr<Agent> agent(new Agent);
		agents.push_back(std::move(agent));
		int x = rng::Random_number(0, 40);
		int y = rng::Random_number(0, 40, std::vector<int>{x});
		agents[i]->set_location(std::make_pair(x, y));
	}


	friendship friendship_director(agents);

	for (int i = 0; i < 200; i++)
	{
		int random_n = rng::Random_number(1, 6);
		std::vector<int> used_numbers = { i };
		for (int e = 0; e < random_n; e++)
		{
			int index = rng::Random_number(0, 200, used_numbers);
			used_numbers.push_back(index);
			agents[i]->friends.push_back(agents[index]->agent_id);
		}
	}

	friendship_director.update_friendship_network();
	friendship_director.get_viable_pairing(2);

	public_building pb_test;

	//agent[0].set_target_location(std::make_pair(20,30));

	std::shared_ptr<Matrix<double>> bt(new Matrix<double>(5,5,0.5));
	std::shared_ptr<Matrix<double>> tm(new Matrix<double>(4,4,0.5)); // tempoary transition matracies 
	std::shared_ptr<Matrix<double>> wm(new Matrix<double>(4,4,0.5));
	
	std::unique_ptr<weather> weath(new weather(bt,tm,wm));
	std::unique_ptr<world_clock> clk(new world_clock);
	std::shared_ptr<Enviroment> world(new Enviroment(40, 200, CONSTANTS::DAY_OF_THE_WEEK::MONDAY, std::move(clk), std::move(weath)));
	world->initilise_agent_location(agents);

	task_builder test_task(world);
	//test_task.generate_random_task({ 30 }, 599, (CONSTANTS::DAY_OF_THE_WEEK)2, world->get_weather_score());
	//std::vector<std::pair<double, int>> sample = { {0.5,0},{0.1,1},{0.9,2},{0.2,3},{1.6,4},{1.0,5},{0.05,6},{1.07,7} };
	//test_task.quicksort(sample, 0, sample.size() - 1);

	std::shared_ptr<Movement> move(new Movement(40, world));
	std::shared_ptr<Infection> infect(new Infection(world,1));
	infect->set_radius(2);

	output data_out(output::DATA::ON, output::DATA::ON, output::DATA::ON, output::DATA::ON, infect);

	agents[0]->set_infection_state(Agent::infection_state::INFECTED);
	agents[0]->set_recovery_time(rng::Normal_distribution(CONSTANTS::AVG_INFECTION_TIME, CONSTANTS::INFECTION_SD));
	infect->set_infection_vector(std::vector<std::shared_ptr<Agent>>{agents[0]});

	unsigned int count = 0;
	unsigned int max_count = options.days * CONSTANTS::DAY_LENGTH;

	//std::shared_ptr<Agent> test(agents[0]);

	//public_building* pb_test = new public_building;
	//std::vector<std::pair<CONSTANTS::DAY_OF_THE_WEEK, std::pair<int, int>>> hours = { std::make_pair(CONSTANTS::DAY_OF_THE_WEEK::MONDAY, std::make_pair(480,1080)) };
	//pb_test->update_opening_hours(hours);
	//pb_test->add_to_building(test);
	//pb_test->add_to_building(test);
	//pb_test->get_occupant(test);
	//pb_test->remove_from_building(test);
	//pb_test->get_occupant(test);
	//pb_test->update_building(500, CONSTANTS::DAY_OF_THE_WEEK::MONDAY);
	//pb_test->update_building(1200, CONSTANTS::DAY_OF_THE_WEEK::MONDAY);
	// pb_test;

	
#if _DEBUG 
	Log::info("DEBUG BUILD");
#elif !_DEBUG
	Log::info("RELEASE BUILD");
#endif

	Log::info("MODEL STARTS");

	while (count < max_count)
	{
		if (escape_pressed())
		{
			Log::warning("MODEL ENDED BY USER");
			break;
		}
		for (int i = 0; i < agents.size(); i++)
		{
			move->update_agent(agents[i]);
		}
		infect->run_infection(Infection::infection_type::OUTDOORS);
		data_out.record();
		count++;
		world->update_world_clock();
	}
	Log::info("DONE");
	
	agents.clear();
	//delete[] agent;
	
}

