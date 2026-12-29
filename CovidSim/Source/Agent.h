#pragma once
#include <iostream>
#include <memory>
#include <tuple>
#include <vector>
#include <mutex>

#include "Random.h"
#include "Log.h"

class Agent;

//The few facts about an agent that are needed every minute. Enviroment keeps everyone's side by side in one block of
//memory, because reading them from the much larger Agent objects is several times slower in a big town.
struct agent_body
{
	enum class infection_state : unsigned char;
	enum class task_state : unsigned char;

	int x = 0;
	int y = 0;
	agent_body* next_on_square = nullptr;
	agent_body* previous_on_square = nullptr;
	Agent* agent = nullptr;
	infection_state health{};
	float gives_off = 1.0f;   // how much this person puts into the air, drawn when they catch it
	float takes_in = 1.0f;    // how readily they catch it, which depends on their age
	float spreads_as = 1.0f;  // and how much of it they pass on, which depends on their age too
	float lets_out = 1.0f;    // how much of that gets past what they are wearing over their face
	float lets_in = 1.0f;     // and how much of what they would breathe in does; a vaccine lowers this too
	float falls_ill = 1.0f;   // how likely they are to be badly ill, next to someone with no vaccine
	bool keeping_apart = false; // feels ill, and is staying out of the way of the people they live with
	task_state task{};
	bool needs_care = false;      //this illness is bad enough to need a hospital bed
	bool ready_for_care = false;  //and far enough along that they should be taken in
	bool in_care = false;         //they are in a hospital bed now
	bool had_care = false;        //they were in one at some point during this illness
	bool hurt = false;            //by crime, and off work until they are better
	bool hurt_needs_bed = false;
	bool in_injury_bed = false;   //they are in a hospital bed for it, and not for an illness

	int inside = -1;              //which place, or -1 when out in the town
	uint32_t inside_position = 0; //where in that place's list, so leaving is quick
	bool inside_as_staff = false; //they are working there, rather than visiting
};

enum class agent_body::infection_state : unsigned char
{
	SUCEPTIBLE = 0, LATENT, INFECTED, REMOVED, DEAD
};

enum class agent_body::task_state : unsigned char
{
	IDLE = 0, TRANSIT, ACTIVE
};

class Agent : public std::enable_shared_from_this<Agent>
{
public:
	using infection_state = agent_body::infection_state;
	using task_state = agent_body::task_state;
private:
	friend class Enviroment; //moves the body in and out of its own storage
	agent_body m_own_body; //used while the agent is not in a town
	agent_body* m_body = &m_own_body;

	int m_target_x = 0;
	int m_target_y = 0;

	int m_task_x = 0;
	int m_task_y = 0;

	int m_age = 0;
	double m_extrovert = 0;

	unsigned int m_latent_time = 0;
	unsigned int m_infected_time = 0;
	unsigned int m_revovery_time = 0;
	unsigned int m_recovered_time = 0;

	std::string m_house_id;
	std::string m_task_id;
	std::string m_work_id;

	std::string m_agent_id;
	uint32_t m_number = 0;
	bool m_outsider = false; //not kept in agent_body, which must stay small
	int m_cell = -1;         //nor this

	bool m_edit = true;
	std::mutex edit_permission;

public:
#pragma region FINITE_STATE_MACHINE
	//class finite_state_machine;
#pragma endregion
public:

	Agent();
	//Someone in the prison from outside the town. Nothing is drawn for them, so making them changes nobody's luck.
	struct outsider_tag {};
	Agent(outsider_tag, uint32_t number, int age);
	bool outsider() const { return m_outsider; }
	//The prison cell they sleep in, or -1 for anyone who has none.
	int cell() const { return m_cell; }
	void set_cell(int cell) { m_cell = cell; }
	Agent(const Agent&) = delete;
	Agent& operator=(const Agent&) = delete;
	~Agent();

	infection_state get_infection_state() const { return m_body->health; }
	void set_infection_state(infection_state state) { m_body->health = state; }

	unsigned int get_latent_time();
	void set_latent_time(unsigned int time);

	unsigned int get_infected_time();
	void set_infected_time(unsigned int time);

	unsigned int get_recovery_time();
	void set_recovery_time(unsigned int time);

	unsigned int get_recoverd_time();
	void set_recovered_time(unsigned int time);

