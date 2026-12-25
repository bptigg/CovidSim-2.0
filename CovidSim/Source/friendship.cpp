#include "friendship.h"

#include <algorithm>

void friendship::update_friendship_network()
{
	auto add_friend = [this](int agent, int new_friend)
	{
		std::vector<int>& known = m_friendship_network[agent];
		if (std::find(known.begin(), known.end(), new_friend) == known.end())
		{
			known.push_back(new_friend);
			matrix_updated = true;
		}
	};

	for (auto& [id, index] : m_agents_index)
	{
		for (auto& friend_id : m_agents[id]->friends)
		{
			//friendship goes both ways, even if only one of them has listed it
			int friend_index = m_agents_index[friend_id];
			add_friend(index, friend_index);
			add_friend(friend_index, index);
		}
	}
	identify_friendship_triangle();
}

void friendship::make_friends(std::string agent_1, std::string agent_2)
{
	if (friend_check(m_agents[agent_1]->extrovert, m_agents[agent_2]->extrovert))
	{
		m_agents_triangles.erase(std::make_pair(agent_1, agent_2));
		
		bool agent_2_done = false;

		while (m_agents[agent_1]->edit == false)
		{
			if (m_agents[agent_2]->edit != false)
			{
				m_agents[agent_2]->modify_permission();
				m_agents[agent_2]->friends.push_back(agent_2);
				agent_2_done = true;
				m_agents[agent_2]->modify_permission();
			}
		}
		m_agents[agent_1]->modify_permission();
		m_agents[agent_1]->friends.push_back(agent_2);
		m_agents[agent_1]->modify_permission();

		if (agent_2_done != true)
		{
			while (m_agents[agent_2]->edit == false);
			m_agents[agent_2]->modify_permission();
			m_agents[agent_2]->friends.push_back(agent_2);
			m_agents[agent_2]->modify_permission();
		}
	}
}

void friendship::identify_friendship_triangle()
{
	m_skip = true;

	if (matrix_updated == true)
	{
		//any two friends of the same agent have that agent in common
		std::map<std::pair<int, int>, int> in_common;
		for (auto& known : m_friendship_network)
		{
			for (size_t i = 0; i < known.size(); i++)
			{
				for (size_t e = i + 1; e < known.size(); e++)
				{
					in_common[std::minmax(known[i], known[e])]++;
				}
			}
		}

		m_agents_triangles.clear();
		for (auto& [pair, amount] : in_common)
		{
			std::string target_a = m_agents_index_ref[pair.first];
			std::string final_a = m_agents_index_ref[pair.second];
			m_agents_triangles[std::make_pair(target_a, final_a)] = std::make_shared<open_triad>(target_a, final_a, amount);
		}
	}
	matrix_updated = false;
	m_skip = false;
}


std::vector<std::string> friendship::get_friends(std::pair<std::string, std::string> key ,int limit)
{
	std::vector<std::string> friends;
	std::shared_ptr<open_triad> connections = m_agents_triangles[key];

	std::vector<int> random_sample = {};
	int amount = rng::Random_number(0, (m_agents[connections->m_target_agent]->friends.size() < limit) ? m_agents[connections->m_target_agent]->friends.size() : CONSTANTS::MAX_INVITES);
	for (int i = 0; i < amount; i++)
	{
		random_sample.push_back(rng::Random_number(0, m_agents[connections->m_target_agent]->friends.size(), random_sample));
		friends.push_back(m_agents[connections->m_target_agent]->friends[random_sample[i]]);
	}

	random_sample = {};
	amount = rng::Random_number(0, (m_agents[connections->m_final_agent]->friends.size() < limit) ? m_agents[connections->m_final_agent]->friends.size() : CONSTANTS::MAX_INVITES);
	for (int i = 0; i < amount; i++)
	{
		random_sample.push_back(rng::Random_number(0, m_agents[connections->m_final_agent]->friends.size(), random_sample));
		friends.push_back(m_agents[connections->m_final_agent]->friends[random_sample[i]]);
	}
	
	return friends;
}

bool friendship::friend_check(double agent_1, double agent_2)
{
	double weight = (agent_1 + agent_2) / 2;
	return rng::Discrete_distribution({ 1 - weight, weight });
}

std::pair<std::pair<std::string, std::string>, std::vector<std::string>> friendship::get_viable_pairing(int min_value, std::pair<std::string, std::string> optional_key)
{
	std::pair<std::pair<std::string, std::string>, std::vector<std::string>> viable_pairing;
	
	if (optional_key.first == "")
	{
		bool pairing = false;
		int position = 0;
		std::vector<int> used = {};
		while (pairing == false)
		{
			position = rng::Random_number(0, m_agents_triangles.size(), used);
			used.push_back(position);

			int i = 0;
			for (auto it = m_agents_triangles.begin(); it != m_agents_triangles.end(); it++)
			{
				if (i == position)
				{
					if (it->second->m_amount >= min_value)
					{
						pairing = true;
						viable_pairing = { it->first, get_friends(it->first) };
						break;
					}
					break;
				}
				i++;
			}
		}
	}
	else
	{
		viable_pairing = { optional_key, get_friends(optional_key) };
	}

	return viable_pairing;
}

friendship::friendship(std::vector<std::shared_ptr<Agent>> agent_vec)
{
	int i = 0;
	for (i = 0; i < agent_vec.size(); i++)
	{
		m_agents[agent_vec[i]->agent_id] = agent_vec[i];
		m_agents_index_ref[i] = agent_vec[i]->agent_id;
		m_agents_index[agent_vec[i]->agent_id] = i;
	}

	m_friendship_network.resize(agent_vec.size());
}
