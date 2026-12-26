#include "Movement.h"

#include "Places.h"

int Movement::update_agent(const std::shared_ptr<Agent>& target_agent, bool a_star, bool new_path, bool start, bool end)
{
	int result = 0;
	Agent::task_state mode = target_agent->get_task_state();
	std::pair<unsigned int, unsigned int> new_location;

	switch (mode)
	{
	case Agent::task_state::IDLE:
		m_making_for = target_agent->get_location();
		new_location = agent_random_walk(target_agent);
		break;
	case Agent::task_state::TRANSIT:
		if (a_star == false)
		{
			new_location = m_routes.pace().with_purpose ? agent_purposeful_walk(target_agent) : agent_weighted_walk(target_agent);
			std::pair<unsigned int, unsigned int> location;
			if (start == true)
			{
				location = m_valid_paths[m_active_paths[target_agent->agent_id]]->start_node->location;
			}
			else if (end == true)
			{
				location = target_agent->get_task_location();
			}

			if (new_location == location)
			{
				result = 3;
			}
			
		}
		else if(new_path == true)
		{
			result = movement_planning(target_agent);
			if (result == 1 || result == 2)
			{
				target_agent->modify_permission();
				target_agent->set_target_location(m_valid_paths[m_active_paths[target_agent->agent_id]]->start_node->location);
				target_agent->modify_permission();
			}
		}
		else
		{
			bool end = false;
			//new_location = a_star_iterate(target_agent, end);
			if (end == true)
			{
				result = 4;
				target_agent->modify_permission();
				target_agent->set_target_location(target_agent->get_task_location());
				target_agent->modify_permission();
			}
		}
		break;
	case Agent::task_state::ACTIVE:
		break;
	default:
		break;
	}

	if ((mode == Agent::task_state::IDLE || mode == Agent::task_state::TRANSIT) && (a_star == false || new_path == false))
	{
		if (a_star == false && turns_back(*target_agent, new_location)) new_location = target_agent->get_location();
		m_world->edit_agent_location(new_location, *target_agent);
	}

	return result;
}

int Movement::update_agent(std::string target_agent, bool a_star, bool new_path, bool start, bool end)
{
	return 0;
}

int Movement::a_star(node& start_node, node& end_node, std::shared_ptr<path> valid_path)
{
	std::vector<node> closed_list;
	std::vector<node> open_list;

	start_node.g_cost = 0;
	get_f_cost(start_node, end_node);
	open_list.push_back(start_node);

	bool path_found = false;
	bool no_path_found = false;
	bool max_path_length = false;

	int run = 0;

	while (!path_found)
	{
		quicksort(open_list, 0, open_list.size() - 1);
		
		for (int i = 0; i < m_transport_matrix->get_row_size(); i++)
		{
			if (i == open_list.begin()->current_node_num) { continue; }
			int g_cost = (*m_transport_matrix)(open_list.begin()->current_node_num, i);
			if (g_cost != 0)
			{
				node temp_node;
				temp_node.g_cost = g_cost;
				std::pair<std::string, std::pair<int, int>> node_info = m_world->return_building_id(i);
				temp_node.building_id = node_info.first;
				temp_node.location = node_info.second;
				get_f_cost(temp_node, end_node);

				bool skip = true;
				for (int e = 0; e < open_list.size(); e++)
				{
					if (open_list[e].current_node_num == i)
					{
						skip = open_list[e] < temp_node;
						break;
					}
				}

				if (!skip)
				{
					bool add_to_open = false;
					for (int e = 0; e < closed_list.size(); e++)
					{
						if (closed_list[e].current_node_num == i)
						{
							add_to_open = closed_list[e].f_cost < temp_node.f_cost;
						}
					}
					if (add_to_open)
					{
						temp_node.current_node_num = i;
						temp_node.previous_node_num = open_list.begin()->current_node_num;
						open_list.push_back(temp_node);
					}
				}
			}
		}
		closed_list.push_back(open_list[0]);
		open_list.erase(open_list.begin());

		if (closed_list[-1].current_node_num == end_node.current_node_num)
		{
			path_found = true;
		}

		no_path_found = false;
		if (open_list.size() == 0)
		{
			Log::warning("NO VALID PATH FOUND");
			path_found = true;
			no_path_found = true;
		}

		if (run == CONSTANTS::MAX_PATH_LENGTH)
		{
			Log::info("REACHED MAX PATH LENGTH");
			path_found = true;
			max_path_length = true;
		}
	}

	if (path_found && !no_path_found)
	{
		path_found = false;
		no_path_found = false;
		valid_path->start_node = std::make_shared<node>(start_node);
		valid_path->end_node = std::make_shared<node>(end_node);

		int node_num = closed_list[-1].current_node_num;
		int index = 0;

		while (!(path_found && no_path_found))
		{
			for (int i = closed_list.size() - 1; i >= 0; i--)
			{
				if (closed_list[i].current_node_num == node_num)
				{
					valid_path->nodes.insert(valid_path->nodes.begin() + index, std::make_unique<node>(closed_list[i]));
					node_num = closed_list[i].previous_node_num;

					if (closed_list[i].current_node_num == start_node.current_node_num)
					{
						path_found = true;
					}

					break;
				}
				else if(i == 0)
				{
					no_path_found = true;
				}
			}
		}

		if (no_path_found == true)
		{
			Log::info("NO PATH FOUND");
			return 0;
		}

		
	}

	if (no_path_found)
	{
		Log::info("NO PATH FOUND");
		return 0;
	}
	else if (path_found && !max_path_length)
	{
		return 1;
	}
	else if (path_found && max_path_length)
	{
		return 2;
	}
	
	return 0;
}

