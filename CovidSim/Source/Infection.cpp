#include "Infection.h"

bool Infection::collision_detection(std::shared_ptr<Agent>& infected_agent, std::shared_ptr<Agent>& target_agent)
{
	std::pair<unsigned int, unsigned int> agent_1 = infected_agent->get_location();
	std::pair<unsigned int, unsigned int> agent_2 = target_agent->get_location();
	
	if (get_distance(agent_1.first, agent_2.first, agent_1.second, agent_2.second) < m_infection_radius)
	{
		return true;
	}
	else
	{
		return false; 
	}
}

double Infection::get_distance(const int x_1, const int x_2, const int y_1, const int y_2)
{
	int delta_x = x_2 - x_1;
	int delta_y = y_2 - y_1;

	return std::sqrt(delta_x * delta_x + delta_y * delta_y);
}

void Infection::set_infection_vector(std::vector<std::shared_ptr<Agent>> infected)
{
	infected_agents = infected;
}

const unsigned int Infection::num_latent()
{
	return latent_agents.size();
}

const unsigned int Infection::num_infected()
{
	return infected_agents.size();
}

const unsigned int Infection::num_recovered()
{
	return recovered_agents.size();
}

const unsigned int Infection::num_sucept()
{
	return m_world->get_num_agents() - num_latent() - num_infected() - num_recovered();
}


unsigned int Infection::update_latent_vector(std::vector<std::shared_ptr<Agent>> infected_vec)
{
	std::lock_guard<std::mutex> lock(m_infection_lock);

	unsigned int newly_infected = 0;
	for (auto& agent : infected_vec)
	{
		//the same agent is listed once for every infected person who passed it on this count
		if (agent->get_infection_state() != Agent::infection_state::SUCEPTIBLE)
		{
			continue;
		}
		agent->set_infection_state(Agent::infection_state::LATENT);
		agent->set_latent_time(rng::Random_number(CONSTANTS::MIN_lATENT_TIME, CONSTANTS::MAX_LATENT_TIME));
		agent->set_recovery_time(rng::Normal_distribution(CONSTANTS::AVG_INFECTION_TIME, CONSTANTS::INFECTION_SD));
		//clear the timers, as this may not be their first infection
		agent->set_infected_time(0);
		agent->set_recovered_time(0);
		latent_agents.push_back(agent);
		newly_infected++;
	}
	return newly_infected;
}

void Infection::update_infected_vector()
{
	std::erase_if(latent_agents, [this](std::shared_ptr<Agent>& agent)
	{
		agent->set_infected_time(agent->get_infected_time() + 1);
		if (agent->get_infected_time() < agent->get_latent_time())
		{
			return false;
		}
		//restart the timer so that the infectious period is counted separately from the latent period
		agent->set_infected_time(0);
		agent->set_infection_state(Agent::infection_state::INFECTED);
		infected_agents.push_back(agent);
		return true;
	});
}

void Infection::update_infected()
{
	std::erase_if(infected_agents, [this](std::shared_ptr<Agent>& agent)
	{
		agent->set_infected_time(agent->get_infected_time() + 1);
		if (agent->get_infected_time() < agent->get_recovery_time())
		{
			return false;
		}
		agent->set_infection_state(Agent::infection_state::REMOVED);
		recovered_agents.push_back(agent);
		return true;
	});
}

void Infection::update_recovered_vector()
{
	std::erase_if(recovered_agents, [](std::shared_ptr<Agent>& agent)
	{
		//each agent gets one chance to lose immunity; those who keep it stay immune
		if (agent->get_recoverd_time() >= CONSTANTS::REINFECTION_TIME)
		{
			return false;
		}
		agent->set_recovered_time(agent->get_recoverd_time() + 1);
		if (agent->get_recoverd_time() < CONSTANTS::REINFECTION_TIME)
		{
			return false;
		}
		std::vector<double> weights = { CONSTANTS::REINFECTION_PROBABILITY, 1 - CONSTANTS::REINFECTION_PROBABILITY };
		if (rng::Discrete_distribution(weights, 1)[0] == 0)
		{
			agent->set_infection_state(Agent::infection_state::SUCEPTIBLE);
			return true;
		}
		return false;
	});
}

std::pair<unsigned int, unsigned int> Infection::get_infected_numbers()
{
	return std::make_pair(m_infected_previous, m_infected_current);
}

Infection::Infection(std::shared_ptr<Enviroment> world, unsigned int starting_infected)
{
	m_world = world;
	m_infected_current = starting_infected;
}

Infection::~Infection()
{
	std::cout <<"Infected: " <<  infected_agents.size() << std::endl;
	std::cout <<"Recovered: " <<  recovered_agents.size() << std::endl;
}

void Infection::run_infection(Infection::infection_type type)
{
	std::vector<std::shared_ptr<Agent>> o_infected = {};
	unsigned int num_infected = infected_agents.size();
	switch (type)
	{
	case Infection::infection_type::OUTDOORS:
		for (int i = 0; i < num_infected; i++)
		{
			if (infected_agents[i]->get_infection_state() == Agent::infection_state::INFECTED)
			{
				std::vector<std::shared_ptr<Agent>> sample = get_sample(infected_agents[i]);
				for (int e = 0; e < sample.size(); e++)
				{
					if (infected_agents[i] == sample[e])
					{
						continue;
					}
					if (collision_detection(infected_agents[i], sample[e]) == true)
					{
						std::vector<double> infection_dist = { 1 - m_infection_probability, m_infection_probability };
						if (rng::Discrete_distribution(infection_dist, 1)[0] == 1)
						{
							o_infected.push_back(sample[e]);
						}
					}
				}
			}
		}
		break;
	default:
		break;
	}
	//last stage first, so that nobody moves through two stages in the same count
	update_recovered_vector();
	update_infected();
	update_infected_vector();

	m_infected_previous = m_infected_current;
	m_infected_current = update_latent_vector(o_infected);
}

void Infection::set_radius(unsigned int radius)
{
	m_infection_radius = radius;
}

void Infection::set_infection_probability(double probability)
{
	m_infection_probability = probability;
}

std::vector<std::shared_ptr<Agent>> Infection::get_sample(std::shared_ptr<Agent>& target_agent)
{
	std::vector<std::shared_ptr<Agent>> sample = {};
	std::pair<unsigned int, unsigned int> centre_point = target_agent->get_location();

	int min_x = centre_point.first - m_infection_radius;
	int max_x = centre_point.first + m_infection_radius + 1;
	int min_y = centre_point.second - m_infection_radius;
	int max_y = centre_point.second + m_infection_radius + 1;

	min_x = (min_x < 0) ? 0 : min_x;
	max_x = (max_x > m_world->get_size()) ? m_world->get_size() : max_x;
	min_y = (min_y < 0) ? 0 : min_y;
	max_y = (max_y > m_world->get_size()) ? m_world->get_size() : max_y;

	for (int i = min_x; i < max_x; i++)
	{
		for (int e = min_y; e < max_y; e++)
		{
			if (m_world->pass_grid(i,e)->agents.empty() == false)
			{
				for (int a = 0; a < m_world->pass_grid(i,e)->agents.size(); a++)
				{
					if (m_world->pass_grid(i, e)->agents[a]->get_infection_state() == Agent::infection_state::SUCEPTIBLE)
					{
						sample.push_back(m_world->pass_grid(i, e)->agents[a]);
					}
				}
			}

		}
	}

	return sample;
}
