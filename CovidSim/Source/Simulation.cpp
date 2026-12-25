#include "Simulation.h"

Simulation::Simulation(const simulation_options& options)
{
	rng::set_seed(options.seed);
	int people = options.town.people;
	int size = options.town.grid_size;

	population = plan_population(options.town);
	for (int i = 0; i < people; i++)
	{
		agents.push_back(std::make_shared<Agent>());
		agents[i]->set_age(population.people[i].age);

		//people start the run at home; those with no home are spread about the town
		int home = population.people[i].house;
		if (home != NOWHERE)
		{
			const scenario_building& house = options.town.buildings[population.houses[home]];
			agents[i]->set_location(std::make_pair(house.x, house.y));
		}
		else
		{
			int x = rng::Random_number(0, size);
			int y = rng::Random_number(0, size, std::vector<int>{x});
			agents[i]->set_location(std::make_pair(x, y));
		}
	}

	m_friendships = std::make_unique<friendship>(agents);
	for (int i = 0; i < people; i++)
	{
		int random_n = rng::Random_number(1, 6);
		std::vector<int> used_numbers = { i };
		for (int e = 0; e < random_n; e++)
		{
			int index = rng::Random_number(0, people, used_numbers);
			used_numbers.push_back(index);
			agents[i]->friends.push_back(agents[index]->agent_id);
		}
	}
	m_friendships->update_friendship_network();

	std::shared_ptr<Matrix<double>> bt(new Matrix<double>(5, 5, 0.5));
	std::shared_ptr<Matrix<double>> tm(new Matrix<double>(4, 4, 0.5)); // tempoary transition matracies
	std::shared_ptr<Matrix<double>> wm(new Matrix<double>(4, 4, 0.5));
	world = std::make_shared<Enviroment>(size, people, CONSTANTS::DAY_OF_THE_WEEK::MONDAY,
		std::make_unique<world_clock>(), std::make_unique<weather>(bt, tm, wm));
	world->initilise_agent_location(agents);

	m_movement = std::make_unique<Movement>(size, world);
	infection = std::make_shared<Infection>(world, 1);
	infection->set_disease(options.town.disease);

	agents[0]->set_infection_state(Agent::infection_state::INFECTED);
	agents[0]->set_recovery_time(rng::Normal_distribution(options.town.disease.infectious_mean, options.town.disease.infectious_sd));
	infection->set_infection_vector(std::vector<std::shared_ptr<Agent>>{ agents[0] });
}

void Simulation::step()
{
	for (auto& agent : agents)
	{
		m_movement->update_agent(agent);
	}
	infection->run_infection(Infection::infection_type::OUTDOORS);
	world->update_world_clock();
}
