#pragma once

// Offences: who means to commit one, whether it happens, who sees it, and how far it gets towards the police's books.
// Nothing here changes anything in the town: it gets only const views of it, and takes all its luck from Keyed.h, so a
// run with crime counted is the same run as one without. See "Crime" in CovidSim/MODEL.md.

#include <cstdint>
#include <optional>
#include <vector>

#include "Population.h"
#include "Scenario.h"

// What someone means to do today, and from what time of day.
struct intention
{
	offence what = offence::RULE_BREAKING;
	bool pressed = false; // it took a push: otherwise they would have meant to anyway
	uint32_t minute_of_day = 0;
};

// At most one a day, from one draw. The chances of what people would do anyway come first, so a push only adds.
std::optional<intention> crime_today(const double (&baseline)[crime_settings::DRAWN], const double (&pressed)[crime_settings::DRAWN],
	uint32_t seed, uint32_t person, uint32_t day);

// The rule that is broken, of those in force that they otherwise keep to and would not keep to unasked out of fear. Each
// has one bit for masks, mixing and staying at home, as choice numbers them.
std::optional<choice> rule_to_break(uint32_t seed, uint32_t person, uint32_t day, uint8_t in_force, uint8_t keeps, uint8_t afraid);

struct crime_target
{
	uint32_t id = 0; // a place number, or a person's number
	double pull = 1; // how much more it draws than others
	double go = 1;   // the chance of going ahead once it is chosen: less if someone is in, or people are about
};

// Each target waits a time of its own and the first wins, so neither their order nor the loss of another changes the
// choice. mine is the seed and the offender together.
std::optional<crime_target> choose_target(const std::vector<crime_target>& there, uint32_t mine, uint32_t day);

// Asked after the choice and never as part of it: folded in, a town with everyone at home would have as many burglaries.
bool goes_ahead(uint32_t seed, uint32_t offender, uint32_t day, double go);

// The chance of going ahead when this many would put someone off, and half as many halve it. Nothing does with half 0.
double put_off_by(double many, double half);

enum class crime_stage : uint8_t { HIDDEN, DISCOVERED, REPORTED, RECORDED };

// One draw to report it and one to write it down, on the day it was committed, so lowering a chance only takes away.
crime_stage how_far(bool discovered, uint32_t seed, uint32_t offender, uint32_t day, double reports, double writes_down, bool anyone_to_tell);

// What an adult is like, from the seed and their number alone: never from their age or their home.
struct crime_traits
{
	double baseline = 0;    // times the usual rate; averages 1, with a long tail
	double willingness = 0; // to be pushed into it
	double minds_approval = 0, minds_hardship = 0;
};
crime_traits traits_of(uint32_t seed, uint32_t person, double uneven);

class Crime
{
public:
	Crime(const scenario& town, const Places& places, const population_plan& population, unsigned int seed);

	double willingness(size_t person) const { return m_people[person].traits.willingness; } // 0 for children
	double baseline_of(size_t person) const { return m_people[person].traits.baseline; }

private:
	struct suspect_to_be
	{
		crime_traits traits;
		bool adult = false;
	};

	crime_settings m_settings;
	uint32_t m_seed;
	std::vector<suspect_to_be> m_people;
};
