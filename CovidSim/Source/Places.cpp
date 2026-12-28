#include "Places.h"

const uint32_t VISITORS_FIT_IN = 3; //how many guests a house takes beyond the people who live there

#include <algorithm>

work_pattern pattern_for(building_type type)
{
	switch (type)
	{
	case building_type::GENERIC_WORK:
	case building_type::NURSERY:
	case building_type::PRIMARY_SCHOOL:
	case building_type::SECONDARY_SCHOOL:
	case building_type::COLLEGE:
	case building_type::UNIVERSITY:
		return work_pattern::OFFICE_HOURS;
	default:
		return work_pattern::SHIFTS;
	}
}

bool between_times(int minute_of_day, uint32_t starts, uint32_t ends)
{
	if (starts == ends)
	{
		return true; // all day
	}
	if (starts < ends)
	{
		return minute_of_day >= (int)starts && minute_of_day < (int)ends;
	}
	return minute_of_day >= (int)starts || minute_of_day < (int)ends; // runs past midnight
}

namespace
{
	const uint32_t MINUTES_IN_DAY = 1440;

	//Offices and schools shut at the weekend. Everywhere else keeps to its hours, whatever the day.
	bool weekdays_only(const Places::building& place)
	{
		return place.pattern() == work_pattern::OFFICE_HOURS;
	}

	//How long a place is in use each day, and so how many shifts it takes to cover.
	uint32_t open_minutes(const Places::building& place)
	{
		if (place.always_open())
		{
			return MINUTES_IN_DAY;
		}
		return (place.closes + MINUTES_IN_DAY - place.opens) % MINUTES_IN_DAY;
	}
}

uint32_t usual_room(transport_type type)
{
	switch (type)
	{
	case transport_type::LIGHT_RAIL: return DEFAULT_CAPACITY::LIGHT_RAIL;
	case transport_type::RAPID_TRANSIT: return DEFAULT_CAPACITY::RAPID_TRANSIT;
	case transport_type::TRAIN: return DEFAULT_CAPACITY::TRAINS;
	default: return DEFAULT_CAPACITY::BUS;
	}
}

Places::Places(const scenario& town)
{
	for (const scenario_building& from : town.buildings)
	{
		building to;
		to.type = from.type;
		to.x = from.x;
		to.y = from.y;
		to.capacity = from.capacity;
		to.opens = from.opens;
		to.closes = from.closes;
		to.staff_needed = from.staff;
		to.garden = from.garden;
		to.beds = from.beds;
		to.air = air_in(from.type);
		to.built_for = to.capacity;
		if (from.type == building_type::POLICE)
		{
			//officers never go home for the night, and they take up no cells
			to.opens = to.closes = 0;
			to.built_for = to.capacity + to.staff_needed;
		}
		to.shared_air = shared_air_of(to.air, to.built_for);
		m_buildings.push_back(to);
	}
	for (const scenario_station& from : town.stations)
	{
		building to;
		to.station = true;
		to.x = from.x;
		to.y = from.y;
		to.capacity = from.capacity;
		to.staff_needed = from.staff;
		to.air = { 5.0, 8.0, 0.3, 1.33, 1.67, 0.33, 0.8 }; // a concourse: airy, and people wait rather than linger
		//A station is as big as what stops there needs, whatever number the scenario lets in.
		for (transport_type type : from.types) to.built_for += usual_room(type);
		if (from.types.empty()) to.built_for = usual_room(transport_type::BUS);
		to.shared_air = shared_air_of(to.air, to.built_for);
		m_buildings.push_back(to);
	}

	for (building& place : m_buildings)
	{
		if (place.pattern() == work_pattern::OFFICE_HOURS && place.always_open())
		{
			//an office or school with no hours of its own keeps the usual working day, rather than never closing
			place.opens = USUAL_OPENING;
			place.closes = USUAL_CLOSING;
		}
		//one shift for an office; as many as it takes to cover a shop or a hospital, each no longer than a working day
		place.shifts = place.pattern() == work_pattern::OFFICE_HOURS
			? 1
			: std::max(1u, (open_minutes(place) + WORKING_DAY - 1) / WORKING_DAY);
	}
}

size_t Places::add_prison(uint32_t places, uint32_t staff, uint32_t cell, double airing, double close, uint32_t x, uint32_t y)
{
	building prison;
	prison.type = building_type::PRISON;
	prison.x = x;
	prison.y = y;
	prison.capacity = places + staff;
	prison.built_for = places;
	prison.air = air_in(building_type::PRISON);
	prison.air.air_changes *= airing;
	prison.air.close *= close;
	prison.air.one_room_holds = cell;
	prison.shared_air = shared_air_of(prison.air, prison.built_for);
	prison.shifts = 3; // as anywhere that never shuts
	m_buildings.push_back(prison);
	return m_buildings.size() - 1;
}

