#include "Infection.h"

#include <algorithm>

//How widely people differ in how much they give off. A low figure means most people pass it to nobody and a few pass
//it to a great many, which is what was seen of COVID-19: something like a tenth of cases caused most of the spread.
//An assumption, and one that needs checking against real data.
const double SPREADERS_DIFFER = 0.4;

double Infection::get_distance(const int x_1, const int x_2, const int y_1, const int y_2)
{
	int delta_x = x_2 - x_1;
	int delta_y = y_2 - y_1;

	return std::sqrt(delta_x * delta_x + delta_y * delta_y);
}

void set_by_age(Agent& agent, uint32_t age)
{
	//Children catch it less readily than adults and pass on less of it, and the old catch it a little more readily.
	//The figures are from studies of COVID-19, where they were among the most argued over of all, and they are
	//assumptions here.
	agent.set_takes_in(age < 10 ? 0.4 : age < 20 ? 0.6 : age < 65 ? 1.0 : 1.1);
	agent.set_spreads_as(age < 10 ? 0.5 : age < 20 ? 0.85 : 1.0);
}

void Infection::start_off(Agent& agent)
{
	//they are already past the latent stage, so their illness is set up here rather than when it would have begun
	agent.set_infection_state(Agent::infection_state::INFECTED);
	agent.set_gives_off(rng::Long_tailed(SPREADERS_DIFFER, 1.0) * agent.spreads_as());
	agent.set_infected_time(0);
	agent.set_recovered_time(0);
	agent.set_recovery_time(rng::Normal_distribution(m_disease.infectious_mean, m_disease.infectious_sd));
	agent.set_needs_care(rng::Chance(m_disease.hospital_chance.chance[band_for(agent)] * agent.falls_ill()));
	agent.set_ready_for_care(false);
	agent.set_had_care(false);
}

void Infection::start_them_off(std::vector<std::shared_ptr<Agent>> infected)
{
	std::vector<std::shared_ptr<Agent>> outsiders;
	for (const std::shared_ptr<Agent>& agent : infected_agents)
	{
		if (agent->outsider() && agent->get_infection_state() == Agent::infection_state::INFECTED) outsiders.push_back(agent);
	}
	//the first cases need one too, since they never passed through the step above
	infected_agents = infected;
	for (std::shared_ptr<Agent>& agent : infected_agents) start_off(*agent);
	infected_agents.insert(infected_agents.end(), outsiders.begin(), outsiders.end());
}

void Infection::start_outsiders_off(const std::vector<std::shared_ptr<Agent>>& infected)
{
	for (const std::shared_ptr<Agent>& agent : infected)
	{
		start_off(*agent);
		infected_agents.push_back(agent);
		m_any_outsiders = true;
	}
}

unsigned int Infection::in_town(const std::vector<std::shared_ptr<Agent>>& list) const
{
	if (!m_any_outsiders) return (unsigned int)list.size();
	return (unsigned int)std::count_if(list.begin(), list.end(), [](const std::shared_ptr<Agent>& agent) { return !agent->outsider(); });
}

const unsigned int Infection::num_latent()
{
	return in_town(latent_agents);
}

const unsigned int Infection::num_infected()
{
	return in_town(infected_agents);
}

const unsigned int Infection::num_in_hospital() const
{
	unsigned int patients = 0;
	for (const std::shared_ptr<Agent>& agent : infected_agents)
	{
		patients += agent->in_hospital() && !agent->outsider() ? 1 : 0;
	}
	return patients;
}

const unsigned int Infection::num_recovered()
{
	return in_town(recovered_agents);
}

const unsigned int Infection::num_sucept()
{
	return m_world->get_num_agents() - num_latent() - num_infected() - num_recovered() - m_dead;
}


