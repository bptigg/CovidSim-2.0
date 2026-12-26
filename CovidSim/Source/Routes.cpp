#include "Routes.h"

#include <algorithm>

namespace
{
	//How fast each kind of transport travels, in squares a minute. Assumptions.
	double squares_a_minute(transport_type type)
	{
		switch (type)
		{
		case transport_type::LIGHT_RAIL: return 2.5;
		case transport_type::RAPID_TRANSIT: return 3.5;
		case transport_type::TRAIN: return 5.0;
		default: return 1.5; //a bus, stopping and starting through the streets
		}
	}

	//The same as they really go, in kilometres an hour between one stop and the next, for a town with real_speeds on. The
	//time spent standing at stops is not in these: Transport adds it, and the figures above count it twice. With it, over
	//the usual distance between stops, a bus comes to about 14 kilometres an hour, light rail 24, rapid transit 22 to 34
	//and a train nearly 60. Written from memory of published timetables, and to be checked against them. A car does 25.
	double kilometres_an_hour(transport_type type)
	{
		switch (type)
		{
		case transport_type::LIGHT_RAIL: return 35;
		case transport_type::RAPID_TRANSIT: return 45;
		case transport_type::TRAIN: return 80;
		default: return 20;
		}
	}
}

Routes::Routes(const scenario& town)
	: m_pace{ town.travel.walk_with_purpose, town.travel.pause_every },
	m_car_squares_a_minute(town.cars.speed * 1000.0 / 60.0 / std::max(1u, town.metres_per_square)),
	m_real_speeds(town.travel.real_speeds),
	m_metres_per_square(std::max(1u, town.metres_per_square))
{
}

uint32_t Routes::ride_minutes(transport_type type, uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) const
{
	double squares = straight_line(x1, y1, x2, y2);
	double minutes = m_real_speeds
		? std::round(squares * m_metres_per_square * 60 / 1000 / kilometres_an_hour(type))
		: std::ceil(squares / squares_a_minute(type));
	return std::max(1u, (uint32_t)minutes);
}
