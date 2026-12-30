#pragma once

// What a scenario says about its government: whether it has one, when it acts, and what each thing it can do is worth.
//
// Every figure here is an assumption. Where one leans on something reported about COVID-19 the comment says so, but
// none has been fitted to data for this model, and each needs checking before a result that depends on it is believed.

#include <cstddef>
#include <cstdint>
#include <string>

#include "BenefitSettings.h"

// Who governs. A trained network may be added at the end later, and compared with the rules on the same town.
enum class government_model : uint8_t
{
	NONE = 0,  // nobody: people do as they would have done anyway
	RULES = 1, // raises and lowers the level by how many cases it hears of and how full the hospitals are
	COUNT
};

// The things a government can order. The number of each is saved in scenario files: add to the end, never renumber.
enum class measure : uint8_t
{
	MASKS = 0,            // in shops, on transport, and wherever else indoors people are not eating or at a desk
	HOSPITAL_PPE = 1,     // hospital staff wear protective equipment, as long as there is any
	SHUT_HOSPITALITY = 2, // pubs, clubs, cafes, restaurants, cinemas, theatres and arenas
	NO_MIXING = 3,        // no calling on other households, and no clubs or other arrangements to meet
	SHUT_SHOPS = 4,       // every shop but the supermarkets, and places of worship
	SHUT_SCHOOLS = 5,     // from nursery to university
	WORK_FROM_HOME = 6,   // offices are for key workers only
	STAY_AT_HOME = 7,     // out only to work, for food, or for exercise in the open air
	COUNT
};

struct government_settings
{
	static const size_t LEVELS = 3; // levels of lockdown above level 0, which is none
	static const size_t MEASURES = (size_t)measure::COUNT;

	government_model model = government_model::NONE;

	// What brings in each level: new cases heard of in the last week, as a share of the people in the town, or the
	// share of hospital beds in use, whichever is worse. England was near 0.6% a week when it locked down in January
	// 2021. Assumptions. A level that needs 0 of either is in force from the first day and for good.
	double cases_for_level[LEVELS] = { 0.001, 0.003, 0.006 };
	double beds_for_level[LEVELS] = { 0.1, 0.25, 0.5 };

	// In a small town a share that size is one or two people, and nobody shuts a town for two. Level 1 needs at least
	// this many cases in the week whatever the shares say, level 2 twice as many and level 3 three times.
	uint32_t fewest_cases = 3;

	// How many days running the figures must stay below what a level needs before it is eased, one level at a time.
	uint32_t eases_after = 14;

	// The level at which each measure comes in, in the order they are listed above; 0 means never.
	uint32_t measure_at[MEASURES] = { 1, 1, 2, 2, 3, 3, 3, 3 };

	double compliance = 0.8;     // share of people who do as they are told about masks, mixing and staying at home
	double testing_finds = 0.4;  // share of cases the government hears of
	uint32_t reports_take = 3;   // days from falling ill to being counted
	double key_workers = 0.3;    // share of office workers who have to go in whatever the orders

	// How much of what someone breathes out a mask stops, and how much of what they would breathe in. The ordinary
	// cloth or surgical kind, worn as people really wear them.
	double mask_protects_others = 0.5;
	double mask_protects_wearer = 0.3;

	// Protective equipment on a ward stops far more, both ways. It comes in sets, and one set does one person one
	// shift. The store and the deliveries are both counted for each member of hospital staff, so that the same figures
	// suit any town: someone working five shifts a week needs about 0.7 of a set a day. Nothing is worn, used or
	// ordered until the government declares it, and what is ordered then takes a while to start coming.
	double ppe_protects = 0.8;
	double ppe_stock = 5;           // sets in store for each of the staff: about a week
	double ppe_a_day = 0.5;         // sets delivered each day for each of the staff: not quite enough
	uint32_t ppe_arrives_after = 7; // days from ordering to the first delivery

	// Vaccination, once there is one. It took about 300 days in 2020.
	uint32_t vaccine_ready = 300;       // days from the start of the run
	double vaccine_a_day = 0.005;       // doses each day, as a share of the people in the town
	double vaccine_uptake = 0.85;       // share of those offered it who accept
	double vaccine_against_catching = 0.6;
	double vaccine_against_illness = 0.8; // of those who catch it anyway, how many fewer need a bed or die
	uint32_t vaccine_takes = 14;        // days from the jab until it works

	// Benefits, in the order of the enum: the level at which each is raised, 0 for never, and what is added a day to its
	// full rate while it is. Only the first figure has a source: the 20 pounds a week added to universal credit in the
	// pandemic. These are saved with the benefits, not with the government.
	uint32_t benefit_at[benefit_settings::COUNT] = {};
	double benefit_extra[benefit_settings::COUNT] = { 0.022, 0, 0, 0 };

	bool operator==(const government_settings&) const = default;
};

// An empty string if the settings make sense, or a sentence saying what is wrong.
std::string check_government(const government_settings& settings);
