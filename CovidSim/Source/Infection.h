#pragma once

#include <vector>
#include <cmath>

#include "Agent.h"
#include "Enviroment.h"
#include "Random.h"
#include "Places.h"
#include "Scenario.h"

//How far a breath carries out of doors, told in squares of the grid: how many squares away to look each way from
//someone, and how likely it is that a person somewhere on one of those squares is within the infection radius of them.
struct outdoor_reach
{
	int squares = 0;
	double share = 0;
};
outdoor_reach reach_outdoors(double radius, uint32_t metres_per_square);

//How readily someone of this age catches it, and how much of it they pass on.
void set_by_age(Agent& agent, uint32_t age);

class Infection
{
private:
	disease_profile m_disease;
	double m_station_spread = 1;
	double m_prison_spread = 1;
	uint32_t m_metres_per_square = 50;
	std::shared_ptr<Enviroment> m_world = NULL;

	std::vector<std::shared_ptr<Agent>> infected_agents;
	std::vector<std::shared_ptr<Agent>> latent_agents;
	std::vector<std::shared_ptr<Agent>> recovered_agents;

	const Places* m_places = nullptr;
	std::vector<Agent*> m_sample;
	std::vector<double> m_cell_breath; // what is breathed out in each prison cell, reused like the list above
	std::vector<Agent*> m_just_caught_it;

	std::mutex m_infection_lock;

	unsigned int m_dead = 0;
	bool m_any_outsiders = false; // among those ill or once ill, whom the town's figures leave out
	unsigned int m_infected_previous = 0;
	unsigned int m_infected_current = 0;
public:
	enum class infection_type
	{
		OUTDOORS = 1, INDOORS = 2, EVERYWHERE = 3 //added together, so one call can do both
	};
public:
	Infection(std::shared_ptr<Enviroment> world, unsigned int starting_infected);
	~Infection();

	void run_infection(infection_type type);
	void set_disease(const disease_profile& disease) { m_disease = disease; }
	void set_square_size(uint32_t metres) { m_metres_per_square = metres; } //how much ground one grid square covers
	void set_station_spread(double times) { m_station_spread = times; }    //in a police station, instead of outside_the_home
	void set_prison_spread(double times) { m_prison_spread = times; }      //and in the prison
	void set_places(const Places* places) { m_places = places; } //where indoor spread happens; none by default

	//The people the run starts with, who are already infectious.
	void start_them_off(std::vector<std::shared_ptr<Agent>> infected);
	//Outsiders in the prison who start the run infectious too. Starting them off again keeps them.
	void start_outsiders_off(const std::vector<std::shared_ptr<Agent>>& infected);

	//Everyone who caught it the last time run_infection was called. They are still where they caught it.
	const std::vector<Agent*>& just_caught_it() const { return m_just_caught_it; }

	//for output
	const unsigned int num_sucept();
	const unsigned int num_latent();
	const unsigned int num_infected();
	const unsigned int num_recovered();
	const unsigned int num_dead() const { return m_dead; } // as all of these, of townspeople alone
	const unsigned int num_in_hospital() const;

	std::pair<unsigned int, unsigned int> get_infected_numbers();
private:
	void start_off(Agent& agent); // as one of the first cases
	unsigned int in_town(const std::vector<std::shared_ptr<Agent>>& list) const;

	double get_distance(const int x_1, const int x_2, const int y_1, const int y_2);

	void spread_outdoors(std::vector<std::shared_ptr<Agent>>& caught_it);
	void spread_indoors(std::vector<std::shared_ptr<Agent>>& caught_it);

	unsigned int update_latent_vector(std::vector<std::shared_ptr<Agent>> infected_vec);
	void update_infected_vector();
	
	void update_infected();
	void decide_outcome(Agent& agent); //recovery or death, at the end of the illness
	size_t band_for(const Agent& agent) const;
	void update_recovered_vector();

	//Everyone who could catch it from this agent: susceptible, outdoors, and no more than this many squares away
	const std::vector<Agent*>& get_sample(const Agent& target_agent, int reach);

};

