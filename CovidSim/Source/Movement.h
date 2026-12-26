#pragma once

#include <memory>
#include <cstring>

#include <unordered_map>
#include <map>

#include "Agent.h"
#include "Matrix.h"
#include "Random.h"

#include "Enviroment.h"
#include "Routes.h"


struct node
{
	std::pair<unsigned int, unsigned int> location;
	std::string building_id;

	int previous_node_num;
	int current_node_num;

	double g_cost, h_cost, f_cost;

	bool operator<(const node& node_2)
	{
		return f_cost < node_2.f_cost;
	}
};

struct path
{
	std::shared_ptr<node> start_node;
	std::vector<std::unique_ptr<node>> nodes;
	std::shared_ptr<node> end_node;
};

class Movement
{
private:
	unsigned int m_grid_size; 
	std::shared_ptr<Enviroment> m_world;
	const Routes& m_routes;
	uint32_t m_minute = 0;
	std::vector<Routes::heading> m_headings; //of each person, by number
	std::pair<unsigned int, unsigned int> m_making_for; //the square that whoever is moving is walking towards
	size_t m_left_the_roads = 0;

	std::shared_ptr<Matrix<int>> m_transport_matrix;
	std::shared_ptr<Matrix<int>> m_world_matrix;

	std::unordered_map<std::string, std::shared_ptr<path>> m_valid_paths;
	std::map<std::pair<int,int>, std::string> m_paths;
	std::unordered_map<std::string, std::string> m_active_paths;

public:
	Movement(unsigned int grid, std::shared_ptr<Enviroment> world, const Routes& routes); //which must outlast it
	void set_minute(uint32_t minute) { m_minute = minute; } //which decides who is pausing

	//Call it when a road closes or reopens: whoever is part of the way along a stretch of road finishes it, and everyone
	//else thinks again about the way from where they are.
	void roads_changed(const std::vector<std::shared_ptr<Agent>>& agents);
	size_t walks_over_open_ground() const { return m_left_the_roads; } //for some or all of the way, because a road was closed

	int update_agent(const std::shared_ptr<Agent>& target_agent, bool a_star = false, bool new_path = false, bool start = false, bool end = false);
	int update_agent(std::string target_agent, bool a_star = false, bool new_path = false, bool start = false, bool end = false);

private:
#pragma region TASK_MOVEMENT
	int a_star(node& start_node, node& end_node, std::shared_ptr<path> valid_path);

	int movement_planning(const std::shared_ptr<Agent>& target_agent);
	int get_nearest_node(std::pair<int, int> location);

	std::string find_pre_made_path(int start, int end);
	bool check_valid_path(std::string& path_id);

	std::pair<unsigned int, unsigned int> a_star_iterate(const std::shared_ptr<Agent>& target_agent, bool& finished, bool start);

	double get_distance(std::pair<int, int> first, std::pair<int, int> second) 
	{
		return std::sqrt(std::pow((second.first - first.first), 2) + std::pow((second.second - first.second), 2));
	}

	void get_f_cost(node& _node, node& _end_node);

	double partition(std::vector<node>& arr, int low, int high);
	double partition(std::vector<std::pair<double, int>>& arr, int low, int high);
	
	void quicksort(std::vector<node>& arr, int low, int high);
	void quicksort(std::vector<std::pair<double, int>>& arr, int low, int high);

#pragma endregion 
	std::pair<unsigned int, unsigned int> agent_random_walk(const std::shared_ptr<Agent>& target_agent);
	std::pair<unsigned int, unsigned int> agent_weighted_walk(const std::shared_ptr<Agent>& target_agent);

	bool turns_back(const Agent& target_agent, std::pair<unsigned int, unsigned int> next) const; //rather than go along a closed road
	std::pair<unsigned int, unsigned int> makes_for(const Agent& target_agent); //the square to walk towards this minute
	std::pair<unsigned int, unsigned int> agent_purposeful_walk(const std::shared_ptr<Agent>& target_agent);

	Matrix<double> generate_move_matrix(const std::shared_ptr<Agent>& target_agent);

	
};

