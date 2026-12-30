#pragma once

// A scenario: the town, the people, and the disease. The editor and the simulation both use this file, so that they
// always agree on what a scenario holds. Shared/FORMAT.md describes how it is laid out on disk.

#include <cstdint>
#include <string>
#include <vector>

#include "ApprovalSettings.h"
#include "BenefitSettings.h"
#include "CrimeSettings.h"
#include "GovernmentSettings.h"

// The number of each type is saved in scenario files. Add new types at the end, and never renumber.
enum class building_type : uint8_t
{
	HOUSE = 0, GENERIC_WORK = 1, HOSPITAL = 2,
	NURSERY = 3, PRIMARY_SCHOOL = 4, SECONDARY_SCHOOL = 5, COLLEGE = 6, UNIVERSITY = 7,
	PLACE_OF_WORSHIP = 8, PARK = 9, CAFE = 10, RESTAURANT = 11, CINEMA = 12, THEATRE = 13, SHOP = 14,
	SUPERMARKET = 15, SHOPPING_CENTRE = 16, PUB = 17, NIGHTCLUB = 18, ARENA = 19,
	WALKING = 20,
	PLAYGROUND = 21, SPORTS_GROUND = 22, NATURE_RESERVE = 23,
	POLICE = 24, // a police station: "station" already means a bus or train stop
	PRISON = 25, // off the map: the simulation makes it, and no scenario holds one
	COUNT
};

enum class building_size : uint8_t { SMALL = 0, MEDIUM = 1, LARGE = 2, COUNT };

enum class transport_type : uint8_t { BUS = 0, LIGHT_RAIL = 1, RAPID_TRANSIT = 2, TRAIN = 3, COUNT };

struct scenario_building
{
	building_type type = building_type::HOUSE;
	building_size size = building_size::MEDIUM;
	uint32_t x = 0;
	uint32_t y = 0;
	uint32_t staff = 0;
	uint32_t capacity = 0;
	uint32_t opens = 0; // minutes after midnight; the same opening and closing time means always open
	uint32_t closes = 0;
	bool garden = false; // houses only: somewhere of their own to sit outside
	uint32_t beds = 0;   // hospitals only: how many patients it takes, however many staff are in; 0 if patients and staff share the capacity

	bool operator==(const scenario_building&) const = default;
};

struct scenario_station
{
	std::vector<transport_type> types;
	uint32_t x = 0;
	uint32_t y = 0;
	uint32_t staff = 0;
	uint32_t capacity = 0;

	bool operator==(const scenario_station&) const = default;
};

struct scenario_line
{
	std::string name;
	transport_type type = transport_type::BUS;
	uint8_t red = 0, green = 0, blue = 0;
	bool loop = false;
	std::vector<uint32_t> stops; // positions in the scenario's list of stations, in order

	bool operator==(const scenario_line&) const = default;
};

// The roads of a town. Each is a line through a list of squares, going straight across or straight up from one to the
// next. Roads join wherever they have a square of their lists in common, so those are the junctions; the editor puts one
// in wherever two roads cross or touch.
enum class road_type : uint8_t { ROAD = 0, STREET = 1, FOOTPATH = 2, COUNT };

// Who may use a road.
enum class road_user : uint8_t { FOOT = 0, CAR = 1, BUS = 2, COUNT };

struct road_point
{
	uint32_t x = 0;
	uint32_t y = 0;

	bool operator==(const road_point&) const = default;
};

struct scenario_road
{
	std::string name;
	road_type type = road_type::STREET;
	bool on_foot = true, by_car = true, by_bus = true;
	double speed = 0; // the most anything does along it, in kilometres an hour; 0 for no limit but the vehicle's own
	std::vector<road_point> points;

	bool lets(road_user who) const { return who == road_user::FOOT ? on_foot : who == road_user::CAR ? by_car : by_bus; }
	bool operator==(const scenario_road&) const = default;
};

// Every building and station has a door on a road, which is on the nearest one unless it is listed here.
struct scenario_door
{
	road_point building; // or station
	road_point onto;     // a square of a road that people may walk along

	bool operator==(const scenario_door&) const = default;
};

