#include "Crime.h"

#include <cmath>

#include "Keyed.h"

namespace
{
	double luck(uint32_t seed, uint32_t person, uint32_t day, keyed::purpose why) { return keyed::luck(seed, person, day, (uint32_t)why); }
}

std::optional<intention> crime_today(const double (&baseline)[crime_settings::DRAWN], const double (&pressed)[crime_settings::DRAWN],
	uint32_t seed, uint32_t person, uint32_t day)
{
	double left = luck(seed, person, day, keyed::purpose::CRIME);
	for (const auto* chances : { &baseline, &pressed })
	{
		for (size_t what = 0; what < crime_settings::DRAWN; what++)
		{
			double chance = (*chances)[what];
			if (left < chance)
			{
				uint32_t minute = (uint32_t)(luck(seed, person, day, keyed::purpose::CRIME_MINUTE) * 1440);
				return intention{ (offence)what, chances == &pressed, minute };
			}
			left -= chance;
		}
	}
	return std::nullopt;
}

std::optional<choice> rule_to_break(uint32_t seed, uint32_t person, uint32_t day, uint8_t in_force, uint8_t keeps, uint8_t afraid)
{
	uint8_t could = (uint8_t)(in_force & keeps & ~afraid);
	//whoever still stays at home mixes with nobody, so breaking the ban on mixing alone would be no breach at all
	if ((in_force & keeps) >> (int)choice::STAY_AT_HOME & 1) could &= (uint8_t)~(1 << (int)choice::NO_MIXING);
	std::vector<choice> left;
	for (choice what : { choice::MASKS, choice::NO_MIXING, choice::STAY_AT_HOME }) if (could >> (int)what & 1) left.push_back(what);
	if (left.empty()) return std::nullopt;
	return left[(size_t)(luck(seed, person, day, keyed::purpose::RULE_TO_BREAK) * left.size())];
}

std::optional<crime_target> choose_target(const std::vector<crime_target>& there, uint32_t mine, uint32_t day)
{
	const crime_target* best = nullptr;
	double soonest = 0;
	for (const crime_target& one : there)
	{
		if (one.pull <= 0) continue;
		double wait = -std::log(1 - luck(mine, one.id, day, keyed::purpose::CRIME_TARGET)) / one.pull;
		if (best == nullptr || wait < soonest || (wait == soonest && one.id < best->id)) { best = &one; soonest = wait; }
	}
	if (best == nullptr) return std::nullopt;
	return *best;
}

bool goes_ahead(uint32_t seed, uint32_t offender, uint32_t day, double go)
{
	return luck(seed, offender, day, keyed::purpose::CRIME_GO_AHEAD) < go;
}

double put_off_by(double many, double half) { return half <= 0 ? 1 : 1 / (1 + many / half); }

crime_stage how_far(bool discovered, uint32_t seed, uint32_t offender, uint32_t day, double reports, double writes_down, bool anyone_to_tell)
{
	if (!discovered) return crime_stage::HIDDEN;
	if (luck(seed, offender, day, keyed::purpose::CRIME_REPORT) >= reports) return crime_stage::DISCOVERED;
	if (!anyone_to_tell) return crime_stage::DISCOVERED;
	return luck(seed, offender, day, keyed::purpose::CRIME_RECORD) < writes_down ? crime_stage::RECORDED : crime_stage::REPORTED;
}

crime_traits traits_of(uint32_t seed, uint32_t person, double uneven)
{
	crime_traits traits;
	traits.baseline = (1 - uneven) * std::pow(1 - luck(seed, person, 0, keyed::purpose::CRIME_BASELINE), -uneven);
	double willing = luck(seed, person, 0, keyed::purpose::CRIME_WILLING);
	traits.willingness = willing * willing * willing;
	traits.minds_approval = luck(seed, person, 0, keyed::purpose::CRIME_MINDS_APPROVAL);
	traits.minds_hardship = luck(seed, person, 0, keyed::purpose::CRIME_MINDS_HARDSHIP);
	return traits;
}

Crime::Crime(const scenario& town, const Places&, const population_plan& population, unsigned int seed)
	: m_settings(town.crime), m_seed(seed), m_people(population.people.size())
{
	for (size_t i = 0; i < m_people.size(); i++)
	{
		m_people[i].adult = population.people[i].age >= 18;
		if (m_people[i].adult) m_people[i].traits = traits_of(m_seed, (uint32_t)i, m_settings.uneven);
	}
}
