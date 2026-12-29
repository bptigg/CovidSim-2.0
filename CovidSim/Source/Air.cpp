#include "Air.h"

#include <algorithm>
#include <cmath>

namespace
{
	using B = building_type;

	// volume each, air changes, closeness, crowd when full, crowd at most, crowd in a group, loudness
	//A house is one air space, since air moves between its rooms, but the people in it are not in the same room as
	//each other all evening: they are in the kitchen, or upstairs, or watching something in another room. Taking
	//them to be within talking distance every waking minute would make an hour at home as close as an hour at a
	//table in a pub, which would in turn make everywhere else look safe by comparison once the figures were fitted.
	const air_space HOUSE{ 15, 0.5, 0.35, 1.0, 1.0, 0.7, 1.0, 0 };
}

air_space air_in(building_type type)
{
	switch (type)
	{
	case B::HOUSE: return HOUSE;
	case B::GENERIC_WORK: case B::POLICE: return { 12, 2.0, 0.2, 1.33, 2.0, 0.33, 1.0, 0 }; // a station is one office
	case B::HOSPITAL: return { 15, 3.0, 0.4, 1.0, 1.33, 0.33, 1.0, 6 }; // wards of a few beds, not one great room
	case B::PRISON: return { 15, 3.0, 0.4, 1.0, 1.33, 0.33, 1.0, 2 }; // as a ward, in cells of two
	case B::NURSERY: return { 5, 2.0, 0.6, 2.0, 2.67, 0.33, 2.0, 0 };        // small children are not quiet
	case B::PRIMARY_SCHOOL: return { 6, 2.0, 0.4, 2.0, 2.67, 0.33, 1.5, 0 };
	case B::SECONDARY_SCHOOL: return { 6, 2.0, 0.4, 2.0, 2.67, 0.33, 1.3, 0 };
	case B::COLLEGE: case B::UNIVERSITY: return { 4, 2.0, 0.4, 2.0, 2.67, 0.33, 1.0, 0 };
	case B::PLACE_OF_WORSHIP: return { 12, 1.5, 0.3, 1.33, 1.67, 0.67, 2.0, 0 }; // singing
	case B::CAFE: return { 6, 3.0, 0.5, 1.0, 1.0, 0.67, 1.0, 0 };
	case B::RESTAURANT: return { 6, 4.0, 0.5, 1.33, 1.33, 0.67, 1.0, 0 };
	case B::PUB: return { 2.5, 3.0, 0.8, 2.0, 2.0, 0.67, 3.0, 0 };               // loud, close and for hours
	case B::NIGHTCLUB: return { 1.5, 3.0, 0.8, 2.67, 2.67, 0.67, 4.0, 0 };
	case B::CINEMA: case B::THEATRE: return { 10, 4.0, 0.05, 0.67, 0.67, 0.67, 0.4, 0 }; // facing front, in silence
	case B::SHOP: return { 15, 3.0, 0.05, 0.67, 1.0, 0.33, 0.8, 0 };
	case B::SUPERMARKET: return { 30, 4.0, 0.05, 1.0, 1.33, 0.33, 0.8, 0 };
	case B::SHOPPING_CENTRE: return { 40, 4.0, 0.05, 1.0, 1.33, 0.33, 0.8, 0 };
	case B::ARENA: return { 15, 4.0, 0.3, 1.67, 2.0, 0.67, 4.0, 0 };             // a crowd that shouts
	case B::PARK: case B::NATURE_RESERVE: return { 0, 0, 0.3, 1.0, 1.33, 0.67, 1.0, 0 };
	case B::PLAYGROUND: case B::SPORTS_GROUND: return { 0, 0, 0.4, 1.0, 1.33, 0.67, 2.0, 0 };
	default: return HOUSE;
	}
}

// A bus or a train: little room for each passenger, but the doors and the ventilation turn the air over far faster
// than any building does, which is why the air of a vehicle is thinner than the air of a living room.
air_space air_in_a_vehicle() { return { 1.0, 15.0, 0.3, 1.33, 1.67, 0.33, 0.8, 0 }; }

// A car is the worst air in the model: three cubic metres between five seats, with the windows shut and the fan low, and
// everyone in it within arm's reach. Minute for minute it is several times as catching as the same people's own
// living room. Whoever drives alone breathes nobody's air but their own, so it only matters when someone has a lift.
// The volume is about that of a family car; the air changes run from two an hour in a shut car standing still to fifty
// or more with the windows down at speed, and which of them is usual is an assumption that needs checking.
air_space air_in_a_car() { return { 0.6, 2.0, 1.0, 1.0, 1.0, 1.0, 1.0, 0 }; }

double shared_air_of(const air_space& air, uint32_t built_for)
{
	if (air.volume_each <= 0 || built_for == 0) return 0; // open to the sky: the breath goes up and away
	double room = air.volume_each * built_for;
	double cleared_an_hour = room * (air.air_changes + AIR_CLEARS_ITSELF);
	return 60.0 / cleared_an_hour; // how much of one person's breath each person breathes in a minute
}

double crowding_of(const air_space& air, size_t people, uint32_t built_for)
{
	if (built_for == 0) return air.crowd_group;
	double how_full = std::sqrt((double)people / (double)built_for);
	return std::min(air.crowd_most, std::max(air.crowd_group, air.crowd_full * how_full));
}

cell_sharing share_cell(const air_space& air, uint32_t built_for, double shared_air, size_t people_inside)
{
	uint32_t cell = std::max(1u, std::min(air.one_room_holds, built_for));
	return { shared_air_of(air, cell) + air.close / cell, shared_air + air.close / (double)std::max<size_t>(1, people_inside) };
}