// How many cars can stand on one square, when that is not to be what it usually would. If there is a building there it is for
// whoever may use the spaces of that building: at a house, its own cars. Anywhere else it is a car park for anyone.
struct scenario_car_park
{
	road_point where;
	uint32_t spaces = 0;

	bool operator==(const scenario_car_park&) const = default;
};

// Something that happens to the town while a run is going on. A road that closes takes nobody along it, by any means, until
// it reopens, though people on foot can step across it. It stays on the map, and the doors on it stay where they are.
// The number of each kind is saved in scenario files. Add new kinds at the end, and never renumber.
enum class change_type : uint8_t { ROAD_CLOSES = 0, ROAD_REOPENS = 1, COUNT };

struct scenario_change
{
	change_type type = change_type::ROAD_CLOSES;
	uint32_t minute = 0; // since the start of the run, which is midnight; it happens before anyone moves that minute
	std::string road;

	bool operator==(const scenario_change&) const = default;
};

// A road, or part of one, along which cars and buses go slower than usual for a while. Where several apply the slowest
// counts. People on foot are never slowed down, and the speed limit of the road stays what it was.
// The number of each is saved in scenario files. Add new ones at the end, and never renumber.
enum class slowed_part : uint8_t
{
	WHOLE_ROAD = 0, // both ways
	ONE_WAY = 1,    // from one of its junctions to another, for whoever is going that way
	BOTH_WAYS = 2,  // between them
	COUNT
};

const double SLOWEST_SHARE = 0.01; // of the usual speed; to stop a road altogether, close it

struct scenario_slowdown
{
	std::string road;
	double speed = 1;              // the share of the usual speed that is left: 0.5 takes twice as long
	uint32_t starts = 0, ends = 0; // minutes since the start of the run, both before anyone moves that minute
	slowed_part part = slowed_part::WHOLE_ROAD;
	road_point from, to;           // unless it is the whole road

	bool operator==(const scenario_slowdown&) const = default;
};

// How many people fall in each age band, as percentages that add up to 100. The bands are the ones the old CovidSim
// used, and the usual values are roughly those of the UK.
struct age_bands
{
	static const size_t COUNT = 5;
	static const uint32_t LOWEST_AGE[COUNT];  // 0, 5, 18, 50, 65
	static const uint32_t HIGHEST_AGE[COUNT]; // 4, 17, 49, 64, 99

	double percentage[COUNT] = { 6, 15, 41, 19, 19 };

	bool operator==(const age_bands&) const = default;
};

// How people decide what to do. The rules are the plain ones written into the simulation; a trained network may be
// offered here later, and both are meant to be swappable so that runs can be compared.
enum class behaviour_model : uint8_t
{
	TIMETABLE = 0, // work, school and home at fixed times, and nothing else
	RULES = 1,     // each person weighs up what they feel like doing
	COUNT
};

// A number for each age band of a scenario, such as the chance of needing a hospital bed.
struct by_age
{
	double chance[age_bands::COUNT] = {};

	bool operator==(const by_age&) const = default;
};

// Times are in minutes. The defaults are the simulation's COVID-19 assumptions.
struct disease_profile
{
	std::string name = "COVID-19";
	double infection_radius = 2;           // metres; people closer than this, out of doors, can catch it
	double infection_chance = 7.5e-5;     // fitted by Tools/calibrate.cpp to a household attack rate of 30%
	uint32_t latent_min = 2880;
	uint32_t latent_max = 4320;
	uint32_t infectious_mean = 14400;
	uint32_t infectious_sd = 2400;
	uint32_t immunity_time = 20160;        // how long before immunity can be lost
	double immunity_loss_chance = 0.4;     // the chance of losing it then

	// How risky an hour of shared indoor air is, next to standing within the infection radius outdoors. The risk to
	// each person in a building is this, times the infection chance, times the infectious people there, divided by the
	// building's capacity, because the same breath spreads further in a bigger room. One means an hour in a building
	// filled to its capacity is as risky as an hour face to face outdoors; that puts a household of four with one case
	// at roughly a third of the others over the illness, which is what studies of COVID-19 report. It is an
	// assumption, and needs checking against real data.
	double indoor_multiplier = 1.0;

