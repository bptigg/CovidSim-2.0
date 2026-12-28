#pragma once

#include "Scenario.h"

// The air people share in each kind of place.
//
// Two different things decide how catching a place is. The air of the room, which everyone in it breathes once their
// breath has mixed and the ventilation has thinned it: that depends on the size of the room and how well it is aired,
// and not at all on how many people are standing in it. And the air of whoever is close enough to talk to, which is
// not thinned at all, and does depend on how many people are about, because that is what decides the chance that one
// of them is infectious.
//
// The figures below are assumptions. Each is the sort of number a ventilation engineer would recognise, but none has
// been measured for this model, and they need checking against real data.
struct air_space
{
	double volume_each;  // cubic metres of room for each person the place was built for
	double air_changes;  // how many times an hour the ventilation replaces the air
	double close;        // how much of their time people here spend within talking distance of one another
	double crowd_full;   // how many people are within talking distance when the place is full
	double crowd_most;   // and the most it ever gets, however tightly packed
	double crowd_group;  // the fewest, because people arrive in twos and threes and stand with them
	double activity;     // how loudly people behave here: quiet 0.4, talking 1.0, shouting or singing 4.0
	uint32_t one_room_holds; // where a place is really many small rooms, how many people are in each; 0 for one space
};

// Virus left in the air dies and settles as well as being blown away, which removes about this much an hour on top of
// whatever the ventilation does. In a house, where the ventilation is poor, it is most of the removal there is.
const double AIR_CLEARS_ITSELF = 1.5;

// How much of the day a prisoner spends shut in their cell, 16 hours of 24, which is a guess. See "Prison" in MODEL.md.
const double IN_CELL = 2.0 / 3;

air_space air_in(building_type type);
air_space air_in_a_vehicle();
air_space air_in_a_car();

// How much of the air in a place is replaced each minute, for each person it holds, which is what thins the breath of
// everyone in the room. Worked out once for each building when the town is loaded.
double shared_air_of(const air_space& air, uint32_t built_for);

// How many people are close enough to talk to, given how full the place is.
double crowding_of(const air_space& air, size_t people, uint32_t built_for);

// What one prisoner's breath does to another: to someone who shares their cell, for the part of the day spent in it, and
// to anyone in the prison, for the rest. Both are still to be scaled by how catching the disease is inside. The cell's
// size is the air's one_room_holds, but never more than the prison was built for.
struct cell_sharing
{
	double mate, other;
};
cell_sharing share_cell(const air_space& air, uint32_t built_for, double shared_air, size_t people_inside);