int Movement::movement_planning(const std::shared_ptr<Agent>& target_agent)
{
	int start = get_nearest_node(target_agent->get_location());
	int end = get_nearest_node(target_agent->get_target_location());
	std::string path_id = find_pre_made_path(start, end);
	bool valid_path = false;
	if (path_id != "")
	{
		valid_path = check_valid_path(path_id);
	}
	else
	{
		valid_path = false;
	}
	
	if (valid_path == false)
	{
		node start_node;
		start_node.current_node_num = start;
		start_node.building_id = m_world->return_building_id(start).first;

		node end_node;
		end_node.current_node_num = end;
		end_node.building_id = m_world->return_building_id(end).first;

		std::shared_ptr<path> a_star_path(new path);

		int result = 0;
		result = a_star(start_node, end_node, a_star_path); 

		if (result == 0)
		{
			return 0;
		}
		else if (result == 1)
		{
			const void* address = (const void*)a_star_path.get();
			std::stringstream ss;
			ss << address;
			std::string id = ss.str();

			m_paths[std::make_pair(start, end)] = id;
			m_valid_paths[id] = a_star_path;
			m_active_paths[target_agent->agent_id] = id;

			return 1;
		}
		else if (result == 2)
		{
			const void* address = (const void*)a_star_path.get();
			std::stringstream ss;
			ss << address;
			std::string id = ss.str();

			m_paths[std::make_pair(start, a_star_path->end_node->current_node_num)] = id;
			m_valid_paths[id] = a_star_path;
			m_active_paths[target_agent->agent_id] = id;

			return 2;
		}
	}
	else
	{
		m_active_paths[target_agent->agent_id] = path_id;
		return 1;
	}
	
	return 0;

}

int Movement::get_nearest_node(std::pair<int, int> location)
{
	std::vector<std::pair<double, int>> distance_vec;
	for (int i = 0; i < m_transport_matrix->get_row_size(); i++)
	{
		distance_vec.push_back(std::make_pair(get_distance(location, m_world->return_building_id(i).second), i));
	}
	quicksort(distance_vec, 0, distance_vec.size());
	return distance_vec[0].second;
}

std::string Movement::find_pre_made_path(int start, int end)
{
	return m_paths[std::make_pair(start, end)];
}

bool Movement::check_valid_path(std::string& path_id)
{
	std::shared_ptr<path> trial_path = m_valid_paths[path_id];
	
	//assume start node and end node have already been checked to see if they're open
	for (int i = 0; i < trial_path->nodes.size() - 1 ; i++)
	{
		if ((*m_transport_matrix)(trial_path->nodes[i]->current_node_num, trial_path->nodes[i + 1]->current_node_num) != 0)
		{
			continue;
		}
		else
		{
			char* message;
			std::string s_message = "PATH " + path_id + " NO LONGER VALID";
			message = &s_message[0];
			Log::info(message);

			m_valid_paths.erase(path_id);
			m_paths.erase(std::make_pair(trial_path->nodes[0]->current_node_num, trial_path->nodes[-1]->current_node_num));

			return false;
		}

	}
	return true;
}

std::pair<unsigned int, unsigned int> Movement::a_star_iterate(const std::shared_ptr<Agent>& target_agent, bool& finished, bool start)
{
	if (start == false)
	{

	}
	return { 0,0 };
}

