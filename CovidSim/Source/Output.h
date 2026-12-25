#pragma once
#include <fstream>

#include "Infection.h"
#include "Log.h"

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

	std::shared_ptr<Infection> m_infection;
private:
	void open(std::ofstream& file, DATA state, const std::string& name);
public:
	void record(); //adds one line to each file that is switched on

	output(DATA s, DATA l, DATA i, DATA r, DATA hospital, DATA dead, std::shared_ptr<Infection> infection);
};
