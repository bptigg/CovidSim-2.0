#include "Infection.h"

#include <algorithm>

double Infection::get_distance(const int x_1, const int x_2, const int y_1, const int y_2)
{
	int delta_x = x_2 - x_1;
	int delta_y = y_2 - y_1;

	return std::sqrt(delta_x * delta_x + delta_y * delta_y);
}

void Infection::start_them_off(std::vector<std::shared_ptr<Agent>> infected)
{
	infected_agents = infected;
	for (std::shared_ptr<Agent>& agent : infected_agents)
	{
		//they are already past the latent stage, so their illness is set up here rather than when it would have begun
		agent->set_infection_state(Agent::infection_state::INFECTED);
		agent->set_infected_time(0);
		agent->set_recovered_time(0);
		agent->set_recovery_time(rng::Normal_distribution(m_disease.infectious_mean, m_disease.infectious_sd));
		agent->set_needs_care(rng::Chance(m_disease.hospital_chance.chance[band_for(*agent)]));
		agent->set_ready_for_care(false);
		agent->set_had_care(false);
	}
}

const unsigned int Infection::num_latent()
{
	return latent_agents.size();
}

const unsigned int Infection::num_infected()
{
	return infected_agents.size();
}

const unsigned int Infection::num_in_hospital() const
{
	unsigned int patients = 0;
	for (const std::shared_ptr<Agent>& agent : infected_agents)
	{
		patients += agent->in_hospital() ? 1 : 0;
	}
	return patients;
}

const unsigned int Infection::num_recovered()
{
	return recovered_agents.size();
}

const unsigned int Infection::num_sucept()
{
	return m_world->get_num_agents() - num_latent() - num_infected() - num_recovered() - m_dead;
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
		agent->set_latent_time(rng::Random_number(m_disease.latent_min, m_disease.latent_max + 1));
		agent->set_recovery_time(rng::Normal_distribution(m_disease.infectious_mean, m_disease.infectious_sd));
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
		//and we learn whether this is going to be one of the bad ones
		agent->set_needs_care(rng::Chance(m_disease.hospital_chance.chance[band_for(*agent)]));
		agent->set_ready_for_care(false);
		agent->set_had_care(false);
		infected_agents.push_back(agent);
		return true;
	});
}

void Infection::update_infected()
{
	std::erase_if(infected_agents, [this](std::shared_ptr<Agent>& agent)
	{
		agent->set_infected_time(agent->get_infected_time() + 1);
		//the bad cases need a bed partway through, not the moment they fall ill
		if (agent->needs_care() && !agent->ready_for_care()
			&& agent->get_infected_time() >= agent->get_recovery_time() * m_disease.admitted_after)
		{
			agent->set_ready_for_care(true);
		}
		if (agent->get_infected_time() < agent->get_recovery_time())
		{
			return false;
		}
		decide_outcome(*agent);
		if (agent->get_infection_state() == Agent::infection_state::REMOVED)
		{
			recovered_agents.push_back(agent);
		}
		return true;
	});
}

size_t Infection::band_for(const Agent& agent) const
{
	for (size_t band = age_bands::COUNT; band-- > 0;)
	{
		if (agent.age >= (int)age_bands::LOWEST_AGE[band]) return band;
	}
	return 0;
}

//The end of the illness: they either come through it or they do not.
void Infection::decide_outcome(Agent& agent)
{
	double chance = m_disease.death_chance.chance[band_for(agent)];
	if (agent.needs_care() && !agent.had_care())
	{
		chance *= m_disease.death_without_care; //nobody could take them in
	}
	agent.set_needs_care(false);
	agent.set_ready_for_care(false);

	if (rng::Chance(std::min(1.0, chance)))
	{
		agent.set_infection_state(Agent::infection_state::DEAD);
		m_dead++;
		return;
	}
	agent.set_infection_state(Agent::infection_state::REMOVED);
}