	//Looked after by Places; use its enter and leave rather than setting these.
	int get_inside() const { return m_body->inside; }
	void set_inside(int building, uint32_t position, bool as_staff)
	{
		m_body->inside = building;
		m_body->inside_position = position;
		m_body->inside_as_staff = as_staff;
	}
	bool working_here() const { return m_body->inside_as_staff; }

	//Whether this illness needs a hospital bed, and how far that has got. Infection sets these; Places sets in_care
	//when they go in and out.
	bool needs_care() const { return m_body->needs_care; }
	void set_needs_care(bool needs) { m_body->needs_care = needs; }
	bool ready_for_care() const { return m_body->ready_for_care; }
	void set_ready_for_care(bool ready) { m_body->ready_for_care = ready; }
	bool in_hospital() const { return m_body->in_care; }
	void set_in_hospital(bool in_care)
	{
		m_body->in_care = in_care;
		m_body->had_care = m_body->had_care || in_care;
	}
	bool had_care() const { return m_body->had_care; }
	//Harm sets the first two, and Places the last as they go in and out.
	bool hurt() const { return m_body->hurt; }
	void set_hurt(bool hurt) { m_body->hurt = hurt; }
	bool hurt_needs_bed() const { return m_body->hurt_needs_bed; }
	void set_hurt_needs_bed(bool needs) { m_body->hurt_needs_bed = needs; }
	bool in_injury_bed() const { return m_body->in_injury_bed; }
	void set_in_injury_bed(bool in_bed) { m_body->in_injury_bed = in_bed; }
	bool in_a_bed() const { return in_hospital() || in_injury_bed(); } //in a hospital bed, for whatever reason
	void set_had_care(bool had) { m_body->had_care = had; }
	uint32_t get_inside_position() const { return m_body->inside_position; }

	task_state get_task_state() const { return m_body->task; }
	void set_task_state(task_state state) { m_body->task = state; }

	//Once the agent is in a town, move it with Enviroment::edit_agent_location instead
	void set_location(const std::pair<unsigned int, unsigned int>& location)
	{
		m_body->x = location.first;
		m_body->y = location.second;
	}
	double gives_off() const { return (double)m_body->gives_off * m_body->lets_out; }
	void set_gives_off(double amount) { m_body->gives_off = (float)amount; }
	double takes_in() const { return (double)m_body->takes_in * m_body->lets_in; }
	//What a mask, equipment or a vaccine leaves of the two above. All are 1 where there is no government to ask for any.
	double lets_out() const { return m_body->lets_out; }
	double lets_in() const { return m_body->lets_in; }
	double falls_ill() const { return m_body->falls_ill; }
	void set_protection(double out, double in, double ill)
	{
		m_body->lets_out = (float)out;
		m_body->lets_in = (float)in;
		m_body->falls_ill = (float)ill;
	}
	double spreads_as() const { return m_body->spreads_as; }
	bool keeping_apart() const { return m_body->keeping_apart; }
	void set_keeping_apart(bool apart) { m_body->keeping_apart = apart; }
	void set_spreads_as(double amount) { m_body->spreads_as = (float)amount; }
	void set_takes_in(double amount) { m_body->takes_in = (float)amount; }
	std::pair<unsigned int, unsigned int> get_location() const { return { m_body->x, m_body->y }; }

	void set_target_location(const std::pair<unsigned int, unsigned int>& location);
	std::pair<unsigned int, unsigned int> get_target_location() const;

	void set_task_location(const std::pair<unsigned int, unsigned int>& location);
	std::pair<unsigned int, unsigned int> get_task_location() const;

	void set_house_id(std::string id) { m_house_id = id; }
	void set_task_id(std::string id) { m_task_id = id; }
	void set_work_id(std::string id) { m_work_id = id; }
	void set_age(int age) { m_age = age; }

	void modify_permission()
	{
		edit_permission.lock();
		m_edit = !m_edit;
		edit_permission.unlock();
	}


public:
	const std::string& work_id = m_work_id;
	const std::string& task_id = m_task_id;
	const std::string& house_id = m_house_id;
	const std::string& agent_id = m_agent_id;
	//Which person this is in the simulation that holds them. The simulation sets it; it is not the creation order.
	uint32_t number() const { return m_number; }
	void set_number(uint32_t number) { m_number = number; }
	const int& age = m_age;
	const double& extrovert = m_extrovert;

	const bool& edit = m_edit;

	std::vector<std::string> friends;

};