	// The same thing for a place that is open to the sky. The open air carries the disease far less readily than a
	// room does: studies of COVID-19 put outdoor spread at a small fraction of indoor spread, and a tenth is this
	// model's assumption, which needs checking against real data.
	double outdoor_multiplier = 0.35;

	// The chance that catching it leaves someone needing a hospital bed, and the chance that it kills them, for each
	// age band. Both are roughly what was reported for COVID-19 before vaccination, and both are assumptions that need
	// checking against real data. Someone who needed a bed and never got one is more likely to die, by the multiplier
	// below. The death chance covers everyone who catches it, not only those taken into hospital.
	by_age hospital_chance{ { 0.005, 0.002, 0.02, 0.07, 0.18 } };
	by_age death_chance{ { 0.00002, 0.00002, 0.0005, 0.006, 0.055 } };
	double death_without_care = 2.0;

	// How much of their usual spreading an inpatient does: they are kept apart from other people, but not completely.
	double hospital_spread = 0.25;

	// How much of their usual share of the air someone who feels ill and is keeping apart at home still puts into
	// it. Isolating in a spare room is far weaker than it sounds: most of a household's air is shared sooner or
	// later, and much of the spreading is done before anyone feels ill at all. An assumption.
	double isolation_spread = 0.6;

	// How much the model's contacts outside the home are scaled up, and why one is needed.
	//
	// How catching the disease is, is fitted to the one measured thing: that about 30% of a household catch it from
	// one case. That fixes the risk of a minute spent breathing someone's air. But a simulated person meets far
	// fewer people than a real one: there are no corridors, no queues, no parties, no classrooms within schools, no
	// standing about after the match, no colleagues leaning over a desk. With only the contacts this model draws,
	// a town gives an R0 near one and no epidemic happens, while the real disease ran at about three.
	//
	// Rather than make households more catching than they are measured to be, everything outside the home is
	// scaled by this figure, which is fitted so that a town reproduces the R0 that was observed. It is an honest
	// admission of what the model leaves out, and it should fall towards one as those things are added.
	double outside_the_home = 28.0;

	// How far into the illness someone is taken in, as a share of the time they are infectious.
	double admitted_after = 0.33;

	bool operator==(const disease_profile&) const = default;
};

// Ready-made diseases, by short name: "covid" and "flu". Returns false if the name is not known.
bool find_disease(const std::string& name, disease_profile& disease);

// Who has a car and what they do with it. A car keeps the people in it apart from everyone in the street, and it spreads
// the disease only when somebody is given a lift. Every figure here is an assumption: those for owning and driving are
// meant to be about right for England, written from memory of the National Travel Survey rather than looked up in it, and
// the rest are guesses. All need checking against data.
// A town has no cars until it is given some, as it has no buses until it is given a line.
struct car_settings
{
	double owned = 0;               // the share of households with a car; about 0.78 in England
	double second_car = 0.4;        // of those, the share with another one as well
	double drivers = 0.75;          // the share of grown-ups who can drive, in households with a car
	uint32_t seats = 5;             // with the driver's
	double speed = 25;              // kilometres an hour through a town, with its corners and its traffic lights
	uint32_t furthest_walk = 12;    // minutes; people walk anywhere nearer than this, and leave the car where it is
	double family_lifts = 0.5;      // the chance that someone at home with nothing on runs one of the household about
	double friend_lifts = 0.2;      // the chance that a friend who could give someone a lift does
	uint32_t out_of_their_way = 20; // minutes; the most anyone will add to a journey, or spend on an errand, for a lift

	bool operator==(const car_settings&) const = default;
};

// Where cars may stand. Cars can park anywhere if there are no limits, as they always could before there were any. Every
// number here is a placeholder that nobody has checked against anything. See "Parking" in CovidSim/MODEL.md.
struct parking_settings
{
	bool limits = true;
	double drives = 1;              // the share of houses with a drive
	uint32_t drive_spaces = 1;      // on each
	double kerb = 10;               // cars along each 80 metres of street
	double kerb_on_roads = 0;       // and of road, as against street
	uint32_t kerb_without_roads = 4; // beside each building in a town where no roads are laid
	double at_work = 0.5;           // for each member of staff on a shift
	double at_school = 0.3;         // for each member of staff
	double at_hospital = 0.3;       // for each member of staff
	double at_venues = 0.2;         // for each visitor there is room for: shops, pubs, parks and so on
	uint32_t home_walk = 5;         // minutes; the furthest that a household keeps its car
	uint32_t furthest_walk = 10;    // minutes; how far from where they are going people look for a space at first
	uint32_t tries = 3;             // full places, before they give that up