void Infection::update_recovered_vector()
{
	std::erase_if(recovered_agents, [this](std::shared_ptr<Agent>& agent)
	{
		//each agent gets one chance to lose immunity; those who keep it stay immune
		if (agent->get_recoverd_time() >= m_disease.immunity_time)
		{
			return false;
		}
		agent->set_recovered_time(agent->get_recoverd_time() + 1);
		if (agent->get_recoverd_time() < m_disease.immunity_time)
		{
			return false;
		}
		if (rng::Chance(m_disease.immunity_loss_chance))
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
}

void Infection::spread_outdoors(std::vector<std::shared_ptr<Agent>>& caught_it)
{
	unsigned int num_infected = infected_agents.size();
	for (unsigned int i = 0; i < num_infected; i++)
	{
		//people indoors breathe the air of their building instead, which spread_indoors looks after
		if (infected_agents[i]->get_infection_state() != Agent::infection_state::INFECTED || infected_agents[i]->get_inside() != NOWHERE)
		{
			continue;
		}
		const std::vector<Agent*>& sample = get_sample(*infected_agents[i]);
		for (size_t e = 0; e < sample.size(); e++)
		{
			if (rng::Chance(m_disease.infection_chance))
			{
				caught_it.push_back(sample[e]->shared_from_this());
			}
		}
	}
}

void Infection::spread_indoors(std::vector<std::shared_ptr<Agent>>& caught_it)
{
	if (m_places == nullptr)
	{
		return;
	}
	for (const Places::building& place : m_places->all())
	{
		if (place.inside.size() < 2 || place.capacity == 0)
		{
			continue;
		}
		double infectious = 0;
		for (Agent* agent : place.inside)
		{
			if (agent->get_infection_state() != Agent::infection_state::INFECTED) continue;
			//someone in a bed is kept apart from the others, so they spread less
			infectious += agent->in_hospital() ? m_disease.hospital_spread : 1.0;
		}
		if (infectious <= 0)
		{
			continue;
		}
		//everyone in the place breathes the same air, so the risk does not depend on who stands where. In the open
		//air it disperses, which is why a crowded park is so much safer than a crowded room.
		double air = open_to_the_sky(place.type) ? m_disease.outdoor_multiplier : m_disease.indoor_multiplier;
		double chance = m_disease.infection_chance * air * infectious / place.capacity;
		for (Agent* agent : place.inside)
		{
			if (agent->get_infection_state() == Agent::infection_state::SUCEPTIBLE && rng::Chance(chance))
			{
				caught_it.push_back(agent->shared_from_this());
			}
		}
	}
}

void Infection::run_infection(Infection::infection_type type)
{
	std::vector<std::shared_ptr<Agent>> caught_it = {};
	if ((unsigned int)type & (unsigned int)Infection::infection_type::OUTDOORS)
	{
		spread_outdoors(caught_it);
	}
	if ((unsigned int)type & (unsigned int)Infection::infection_type::INDOORS)
	{
		spread_indoors(caught_it);
	}

	//last stage first, so that nobody moves through two stages in the same count
	update_recovered_vector();
	update_infected();
	update_infected_vector();

	m_infected_previous = m_infected_current;
	m_infected_current = update_latent_vector(caught_it);
}

const std::vector<Agent*>& Infection::get_sample(const Agent& target_agent)
{
	std::vector<Agent*>& sample = m_sample; //reused, to save making a new list every time
	sample.clear();
	std::pair<unsigned int, unsigned int> centre_point = target_agent.get_location();

	int reach = (int)std::ceil(m_disease.infection_radius);
	int min_x = (int)centre_point.first - reach;
	int max_x = (int)centre_point.first + reach + 1;
	int min_y = (int)centre_point.second - reach;
	int max_y = (int)centre_point.second + reach + 1;

	min_x = (min_x < 0) ? 0 : min_x;
	max_x = (max_x > (int)m_world->get_size()) ? m_world->get_size() : max_x;
	min_y = (min_y < 0) ? 0 : min_y;
	max_y = (max_y > (int)m_world->get_size()) ? m_world->get_size() : max_y;

	for (int i = min_x; i < max_x; i++)
	{
		for (int e = min_y; e < max_y; e++)
		{
			//everyone on a square is the same distance away
			if (get_distance(i, centre_point.first, e, centre_point.second) >= m_disease.infection_radius)
			{
				continue;
			}
			for (agent_body* body = m_world->pass_grid(i, e).first; body != nullptr; body = body->next_on_square)
			{
				if (body->health == Agent::infection_state::SUCEPTIBLE && body->inside == NOWHERE)
				{
					sample.push_back(body->agent);
				}
			}
		}
	}

	return sample;
}
