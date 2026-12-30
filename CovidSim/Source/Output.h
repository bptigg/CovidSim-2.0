#pragma once
#include <fstream>

#include "Approval.h"
#include "Behaviour.h"
#include "Crime.h"
#include "Harm.h"
#include "Governance.h"
#include "Infection.h"
#include "Log.h"
#include "Money.h"
#include "Police.h"
#include "Prison.h"
#include "Scenario.h"
#include "Transport.h"

//The headings of approval.csv, and the line for the day that approval has reached.
void write_approval_headings(std::ostream& file);
void write_approval(std::ostream& file, const Approval& approval);

//The headings of money.csv, and the line for the day that has just been added up.
void write_money_headings(std::ostream& file);
void write_money(std::ostream& file, const Money& money);

//And those of benefits.csv, which is written only with benefits on.
void write_benefits_headings(std::ostream& file);
void write_benefits(std::ostream& file, const Money& money);

//Everything on the true list, attempts and all, as crime true.csv has it.
void write_true_crime(std::ostream& file, const Crime& crime, bool anyone_to_tell);

class Simulation;

class output
{
public:
	enum class DATA
	{
		OFF = 0, ON
	};
private:
	std::string m_filepath;

	std::ofstream m_suceptible;
	std::ofstream m_latent;
	std::ofstream m_infected;
	std::ofstream m_recovered;
	std::ofstream m_hospital;
	std::ofstream m_dead;

	std::ofstream m_level;
	std::ofstream m_equipment;
	std::ofstream m_vaccinated;

	std::shared_ptr<Infection> m_infection;
	const Governance* m_governance = nullptr;
	std::ofstream m_approval_file;
	const Approval* m_approval = nullptr;
	int m_approval_written = -1; //the last day there is a line for
	std::ofstream m_money_file, m_benefits_file;
	const Money* m_money = nullptr;
	uint32_t m_money_written = 0; //how many days there are lines for
	const Simulation* m_simulation = nullptr;
	std::ofstream m_infections_file;
	std::ofstream m_events_file;
	size_t m_infections_written = 0, m_events_written = 0; //lines so far
private:
	void open(std::ofstream& file, DATA state, const std::string& name);
	void record_run(); //whatever is new in infections.csv and events.csv
public:
	//Writes down what the government does as well: the lockdown level, the sets of equipment left, and the vaccinated.
	void add_governance(const Governance* governance);

	//Writes down what people think of it and how frightened they are, once a day, in approval.csv.
	void add_approval(const Approval* approval);

	//Writes down the homes' money, added up over the town, once a day, in money.csv, and with benefits on what each came to in
	//benefits.csv. Only with household budgets.
	void add_money(const Money* money);

	//Writes down who caught it on public transport, and what became of the trips, for a town that has any. Call it at the end.
	void write_transport(const RideRecord& rides, const scenario& town);

	//Writes down who needed a hospital bed when there was none, if anyone did. Call it at the end.
	void write_no_bed(const std::vector<Behaviour::went_without>& people);

	//Writes down crime by day, what really happened and what the police recorded. Call it at the end.
	void write_crime(const Crime& crime, bool anyone_to_tell);

	//What crime did to people, by day, in a town where it can. The pay of those kept from work on the last day is not
	//counted, as no midnight comes after it.
	void write_harm(const Harm& harm);

	//What the police did, by day, and every case they took on. Nothing in either is from the true list. Call it at the end.
	void write_police(const Police& police);

	//What happened in the prison, by day, and everyone sentenced to it. Call it at the end.
	void write_prison(const Prison& prison);

	//Writes down what run this is, for the dashboard: run.csv and places.csv at once, and then infections.csv and, with
	//a government, events.csv as the run goes on. The simulation must outlast this.
	void add_run(const Simulation& simulation, const scenario& town, unsigned int seed);

	void record(); //adds one line to each file that is switched on

	output(DATA s, DATA l, DATA i, DATA r, DATA hospital, DATA dead, std::shared_ptr<Infection> infection);
};
