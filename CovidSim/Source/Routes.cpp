#include "Routes.h"

#include <algorithm>

namespace
{
	const double TOO_SMALL_TO_MATTER = 0.001; //minutes: what adding up a long way in small pieces can put it out by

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

Routes::Routes(const scenario& town, size_t most_remembered)
	: m_pace{ town.travel.walk_with_purpose, town.travel.pause_every },
	m_car_squares_a_minute(town.cars.speed * 1000.0 / 60.0 / std::max(1u, town.metres_per_square)),
	m_real_speeds(town.travel.real_speeds),
	m_metres_per_square(std::max(1u, town.metres_per_square))
{
	if (town.roads.empty()) return;
	auto memory = std::make_shared<route_memory>(most_remembered); // one for them all
	auto ways = [&](road_user who, double pace) -> roads_for_someone
	{
		auto roads = std::make_shared<const road_network>(town, who, pace);
		if (roads->empty()) return {};
		return { roads, std::make_shared<remembered_ways>(memory, roads->roads().junctions()) };
	};
	m_on_foot = ways(road_user::FOOT, 1);
	if (town.cars.owned > 0) m_by_car = ways(road_user::CAR, m_car_squares_a_minute);
	bool buses = std::any_of(town.lines.begin(), town.lines.end(), [](auto& line) { return line.type == transport_type::BUS; });
	double bus_pace = m_real_speeds ? kilometres_an_hour(transport_type::BUS) * 1000 / 60 / m_metres_per_square : squares_a_minute(transport_type::BUS);
	if (buses) m_by_bus = ways(road_user::BUS, bus_pace);
}

uint32_t Routes::drive_minutes(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) const
{
	double by_road = m_by_car.roads ? m_by_car.roads->drive(x1, y1, x2, y2, *m_by_car.known) : -1;
	if (by_road >= 0) return (uint32_t)std::ceil(by_road - TOO_SMALL_TO_MATTER);
	return (uint32_t)std::ceil(straight_line(x1, y1, x2, y2) / m_car_squares_a_minute);
}

Routes::square Routes::along_the_drive(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, double share) const
{
	square where;
	if (m_by_car.roads && m_by_car.roads->part_way(x1, y1, x2, y2, share, where, *m_by_car.known)) return where;
	return part_way(x1, y1, x2, y2, share);
}

Routes::square Routes::along_the_line(transport_type type, uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, double share) const
{
	square where;
	if (type == transport_type::BUS && m_by_bus.roads && m_by_bus.roads->part_way(x1, y1, x2, y2, share, where, *m_by_bus.known)) return where;
	return part_way(x1, y1, x2, y2, share);
}

uint32_t Routes::ride_minutes(transport_type type, uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) const
{
	double by_road = type == transport_type::BUS && m_by_bus.roads ? m_by_bus.roads->drive(x1, y1, x2, y2, *m_by_bus.known) : -1;
	if (by_road >= 0) return std::max(1u, (uint32_t)(m_real_speeds ? std::round(by_road) : std::ceil(by_road - TOO_SMALL_TO_MATTER)));
	double squares = straight_line(x1, y1, x2, y2);
	double minutes = m_real_speeds
		? std::round(squares * m_metres_per_square * 60 / 1000 / kilometres_an_hour(type))
		: std::ceil(squares / squares_a_minute(type));
	return std::max(1u, (uint32_t)minutes);
}
