#include "Places.h"

namespace
{
	//Schools and workplaces keep to weekdays. Everywhere else, including homes and hospitals, goes by its hours alone.
	bool weekdays_only(building_type type)
	{
		switch (type)
		{
		case building_type::GENERIC_WORK:
		case building_type::NURSERY:
		case building_type::PRIMARY_SCHOOL:
		case building_type::SECONDARY_SCHOOL:
		case building_type::COLLEGE:
		case building_type::UNIVERSITY:
			return true;
		default:
			return false;
		}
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
		if (to.always_open() && weekdays_only(to.type))
		{
			//a school or workplace with no hours of its own keeps the usual working day, rather than never closing
			to.opens = USUAL_OPENING;
			to.closes = USUAL_CLOSING;
		}
		m_buildings.push_back(to);
	}
}

bool Places::open(size_t which, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day) const
{
	const building& place = m_buildings[which];
	if (weekdays_only(place.type) && (day == CONSTANTS::DAY_OF_THE_WEEK::SATURDAY || day == CONSTANTS::DAY_OF_THE_WEEK::SUNDAY))
	{
		return false;
	}
	if (place.always_open())
	{
		return true;
	}
	//hours that run past midnight, such as a nightclub's, cover both ends of the day
	if (place.opens <= place.closes)
	{
		return minute_of_day >= (int)place.opens && minute_of_day < (int)place.closes;
	}
	return minute_of_day >= (int)place.opens || minute_of_day < (int)place.closes;
}

bool Places::enter(size_t which, Agent& agent)
{
	building& place = m_buildings[which];
	if (place.inside.size() >= place.capacity)
	{
		return false;
	}
	leave(agent);
	place.inside.push_back(&agent);
	agent.set_inside((int)which, (uint32_t)(place.inside.size() - 1));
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
	place.inside[position]->set_inside(which, position);
	place.inside.pop_back();
	agent.set_inside(NOWHERE, 0);
}

int where_to_be(const person_plan& person, const Places& places, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day)
{
	//School or work when it is open, otherwise home. Trips out for anything else come with the next piece of work.
	if (person.daily_place != NOWHERE && minute_of_day >= USUAL_OPENING && places.open((size_t)person.daily_place, minute_of_day, day))
	{
		return person.daily_place;
	}
	return person.house == NOWHERE ? NOWHERE : person.house;
}
