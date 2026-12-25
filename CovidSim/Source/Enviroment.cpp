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
	//hand everyone their own body back, as they may outlive the town
	for (auto& agent : m_agents)
	{
		agent->m_own_body = *agent->m_body;
		agent->m_own_body.next_on_square = nullptr;
		agent->m_own_body.previous_on_square = nullptr;
		agent->m_body = &agent->m_own_body;
	}
}

void Enviroment::add_to_square(agent_body& body)
{
	Points& square = grid[(size_t)body.x * m_grid_size + body.y];

	body.previous_on_square = square.last;
	body.next_on_square = nullptr;
	(square.last ? square.last->next_on_square : square.first) = &body;
	square.last = &body;
}

void Enviroment::remove_from_square(agent_body& body)
{
	Points& square = grid[(size_t)body.x * m_grid_size + body.y];

	(body.previous_on_square ? body.previous_on_square->next_on_square : square.first) = body.next_on_square;
	(body.next_on_square ? body.next_on_square->previous_on_square : square.last) = body.previous_on_square;
}

void Enviroment::initilise_agent_location(const std::vector<std::shared_ptr<Agent>>& locations)
{
	if (m_agents.empty() == false)
	{
		Log::error("THIS TOWN ALREADY HAS ITS PEOPLE", __FILE__, __LINE__);
		return;
	}
	m_agents = locations;
	m_bodies.reserve(m_agents.size()); //the squares point at the bodies, so they must never move
	for (auto& agent : m_agents)
	{
		m_bodies.push_back(*agent->m_body);
		agent->m_body = &m_bodies.back();
		add_to_square(m_bodies.back());
	}
}

void Enviroment::edit_agent_location(const std::pair<unsigned int, unsigned int>& new_location, Agent& target_agent)
{
	agent_body& body = *target_agent.m_body;
	remove_from_square(body);
	body.x = new_location.first;
	body.y = new_location.second;
	add_to_square(body);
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

size_t Enviroment::count_out_and_about(size_t most_there_could_be) const
{
	size_t counted = 0;
	for (const Points& square : grid)
	{
		for (const agent_body* body = square.first; body != nullptr; body = body->next_on_square)
		{
			if (++counted > most_there_could_be) return counted; //a loop in the list, so stop before it runs for ever
		}
	}
	return counted;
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