Movement::Movement(unsigned int grid, std::shared_ptr<Enviroment> world, const Routes& routes)
	:m_grid_size(grid), m_world(world), m_routes(routes)
{
}

void Movement::get_f_cost(node& _node, node& _end_node)
{
	_node.h_cost = get_distance(_node.location, _end_node.location);
	_node.f_cost = _node.g_cost + _node.h_cost;
}

double Movement::partition(std::vector<node>& arr, int low, int high)
{
	int random_pivot = rng::Random_number(low, high);
	node temp = arr[high];
	arr[high] = arr[random_pivot];
	arr[random_pivot] = temp;

	double pivot = arr[high].f_cost;

	int l = low - 1;

	for (int h = low; h <= high - 1; h++)
	{
		if (arr[h].f_cost <= pivot)
		{
			l++;
			node temp = arr[h];
			arr[h] = arr[l];
			arr[l] = temp;
		}
	}
	temp = arr[high];
	arr[high] = arr[l + 1];
	arr[l + 1] = temp;
	return(l + 1);
}

void Movement::quicksort(std::vector<node>& arr, int low, int high)
{
	if (low < high)
	{
		int pivot = partition(arr, low, high);
		quicksort(arr, low, pivot - 1);
		quicksort(arr, pivot + 1, high);
	}
}

double Movement::partition(std::vector<std::pair<double, int>>& arr, int low, int high)
{
	int random_pivot = rng::Random_number(low, high);
	std::pair<double, int> temp = arr[high];
	arr[high] = arr[random_pivot];
	arr[random_pivot] = temp;

	double pivot = arr[high].first;

	int l = low - 1;

	for (int h = low; h <= high - 1; h++)
	{
		if (arr[h].first <= pivot)
		{
			l++;
			std::pair<double, int> temp = arr[h];
			arr[h] = arr[l];
			arr[l] = temp;
		}
	}
	temp = arr[high];
	arr[high] = arr[l + 1];
	arr[l + 1] = temp;
	return(l + 1);
}

void Movement::quicksort(std::vector<std::pair<double, int>>& arr, int low, int high)
{
	if (low < high)
	{
		int pivot = partition(arr, low, high);
		quicksort(arr, low, pivot - 1);
		quicksort(arr, pivot + 1, high);
	}
}

std::pair<unsigned int, unsigned int> Movement::agent_random_walk(const std::shared_ptr<Agent>& target_agent)
{
	unsigned int direction = rng::Random_number(0, 4);
	std::pair<unsigned int, unsigned int> location = target_agent->get_location();
	int x = location.first;
	int y = location.second;
	switch (direction)
	{
	case 0:
		if (x >= m_grid_size-1)
		{
			x = x - 1;
			direction = 1;
			break;
		}
		x = x + 1;
		direction = 0;
		break;
	case 1:
		if (x <= 0)
		{
			x = x + 1;
			direction = 0;
			break;
		}
		x = x - 1;
		direction = 1;
		break;
	case 2:
		if (y >= m_grid_size-1)
		{
			y = y - 1;
			direction = 3;
			break;
		}
		y = y + 1;
		direction = 2;
		break;
	case 3:
		if (y <= 0)
		{
			y = y + 1;
			direction = 2;
			break;
		}
		y = y - 1;
		direction = 3;
		break;
	default:
		break;
	}

	return std::make_pair(x, y);
}

std::pair<unsigned int, unsigned int> Movement::agent_weighted_walk(const std::shared_ptr<Agent>& target_agent)
{
	Matrix<double> weighted_move(1, 4, 0);
	weighted_move = generate_move_matrix(target_agent);

	unsigned int direction = rng::Discrete_distribution(weighted_move(0), 1)[0];
	std::pair<unsigned int, unsigned int> location = target_agent->get_location();
	int x = location.first;
	int y = location.second;
	switch (direction)
	{
	case 0:
		if (x >= m_grid_size - 1)
		{
			x = x - 1;
			direction = 1;
			break;
		}
		x = x + 1;
		direction = 0;
		break;
	case 1:
		if (x <= 0)
		{
			x = x + 1;
			direction = 0;
			break;
		}
		x = x - 1;
		direction = 1;
		break;
	case 2:
		if (y >= m_grid_size - 1)
		{
			y = y - 1;
			direction = 3;
			break;
		}
		y = y + 1;
		direction = 2;
		break;
	case 3:
		if (y <= 0)
		{
			y = y + 1;
			direction = 2;
			break;
		}
		y = y - 1;
		direction = 3;
		break;
	default:
		break;
	}

	return std::make_pair(x, y);
}

