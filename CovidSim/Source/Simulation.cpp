#include "Simulation.h"

#include <algorithm>

Simulation::Simulation(const simulation_options& options)
{
	rng::set_seed(options.seed);
	int people = options.town.people;
	int size = options.town.grid_size;

	places = Places(options.town);
	population = plan_population(options.town, places);
	for (int i = 0; i < people; i++)
	{
		agents.push_back(std::make_shared<Agent>());
		agents[i]->set_age(population.people[i].age);

		//people start the run at home; those with no home are spread about the town
		int home = population.people[i].house;
		if (home != NOWHERE)
		{
			const Places::building& house = places.at(population.houses[home]);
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
		//nobody can have more friends than there are other people in the town
		int random_n = rng::Random_number(1, std::min(6, people));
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

	m_located = population.people;
	for (size_t i = 0; i < m_located.size(); i++)
	{
		if (m_located[i].house != NOWHERE) m_located[i].house = (int)population.houses[m_located[i].house];
		if (m_located[i].house != NOWHERE) places.enter((size_t)m_located[i].house, *agents[i], false);
	}

	m_movement = std::make_unique<Movement>(size, world);
	infection = std::make_shared<Infection>(world, 1);
	infection->set_disease(options.town.disease);
	infection->set_places(&places);

	agents[0]->set_infection_state(Agent::infection_state::INFECTED);
	agents[0]->set_recovery_time(rng::Normal_distribution(options.town.disease.infectious_mean, options.town.disease.infectious_sd));
	infection->set_infection_vector(std::vector<std::shared_ptr<Agent>>{ agents[0] });
}

void Simulation::step()
{
	int minute = minute_of_day();
	CONSTANTS::DAY_OF_THE_WEEK today = day();

	for (size_t i = 0; i < agents.size(); i++)
	{
		Agent& agent = *agents[i];
		int wanted = where_to_be(m_located[i], minute, today);

		if (wanted == NOWHERE)
		{
			//nowhere to be: wander, as people did before there were buildings
			agent.set_task_state(Agent::task_state::IDLE);
			m_movement->update_agent(agents[i]);
			continue;
		}
		if (agent.get_inside() == wanted)
		{
			continue;
		}
		const Places::building& destination = places.at((size_t)wanted);
		std::pair<unsigned int, unsigned int> door(destination.x, destination.y);
		if (agent.get_location() == door)
		{
			//at the door: go in, or wait outside if it is full
			places.leave(agent);
			places.enter((size_t)wanted, agent, m_located[i].staff && wanted == m_located[i].daily_place);
			continue;
		}

		//out in the town, heading somewhere
		places.leave(agent);
		agent.set_task_state(Agent::task_state::TRANSIT);
		agent.set_target_location(door);
		m_movement->update_agent(agents[i]);
	}

	infection->run_infection(Infection::infection_type::EVERYWHERE);
	world->update_world_clock();
}

void Simulation::walk(size_t person)
{
	m_movement->update_agent(agents[person]);
}

int Simulation::minute_of_day() const
{
	return world->time_of_day;
}

CONSTANTS::DAY_OF_THE_WEEK Simulation::day() const
{
	return world->day;
}
