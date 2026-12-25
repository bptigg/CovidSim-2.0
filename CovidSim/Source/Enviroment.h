#pragma once

#include <vector>
#include <tuple>

#include <thread>
#include <mutex>

#include "Agent.h"
#include "Matrix.h"

#include "clock.h"
#include "weather.h"

#include "building_types.h"
#include "Public transport buildings/public_transport.h"

#include "Constants.h"


class Enviroment
{
public:
	//The people on one square, linked to each other in the order they arrived.
	struct Points
	{
		agent_body* first = nullptr;
		agent_body* last = nullptr;
	};

	CONSTANTS::DAY_OF_THE_WEEK& day = m_day;
	const int& time_of_day = m_time_of_day;
	//const double& weather_score = m_weather->weather_score;

	double min_weather_score;
	double max_weather_score;
private:
	void add_to_square(agent_body& body);
	void remove_from_square(agent_body& body);

	unsigned int m_grid_size = 0;
	unsigned int m_num_agents = 0;
	std::vector<std::shared_ptr<Agent>> m_agents = {}; //keeps everyone on the grid alive
	std::vector<agent_body> m_bodies = {}; //one for each of m_agents, in the same order
	std::vector<Points> grid = {}; //row by row

	//std::map<std::string, std::tuple<std::shared_ptr<public_building>, std::shared_ptr<hospital>, std::shared_ptr<house>, std::shared_ptr<education_building>>> m_building_id_table;

	std::map<TASK_CONSTANTS::public_building_type, std::map<std::string, std::shared_ptr<public_building>>> m_pbuilding_id_table;
	std::map<education_building::edu_type, std::map<std::string, std::shared_ptr<education_building>>> m_ebuilding_id_table;
	std::map<std::string, std::shared_ptr<hospital>> m_hospital_id_table;
	std::map<std::string, std::shared_ptr<house>> m_house_id_table;

	std::map<std::string, std::shared_ptr<public_transport>> m_public_transport_network;
	std::map<int, std::string> m_node_map;

	CONSTANTS::DAY_OF_THE_WEEK m_day;
	int m_time_of_day = 0; //minutes since midnight

	std::unique_ptr<world_clock> m_clk;
	std::unique_ptr<weather> m_weather;
public:
	Enviroment(unsigned int size, unsigned int num_agents, CONSTANTS::DAY_OF_THE_WEEK day, std::unique_ptr<world_clock> clk, std::unique_ptr<weather> weath);
	~Enviroment();
	void initilise_agent_location(const std::vector<std::shared_ptr<Agent>>& locations);

	std::map<std::string, std::shared_ptr<public_building>> return_public_list(TASK_CONSTANTS::public_building_type type) { return m_pbuilding_id_table[type]; }
	std::shared_ptr<house> return_house(std::string id) { return m_house_id_table[id]; }

	void edit_agent_location(const std::pair<unsigned int, unsigned int>& new_location, Agent& target_agent);
	//void update_public_building(int count, std::unique_ptr<public_buildings>& building); // will probably need to change 

	unsigned int get_size();
	const Points& pass_grid(unsigned int index_1, unsigned int index_2) const { return grid[index_1 * m_grid_size + index_2]; }

	unsigned int get_num_agents();

	//How many people the squares say are out in the town. Counting more than there are means the lists have been
	//tangled by someone moving without going through edit_agent_location.
	size_t count_out_and_about(size_t most_there_could_be) const;

	void update_world_clock();

	double get_weather_score();

	std::pair<std::string,std::pair<int, int>> return_building_id(int node) { return std::make_pair(m_node_map[node], m_public_transport_network[m_node_map[node]]->location); } //will have to change

};