std::pair<unsigned int, unsigned int> Movement::makes_for(const Agent& target_agent)
{
	auto [x, y] = target_agent.get_location();
	auto [end_x, end_y] = target_agent.get_target_location();
	if (target_agent.number() >= m_headings.size()) m_headings.resize((size_t)target_agent.number() + 1);
	Routes::heading& remembered = m_headings[target_agent.number()];
	m_making_for = m_routes.walk_towards(x, y, end_x, end_y, remembered);
	m_left_the_roads += remembered.has_left_the_roads();
	return m_making_for;
}

//Whoever wanders does not wander along a closed road. The way they were told goes along one only if they are finishing the
//stretch they were on when it closed, or are hemmed in, and then it is straight ahead.
bool Movement::turns_back(const Agent& target_agent, std::pair<unsigned int, unsigned int> next) const
{
	auto [x, y] = target_agent.get_location();
	if (!m_routes.along_a_closed_road(x, y, next.first, next.second)) return false;
	auto [to_x, to_y] = m_making_for;
	bool straight_ahead = x == to_x || y == to_y;
	bool nearer = std::abs((int)to_x - (int)next.first) + std::abs((int)to_y - (int)next.second) < std::abs((int)to_x - (int)x) + std::abs((int)to_y - (int)y);
	return !(straight_ahead && nearer);
}

void Movement::roads_changed(const std::vector<std::shared_ptr<Agent>>& agents)
{
	for (const std::shared_ptr<Agent>& agent : agents)
	{
		if (agent->number() >= m_headings.size()) continue;
		auto [x, y] = agent->get_location();
		auto [end_x, end_y] = agent->get_target_location();
		bool walking = agent->get_inside() == NOWHERE && agent->get_task_state() == Agent::task_state::TRANSIT;
		Routes::heading& remembered = m_headings[agent->number()];
		if (!walking || !m_routes.finishes_the_stretch(x, y, end_x, end_y, remembered)) remembered = Routes::heading();
	}
}

//One square nearer, across or up, or nowhere if this is their minute to pause. Which of the two is drawn by how far there
//is to go each way, so that people keep roughly to a straight line without all treading the same one.
std::pair<unsigned int, unsigned int> Movement::agent_purposeful_walk(const std::shared_ptr<Agent>& target_agent)
{
	auto [x, y] = target_agent->get_location();
	auto [to_x, to_y] = makes_for(*target_agent);
	if (m_routes.pace().pausing(m_minute, target_agent->number())) return { x, y };
	unsigned int across = x < to_x ? to_x - x : x - to_x, up = y < to_y ? to_y - y : y - to_y;
	if (across + up == 0) return { x, y };
	bool go_across = up == 0 || (across > 0 && rng::Chance((double)across / (across + up)));
	if (go_across) x < to_x ? x++ : x--;
	else y < to_y ? y++ : y--;
	return { x, y };
}

//How likely the agent is to step each way: mostly towards where it is going, with a little wandering so that a crowd
//does not walk in a single line. Direction 0 is x + 1, 1 is x - 1, 2 is y + 1 and 3 is y - 1.
Matrix<double> Movement::generate_move_matrix(const std::shared_ptr<Agent>& target_agent)
{
	const double WANDER = 0.1; //of the pull towards the target

	Matrix<double> move_matrix(1, 4, 0);
	std::pair<unsigned int, unsigned int> location = target_agent->get_location();
	std::pair<unsigned int, unsigned int> target = makes_for(*target_agent);

	double to_x = (double)target.first - (double)location.first;
	double to_y = (double)target.second - (double)location.second;
	double across = std::abs(to_x);
	double up = std::abs(to_y);

	if (across + up == 0)
	{
		//already there, so no direction is any better than another
		for (int i = 0; i < 4; i++)
		{
			move_matrix(0, i) = 0.25;
		}
		return move_matrix;
	}

	move_matrix(0, 0) = to_x > 0 ? across : across * WANDER;
	move_matrix(0, 1) = to_x < 0 ? across : across * WANDER;
	move_matrix(0, 2) = to_y > 0 ? up : up * WANDER;
	move_matrix(0, 3) = to_y < 0 ? up : up * WANDER;
	return move_matrix;
}
