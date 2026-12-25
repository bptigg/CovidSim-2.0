#include "Enviroment.h"

Enviroment::Enviroment(unsigned int size, unsigned int num_agents, CONSTANTS::DAY_OF_THE_WEEK day, std::unique_ptr<world_clock> clk, std::unique_ptr<weather> weath)
{
	m_grid_size = size;
	m_num_agents = num_agents;
	m_day = day;
	grid.resize((size_t)m_grid_size * m_grid_size);

	m_clk = std::move(clk);
	m_clk->set_up_clock(m_day);

	m_weather = std::move(weath);
	m_weather->update_weather();

	min_weather_score = std::sqrt(std::pow(WEATHER_MODIFERS::HEAVY_RAIN, 2) + std::pow(WEATHER_MODIFERS::COLD, 2) + std::pow(WEATHER_MODIFERS::STRONG_WIND, 2));
	max_weather_score = std::sqrt(std::pow(WEATHER_MODIFERS::CLEAR, 2) + std::pow(WEATHER_MODIFERS::HOT, 2) + std::pow(WEATHER_MODIFERS::CALM, 2));
	
}

Enviroment::~Enviroment()
{
}

void Enviroment::add_to_square(Agent& agent)
{
	std::pair<unsigned int, unsigned int> location = agent.get_location();
	Points& square = grid[location.first * m_grid_size + location.second];

	agent.previous_on_square = square.last;
	agent.next_on_square = nullptr;
	(square.last ? square.last->next_on_square : square.first) = &agent;
	square.last = &agent;
}

void Enviroment::remove_from_square(Agent& agent)
{
	std::pair<unsigned int, unsigned int> location = agent.get_location();
	Points& square = grid[location.first * m_grid_size + location.second];

	(agent.previous_on_square ? agent.previous_on_square->next_on_square : square.first) = agent.next_on_square;
	(agent.next_on_square ? agent.next_on_square->previous_on_square : square.last) = agent.previous_on_square;
}

void Enviroment::initilise_agent_location(const std::vector<std::shared_ptr<Agent>>& locations)
{
	m_agents = locations;
	for (auto& agent : m_agents)
	{
		add_to_square(*agent);
	}
}

void Enviroment::edit_agent_location(const std::pair<unsigned int, unsigned int>& new_location, Agent& target_agent)
{
	remove_from_square(target_agent);
	target_agent.set_location(new_location);
	add_to_square(target_agent);
}

//void Enviroment::update_public_building(int count, std::unique_ptr<public_buildings>& p_building)
//{
//	std::pair<int, int> hours = p_building->get_opening_hours(m_day);
//	if ((count < hours.first || count > hours.second) && p_building->closed == false)
//	{
//		p_building->modify_closed(true);
//	}
//	else if (p_building->closed == true)
//	{
//		p_building->modify_closed(false);
//	}
//}

unsigned int Enviroment::get_size()
{
	return m_grid_size;
}

unsigned int Enviroment::get_num_agents()
{
	return m_num_agents;
}

void Enviroment::update_world_clock()
{
	if (m_clk->update_clock() == true)
	{
		m_day = m_clk->day;
	}
	m_time_of_day = m_clk->day_count;
}

double Enviroment::get_weather_score()
{
	return m_weather->weather_score;
}