	bool operator==(const parking_settings&) const = default;
};

// How people get to places on time. Each part has a switch of its own, so that what it does can be told apart, and with
// all of them off people travel as they did before there were any. See "Getting there on time" in CovidSim/MODEL.md.
struct travel_settings
{
	bool leave_in_time = false;        // for clubs and meet-ups: people reckon the whole journey, and leave a little to spare
	bool leave_early_for_work = false; // and the same for work and school
	bool walk_with_purpose = false;    // every step goes towards where they are going, with a pause now and then
	uint32_t pause_every = 10;         // minutes: one in so many is spent standing, at a kerb or to catch their breath; 0 for none
	bool real_speeds = false;          // buses and trains go as fast as real ones, evenly spaced, and as often as they are meant to

	bool operator==(const travel_settings&) const = default;
};

// How people's lives are arranged. Each is as it always was unless a town asks.
struct life_settings
{
	bool families = false; // children live with their brothers and sisters, in the shares of real families
	double work_share = 1;         // of grown-ups under 65, the share who want work; the rest are never hired
	double work_share_over_65 = 1; // and of those of 65 and over

	bool operator==(const life_settings&) const = default;
};

struct scenario
{
	std::string name = "Default town";
	uint32_t people = 200;
	uint32_t days = 21;
	uint32_t grid_size = 40;
	uint32_t metres_per_square = 80; // how much ground one square of the grid covers, which is also about a minute's
	                                 // walk, since a person crosses one square a minute, which decides how likely two


	disease_profile disease;
	age_bands ages;
	car_settings cars;
	parking_settings parking;
	behaviour_model behaviour = behaviour_model::RULES;
	life_settings life;
	double meet_ups = 0; // the chance that the most sociable person, about to go out, asks friends along; 0 for never
	travel_settings travel;
	government_settings government; // none, unless a scenario asks for one
	approval_settings approval;     // what people think of it; nobody asks, unless a scenario does
	money_settings money;
	budget_settings budget;         // each home's savings, pay and bills: not counted, unless a scenario asks
	benefit_settings benefits;      // money help for homes that fall short: none, unless a scenario asks
	crime_settings crime;           // none is counted, unless a scenario asks

	// Names of the data files chosen in the editor
	std::string population_pyramid;
	std::string population_race_dist;
	std::string adult_medical_data;
	std::string child_medical_data;

	std::vector<scenario_building> buildings;
	std::vector<scenario_station> stations;
	std::vector<scenario_line> lines;
	std::vector<scenario_road> roads; // none, unless some are laid, and then everyone crosses open ground
	std::vector<scenario_door> doors; // only those that somebody chose
	std::vector<scenario_car_park> car_parks; // none, unless somebody lays them out
	std::vector<scenario_change> changes; // in any order; none, unless some are planned
	std::vector<scenario_slowdown> slowdowns; // and the same goes for these

	bool operator==(const scenario&) const = default;
};

const uint32_t MIN_PEOPLE = 10; // everyone needs up to five different friends

// The grid size that keeps a town as crowded as the default one of 200 people on a 40x40 grid, which the infection chance
// is set for: one COVID-19 case there infects about 3 others (R0 of 3, an assumed early value) if nobody is immune.
uint32_t town_size(uint32_t people);

// Each of these returns an empty string if all is well, or a sentence saying what is wrong.
std::string check_scenario(const scenario& town);
std::string save_scenario(const scenario& town, const std::string& filepath);
std::string load_scenario(scenario& town, const std::string& filepath); // leaves town alone if it fails

// Settings by name, such as "people" or "disease.infection_chance", so that they can be read and changed as text.
// Whether a place is open to the sky, so that the air in it is the open air.
bool open_to_the_sky(building_type type);

std::string describe_scenario(const scenario& town);
std::string change_scenario(scenario& town, const std::string& name, const std::string& value);
