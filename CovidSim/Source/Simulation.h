#pragma once

#include <functional>
#include <memory>
#include <random>
#include <vector>

#include "Agent.h"
#include "Approval.h"
#include "Enviroment.h"
#include "Infection.h"
#include "Jobs.h"
#include "Money.h"
#include "Movement.h"
#include "Behaviour.h"
#include "Cars.h"
#include "Crime.h"
#include "Governance.h"
#include "Harm.h"
#include "Places.h"
#include "Police.h"
#include "Prison.h"
#include "Punctuality.h"
#include "Transport.h"
#include "RoadOrders.h"
#include "Routes.h"
#include "Travel.h"
#include "Population.h"
#include "Scenario.h"
#include "friendship.h"

struct simulation_options
{
	unsigned int seed = std::random_device{}();
	scenario town;

	//Makes the government, in place of the one the scenario asks for: a trained one, say, to set beside the rules.
	std::function<std::unique_ptr<Government>(const government_settings&)> government;
};

//One of the town's people catching it: when, what kind of place they were in, and the square. For infections.csv.
struct catching
{
	uint32_t minute = 0;
	uint32_t person = 0;
	uint8_t in = 0; //a setting_kind, from setting_kind.h, whose short names are not for every file that has this one
	int place = NOWHERE;
	uint32_t x = 0, y = 0;
};

//The town and everyone in it. One step is one minute.
class Simulation
{
public:
	std::vector<std::shared_ptr<Agent>> agents;
	std::shared_ptr<Enviroment> world;
	std::shared_ptr<Infection> infection;
	population_plan population; //who lives where, and who goes where each day
	Places places;
	RoadOrders roads;                       //which of them are closed or slower than usual, and who asked for it
	Routes routes;                          //the way from one square to another, and how long it takes; the rest all ask it
	Behaviour behaviour;
	Transport transport;
	Cars cars;
	std::unique_ptr<Travel> travel;         //how long it takes anyone to get anywhere
	Punctuality punctuality;                //who has been late for what
	std::unique_ptr<Governance> governance; //nobody, unless the scenario has a government
	std::unique_ptr<Money> money;           //the pay that households lose: only if something asks, approval or crime
	std::unique_ptr<Approval> approval;     //what people think of the government, and how frightened they are, if asked for
	std::unique_ptr<Crime> crime;           //offences; only if the scenario asks
	std::unique_ptr<Harm> harm;             //what they do to the town; only if the scenario asks for that too
	std::unique_ptr<Police> police;         //what is done about them; only if the scenario asks for that
	std::unique_ptr<Prison> prison;         //and where some are sent; only with police, unless switched off
	std::vector<catching> catchings;        //every time one of the town caught it since the run began, in order
private:
	//the same people, with their homes as place numbers rather than places in the list of houses
	std::vector<person_plan> m_located;
	uint32_t m_minute_count = 0; //minutes since the run started
	bool m_leave_early_for_work = false;
	double m_weather = 0.5;      //from nothing at all to the finest day, worked out once a minute
	bool m_masks_unasked = false; //somebody was wearing one last minute, in a town with no government
	government_settings m_town_government; //for how much a mask does, government or none

	std::unique_ptr<friendship> m_friendships;
	std::unique_ptr<Movement> m_movement;

	void change_the_town();
	void go_without();
	void find_work(int day);
	void give_job(size_t person, const job& one);
	Jobs m_jobs;
	size_t m_sentences_seen = 0; // of the prison's
	uint32_t m_seed = 0;
	double m_job_found = 0;
	void take_the_mood(CONSTANTS::DAY_OF_THE_WEEK today);
	void wear_masks_unasked();
public:
	Simulation(const simulation_options& options);
	Simulation(const Simulation&) = delete; //its parts know where each other are, so it stays where it was made
	Simulation& operator=(const Simulation&) = delete;

	void step();

	//Moves one person one square towards their target, unless they pause this minute. For tests; the simulation does this
	//itself in step.
	void walk(size_t person, uint32_t minute = 0);

	const Movement& movement() const { return *m_movement; }

	int minute_of_day() const;
	CONSTANTS::DAY_OF_THE_WEEK day() const;
};
