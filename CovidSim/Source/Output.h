#pragma once
#include <fstream>

#include "Behaviour.h"
#include "Governance.h"
#include "Infection.h"
#include "Log.h"
#include "Transport.h"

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
private:
	void open(std::ofstream& file, DATA state, const std::string& name);
public:
	//Writes down what the government does as well: the lockdown level, the sets of equipment left, and the vaccinated.
	void add_governance(const Governance* governance);

	//Writes down who caught it on public transport, and what became of the trips, for a town that has any. Call it at the end.
	void write_transport(const RideRecord& rides, const scenario& town);

	//Writes down who needed a hospital bed when there was none, if anyone did. Call it at the end.
	void write_no_bed(const std::vector<Behaviour::went_without>& people);

	void record(); //adds one line to each file that is switched on

	output(DATA s, DATA l, DATA i, DATA r, DATA hospital, DATA dead, std::shared_ptr<Infection> infection);
};