unsigned int Infection::update_latent_vector(std::vector<std::shared_ptr<Agent>> infected_vec)
{
	std::lock_guard<std::mutex> lock(m_infection_lock);

	unsigned int newly_infected = 0;
	m_just_caught_it.clear();
	for (auto& agent : infected_vec)
	{
		//the same agent is listed once for every infected person who passed it on this count
		if (agent->get_infection_state() != Agent::infection_state::SUCEPTIBLE)
		{
			continue;
		}
		agent->set_infection_state(Agent::infection_state::LATENT);
		agent->set_gives_off(rng::Long_tailed(SPREADERS_DIFFER, 1.0) * agent->spreads_as());
		agent->set_latent_time(rng::Random_number(m_disease.latent_min, m_disease.latent_max + 1));
		agent->set_recovery_time(rng::Normal_distribution(m_disease.infectious_mean, m_disease.infectious_sd));
		//clear the timers, as this may not be their first infection
		agent->set_infected_time(0);
		agent->set_recovered_time(0);
		latent_agents.push_back(agent);
		m_any_outsiders = m_any_outsiders || agent->outsider();
		m_just_caught_it.push_back(agent.get());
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
		agent->set_needs_care(rng::Chance(m_disease.hospital_chance.chance[band_for(*agent)] * agent->falls_ill()));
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
	double chance = m_disease.death_chance.chance[band_for(agent)] * agent.falls_ill();
	if (agent.needs_care() && !agent.had_care())
	{
		chance *= m_disease.death_without_care; //nobody could take them in
	}
	agent.set_needs_care(false);
	agent.set_ready_for_care(false);

	if (rng::Chance(std::min(1.0, chance)))
	{
		agent.set_infection_state(Agent::infection_state::DEAD);
		if (!agent.outsider()) m_dead++;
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

outdoor_reach reach_outdoors(double radius, uint32_t metres_per_square)
{
	//The squares looked at make a block just big enough to hold the circle a breath reaches. The chance is the
	//circle's share of the whole block, not of one square: charging everyone on nine squares for the share of one
	//counts the same ground nine times over. Where squares are small enough to need a block, two people on the same
	//one are charged as if they were anywhere in it: right on average, though too little for that pair.
	//A person near the edge of town is charged the same, and simply has fewer people around them.
	double across = (double)std::max(1u, metres_per_square);
	int squares = (int)std::lround(radius / across);
	double block = (2.0 * squares + 1) * across;
	return { squares, 3.14159265 * radius * radius / (block * block) };
}

void Infection::spread_outdoors(std::vector<std::shared_ptr<Agent>>& caught_it)
{
	//Out in the town there is no room to fill: a breath goes up and away. All that is left is the chance of being
	//close enough to someone, for long enough, to breathe their air before it thins. Two people somewhere on the
	//same square of the grid are only that close for a small part of a minute, and the bigger the square the
	//smaller that part is. How fast they are walking is not asked.
	const outdoor_reach reach = reach_outdoors(m_disease.infection_radius, m_metres_per_square);
	unsigned int num_infected = (unsigned int)infected_agents.size();
	for (unsigned int i = 0; i < num_infected; i++)
	{
		//people indoors breathe the air of their building instead, which spread_indoors looks after
		if (infected_agents[i]->get_infection_state() != Agent::infection_state::INFECTED || infected_agents[i]->get_inside() != NOWHERE)
		{
			continue;
		}
		double chance = m_disease.infection_chance * m_disease.outdoor_multiplier * m_disease.outside_the_home
			* infected_agents[i]->gives_off() * reach.share;
		const std::vector<Agent*>& sample = get_sample(*infected_agents[i], reach.squares);
		for (size_t e = 0; e < sample.size(); e++)
		{
			if (rng::Chance(std::min(1.0, chance * sample[e]->takes_in())))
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
		size_t here = place.inside.size();
		if (here < 2)
		{
			continue;
		}
		//What everyone in the place is putting into the air between them. People vary enormously in how much they
		//give off, and someone kept apart in a hospital bed gives off little of it to the room.
		double breath = 0;
		for (Agent* agent : place.inside)
		{
			if (agent->get_infection_state() != Agent::infection_state::INFECTED) continue;
			double how_much = 1.0;
			if (agent->in_a_bed()) how_much = m_disease.hospital_spread;
			else if (agent->keeping_apart() && place.is_a_home()) how_much = m_disease.isolation_spread;
			breath += agent->gives_off() * how_much;
		}
		if (breath <= 0)
		{
			continue;
		}
		breath *= place.air.activity;

		//Two ways to catch it. The air of the room, thinned by its size and its ventilation, which does not depend on
		//how many people are standing in it. And the air of whoever is close enough to talk to, which does, because
		//that is what decides the chance one of them is infectious. Out of doors there is no room to fill, so only
		//the second counts, and it counts for less.
		//Some places are not one room but many: a hospital is wards of a few beds. Someone in one of them breathes
		//the air of their own ward, and meets the people in it, not everybody in the building.
		size_t room = place.air.one_room_holds > 0 ? std::min((size_t)place.air.one_room_holds, here) : here;
		double all_breath = breath;
		if (room < here) breath *= (double)room / (double)here; //their share of the building's infectious people
		double shared = place.air.one_room_holds > 0
			? shared_air_of(place.air, (uint32_t)place.air.one_room_holds) : place.shared_air;
		double crowd = crowding_of(place.air, room, place.air.one_room_holds > 0 ? (uint32_t)room : place.built_for);
		double close_by = place.air.close * crowd / (double)room;
		//The scaling stands for the contacts the model does not draw. A car is like a home in having none: everyone in
		//it is in the model, and they are all in reach of one another.
		//A police station is one office that officers and those held share, with its own figure in place of the scaling.
		//The prison has its own figure too.
		double outside_the_home = place.is_a_home() || place.car ? 1.0
			: place.is_a_police_station() ? m_station_spread : place.is_a_prison() ? m_prison_spread : m_disease.outside_the_home;
		double in_a_room = m_disease.infection_chance * outside_the_home * breath;
		in_a_room *= open_to_the_sky(place.type) && !place.vehicle
			? m_disease.outdoor_multiplier * close_by
			: m_disease.indoor_multiplier * (shared + close_by);

		//Whoever works in a place of many rooms is not in any one of them all day: a nurse walks the whole ward
		//and breathes its air rather than one bay's. What they breathe is thinner, but there is more of it.
		double walking_about = in_a_room;
		if (place.air.one_room_holds > 0 && here > 0)
		{
			double everywhere = all_breath * place.air.activity;
			walking_about = m_disease.infection_chance * outside_the_home * everywhere
				* m_disease.indoor_multiplier * (place.shared_air + place.air.close * crowd / (double)here);
		}

		//Prisoners breathe their own cellmates' air for much of the day, and everyone else's for the rest of it, the
		//guards' among them. Guards are in no cell, and breathe as staff do anywhere.
		cell_sharing sharing{ 0, 0 };
		double prisoners = 0, guards = 0; // what each are giving off
		if (place.is_a_prison())
		{
			double scaled = m_disease.infection_chance * outside_the_home * m_disease.indoor_multiplier * place.air.activity;
			sharing = share_cell(place.air, place.built_for, place.shared_air, here);
			sharing.mate *= scaled;
			sharing.other *= scaled;
			m_cell_breath.clear();
			for (Agent* agent : place.inside)
			{
				if (agent->get_infection_state() != Agent::infection_state::INFECTED) continue;
				if (agent->cell() < 0)
				{
					guards += agent->gives_off();
					continue;
				}
				if ((size_t)agent->cell() >= m_cell_breath.size()) m_cell_breath.resize((size_t)agent->cell() + 1);
				m_cell_breath[(size_t)agent->cell()] += agent->gives_off();
				prisoners += agent->gives_off();
			}
		}

		for (Agent* agent : place.inside)
		{
			if (agent->get_infection_state() != Agent::infection_state::SUCEPTIBLE) continue;
			double chance = agent->working_here() ? walking_about : in_a_room;
			if (place.is_a_prison() && agent->cell() >= 0)
			{
				double cellmates = (size_t)agent->cell() < m_cell_breath.size() ? m_cell_breath[(size_t)agent->cell()] : 0;
				chance = IN_CELL * sharing.mate * cellmates + sharing.other * ((1 - IN_CELL) * prisoners + guards);
			}
			if (rng::Chance(chance * agent->takes_in()))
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

const std::vector<Agent*>& Infection::get_sample(const Agent& target_agent, int reach)
{
	std::vector<Agent*>& sample = m_sample; //reused, to save making a new list every time
	sample.clear();
	std::pair<unsigned int, unsigned int> centre_point = target_agent.get_location();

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
			//Everyone on a square counts as being on the same ground; how likely they are to be close enough to
			//each other while they are there is worked out once, in spread_outdoors.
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
