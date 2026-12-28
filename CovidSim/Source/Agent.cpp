#include "Agent.h"

#include <atomic>

Agent::Agent()
{
	//numbered in order, so that a run with the same seed is the same on every computer
	static std::atomic<unsigned int> next_id = 0;
	m_agent_id = std::to_string(next_id++);
	m_edit = true;
	m_own_body.agent = this;

	m_extrovert = (double)rng::Random_number(0, 100) * 0.01;

}

Agent::Agent(outsider_tag, uint32_t number, int age)
{
	m_agent_id = "outsider " + std::to_string(number);
	m_number = number;
	m_age = age;
	m_outsider = true;
	m_own_body.agent = this;
}

Agent::~Agent()
{
	//std::cout << "Agent deleted" << std::endl;
}

unsigned int Agent::get_latent_time()
{
	return m_latent_time;
}

unsigned int Agent::get_infected_time()
{
	return m_infected_time;
}

void Agent::set_infected_time(unsigned int time)
{
	m_infected_time = time;
}

unsigned int Agent::get_recovery_time()
{
	return m_revovery_time;
}

void Agent::set_recovery_time(unsigned int time)
{
	m_revovery_time = time;
}

unsigned int Agent::get_recoverd_time()
{
	return m_recovered_time;
}

void Agent::set_recovered_time(unsigned int time)
{
	m_recovered_time = time;
}

void Agent::set_latent_time(unsigned int time)
{
	m_latent_time = time;
}

void Agent::set_target_location(const std::pair<unsigned int, unsigned int>& location)
{
	m_target_x = location.first;
	m_target_y = location.second;
}

void Agent::set_task_location(const std::pair<unsigned int, unsigned int>& location)
{
	m_task_x = location.first;
	m_task_y = location.second;
}

std::pair<unsigned int, unsigned int> Agent::get_task_location() const
{
	return std::pair<unsigned int, unsigned int>(m_task_x, m_task_y);
}

std::pair<unsigned int, unsigned int> Agent::get_target_location() const
{
	return std::pair<unsigned int, unsigned int>(m_target_x,m_target_y);
}