size_t Places::add_vehicle(transport_type type, uint32_t capacity)
{
	building on_the_move;
	on_the_move.vehicle = true;
	on_the_move.capacity = capacity;
	on_the_move.air = air_in_a_vehicle();
	on_the_move.built_for = usual_room(type);
	on_the_move.shared_air = shared_air_of(on_the_move.air, on_the_move.built_for);
	m_buildings.push_back(on_the_move);
	return m_buildings.size() - 1;
}

size_t Places::add_car(uint32_t seats)
{
	size_t which = add_vehicle(transport_type::BUS, seats);
	building& car = m_buildings[which];
	car.car = true;
	car.air = air_in_a_car();
	car.built_for = seats;
	car.shared_air = shared_air_of(car.air, car.built_for);
	return which;
}

void Places::move(size_t which, uint32_t x, uint32_t y)
{
	m_buildings[which].x = x;
	m_buildings[which].y = y;
}

bool Places::within_hours(size_t which, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day) const
{
	const building& place = m_buildings[which];
	if (place.vehicle)
	{
		return true; //people get on and off a vehicle through Transport, not by walking up to it
	}
	if (weekdays_only(place) && (day == CONSTANTS::DAY_OF_THE_WEEK::SATURDAY || day == CONSTANTS::DAY_OF_THE_WEEK::SUNDAY))
	{
		return false;
	}
	return between_times(minute_of_day, place.opens, place.closes);
}

bool Places::serving(size_t which, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day) const
{
	const building& place = m_buildings[which];
	if (place.shut() || !within_hours(which, minute_of_day, day))
	{
		return false;
	}
	//somewhere that needs staff cannot serve anyone while there are none there
	return place.staff_needed == 0 || place.staff_inside > 0;
}

void Places::shift_times(size_t which, uint32_t shift, uint32_t& starts, uint32_t& ends) const
{
	const building& place = m_buildings[which];
	uint32_t length = open_minutes(place);
	uint32_t from = place.always_open() ? 0 : place.opens;
	starts = (from + length * shift / place.shifts) % MINUTES_IN_DAY;
	ends = (from + length * (shift + 1) / place.shifts) % MINUTES_IN_DAY;
}

bool Places::building::has_room(bool as_staff) const
{
	if (beds > 0) return as_staff || inside.size() - staff_inside < beds;
	//A house can always squeeze in a visitor or two beyond the people who live there, which is how friends call on
	//one another. Everywhere else is full when it is full.
	//Only the police put anyone in a police station, and they count their cells by who they are holding. That is asked
	//last, as this is asked very often and hardly anywhere is full.
	return inside.size() < (is_a_home() ? capacity + VISITORS_FIT_IN : capacity) || is_a_police_station();
}

bool Places::enter(size_t which, Agent& agent, bool as_staff)
{
	building& place = m_buildings[which];
	if (!place.has_room(as_staff))
	{
		return false;
	}
	leave(agent);
	place.inside.push_back(&agent);
	if (m_noting) m_moved.push_back(&agent);
	place.staff_inside += as_staff ? 1 : 0;
	agent.set_inside((int)which, (uint32_t)(place.inside.size() - 1), as_staff);
	if (place.type == building_type::HOSPITAL && !place.station && !as_staff)
	{
		//someone in a hospital who is not working there is a patient, of the epidemic unless only hurt
		if (agent.hurt_needs_bed() && !(agent.needs_care() && agent.ready_for_care())) agent.set_in_injury_bed(true);
		else agent.set_in_hospital(true);
	}
	return true;
}

void Places::leave(Agent& agent)
{
	int which = agent.get_inside();
	if (which == NOWHERE)
	{
		return;
	}
	//the last person in the list takes the leaver's place, so this does not depend on how many are inside
	building& place = m_buildings[which];
	uint32_t position = agent.get_inside_position();
	place.inside[position] = place.inside.back();
	place.inside[position]->set_inside(which, position, place.inside[position]->working_here());
	place.inside.pop_back();
	place.staff_inside -= agent.working_here() ? 1 : 0;
	agent.set_inside(NOWHERE, 0, false);
	agent.set_in_hospital(false);
	agent.set_in_injury_bed(false);
	if (m_noting) m_moved.push_back(&agent);
}
