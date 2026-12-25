#include "Air.h"

#include <algorithm>
#include <cmath>

namespace
{
	using B = building_type;

	// volume each, air changes, closeness, crowd when full, crowd at most, crowd in a group, loudness
	const air_space HOUSE{ 15, 0.5, 1.0, 1.0, 1.0, 0.7, 1.0 };
}

air_space air_in(building_type type)
{
	switch (type)
	{
	case B::HOUSE: return HOUSE;
	case B::GENERIC_WORK: return { 12, 4.5, 0.2, 1.33, 2.0, 0.33, 1.0 };
	case B::HOSPITAL: return { 15, 6.0, 0.4, 1.0, 1.33, 0.33, 1.0 };
	case B::NURSERY: return { 5, 4.0, 0.6, 2.0, 2.67, 0.33, 2.0 };        // small children are not quiet
	case B::PRIMARY_SCHOOL: return { 6, 4.0, 0.4, 2.0, 2.67, 0.33, 1.5 };
	case B::SECONDARY_SCHOOL: return { 6, 4.0, 0.4, 2.0, 2.67, 0.33, 1.3 };
	case B::COLLEGE: case B::UNIVERSITY: return { 4, 4.5, 0.4, 2.0, 2.67, 0.33, 1.0 };
	case B::PLACE_OF_WORSHIP: return { 12, 3.0, 0.3, 1.33, 1.67, 0.67, 2.0 }; // singing
	case B::CAFE: return { 6, 5.5, 0.5, 1.0, 1.0, 0.67, 1.0 };
	case B::RESTAURANT: return { 6, 7.5, 0.5, 1.33, 1.33, 0.67, 1.0 };
	case B::PUB: return { 2.5, 4.5, 0.8, 2.0, 2.0, 0.67, 3.0 };               // loud, close and for hours
	case B::NIGHTCLUB: return { 1.5, 5.5, 0.8, 2.67, 2.67, 0.67, 4.0 };
	case B::CINEMA: case B::THEATRE: return { 10, 6.5, 0.05, 0.67, 0.67, 0.67, 0.4 }; // facing front, in silence
	case B::SHOP: return { 15, 5.5, 0.05, 0.67, 1.0, 0.33, 0.8 };
	case B::SUPERMARKET: return { 30, 5.5, 0.05, 1.0, 1.33, 0.33, 0.8 };
	case B::SHOPPING_CENTRE: return { 40, 5.5, 0.05, 1.0, 1.33, 0.33, 0.8 };
	case B::ARENA: return { 15, 7.5, 0.3, 1.67, 2.0, 0.67, 4.0 };             // a crowd that shouts
	case B::PARK: case B::NATURE_RESERVE: return { 0, 0, 0.3, 1.0, 1.33, 0.67, 1.0 };
	case B::PLAYGROUND: case B::SPORTS_GROUND: return { 0, 0, 0.4, 1.0, 1.33, 0.67, 2.0 };
	default: return HOUSE;
	}
}

// A bus or a train: little room for each passenger, but the doors and the ventilation turn the air over far faster
// than any building does, which is why the air of a vehicle is thinner than the air of a living room.
air_space air_in_a_vehicle() { return { 1.0, 15.0, 0.3, 1.33, 1.67, 0.33, 0.8 }; }

// A car is the worst air in the model: three cubic metres and almost no ventilation. It matters little all the same,
// because the people in it are usually the household who share their air all evening anyway.
air_space air_in_a_car() { return { 1.0, 2.0, 1.0, 1.0, 1.0, 1.0, 1.0 }; }

double shared_air_of(const air_space& air, uint32_t capacity)
{
	if (air.volume_each <= 0 || capacity == 0) return 0; // open to the sky: the breath goes up and away
	double room = air.volume_each * capacity;
	double cleared_an_hour = room * (air.air_changes + AIR_CLEARS_ITSELF);
	return 60.0 / cleared_an_hour; // how much of one person's breath each person breathes in a minute
}

double crowding_of(const air_space& air, size_t people, uint32_t capacity)
{
	if (capacity == 0) return air.crowd_group;
	double how_full = std::sqrt((double)people / (double)capacity);
	return std::min(air.crowd_most, std::max(air.crowd_group, air.crowd_full * how_full));
}
