#pragma once

// Which kind of place somebody caught it in, for infections.csv and the tools that count infections by setting.

#include "Governance.h"
#include "Places.h"

enum setting_kind { HOMES, SCHOOLS, WORK, HOSPITALS, VENUES, TRANSPORT, CARS, OUTDOORS, KINDS };
inline const char* const KIND_NAMES[KINDS] = { "home", "school", "work", "hosp", "venue", "trans", "car", "out" };

inline setting_kind kind_of(const Places& places, int inside)
{
	if (inside == NOWHERE) return OUTDOORS;
	const Places::building& place = places.at((size_t)inside);
	if (place.car) return CARS;
	if (place.station || place.vehicle) return TRANSPORT;
	if (open_to_the_sky(place.type)) return OUTDOORS;
	if (place.type == building_type::HOUSE) return HOMES;
	if (place.type == building_type::HOSPITAL) return HOSPITALS;
	if (place.type == building_type::GENERIC_WORK || place.type == building_type::POLICE || place.type == building_type::PRISON) return WORK;
	return shut_by(place.type) == measure::SHUT_SCHOOLS ? SCHOOLS : VENUES;
}
