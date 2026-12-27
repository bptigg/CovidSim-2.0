#include "Routes.h"

#include <algorithm>
#include <limits>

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
	m_closed.assign(town.roads.size(), false);
	if (town.roads.empty()) return;
	m_memory = std::make_shared<route_memory>(most_remembered); // one for them all
	auto ways = [&](road_user who, double pace) -> roads_for_someone
	{
		auto roads = std::make_shared<const road_network>(town, who, pace);
		if (roads->empty()) return {};
		return { roads, std::make_shared<remembered_ways>(m_memory, roads->roads().junctions()) };
	};
	m_on_foot = ways(road_user::FOOT, 1);
	if (town.cars.owned > 0) m_by_car = ways(road_user::CAR, m_car_squares_a_minute);
	bool buses = std::any_of(town.lines.begin(), town.lines.end(), [](auto& line) { return line.type == transport_type::BUS; });
	if (buses) m_by_bus = ways(road_user::BUS, bus_squares_a_minute());
}

double Routes::bus_squares_a_minute() const
{
	return m_real_speeds ? kilometres_an_hour(transport_type::BUS) * 1000 / 60 / m_metres_per_square : squares_a_minute(transport_type::BUS);
}

Routes Routes::with_all_open() const
{
	Routes open = *this;
	open.m_version = UINT32_MAX; //which comes round to 0, for the roads as they were laid
	open.close_roads(std::vector<bool>(m_closed.size(), false));
	return open;
}

Routes Routes::as_laid() const
{
	Routes laid = *this;
	laid.m_slower.clear();
	return laid.with_all_open();
}

void Routes::close_roads(const std::vector<bool>& closed)
{
	m_version++;
	m_closed = closed;
	for (roads_for_someone* who : { &m_on_foot, &m_by_car, &m_by_bus })
	{
		if (!who->roads) continue;
		who->roads = std::make_shared<const road_network>(*who->roads, m_closed, m_slower, m_version);
		who->known = std::make_shared<remembered_ways>(m_memory, who->roads->roads().junctions());
	}
}

bool Routes::slow_roads(const std::vector<slower_part>& slower)
{
	m_slower = slower;
	uint32_t version = m_version + 1;
	bool any = false;
	for (roads_for_someone* who : { &m_by_car, &m_by_bus })
	{
		if (!who->roads) continue;
		auto roads = std::make_shared<const road_network>(*who->roads, m_closed, m_slower, version);
		if (roads->as_quick_as(*who->roads)) continue;
		any = true;
		auto known = std::make_shared<remembered_ways>(m_memory, roads->roads().junctions());
		roads->keep_what_holds(*who->roads, *who->known, *known);
		who->roads = roads;
		who->known = known;
	}
	if (any) m_version = version;
	return any;
}

size_t Routes::ways_remembered() const
{
	return (m_by_car.known ? m_by_car.known->tables() : 0) + (m_by_bus.known ? m_by_bus.known->tables() : 0);
}

void Routes::keep_pace(vehicle_way& way, road_user who) const
{
	if (roads_of(who).roads) roads_of(who).roads->keep_pace(way);
}

std::shared_ptr<const road_network> Routes::roads_for(road_user who) const { return roads_of(who).roads; }

vehicle_way Routes::whole_way(const roads_for_someone& by, double pace, double x1, double y1, uint32_t x2, uint32_t y2) const
{
	uint32_t from_x = (uint32_t)std::lround(x1), from_y = (uint32_t)std::lround(y1);
	double minutes = by.roads ? by.roads->drive(from_x, from_y, x2, y2, *by.known) : -1;
	if (minutes < 0) return { x1, y1, { { { x2, y2 }, std::hypot(x2 - x1, y2 - y1) / pace } } };
	return { x1, y1, by.roads->legs(from_x, from_y, x2, y2, *by.known) };
}

vehicle_way Routes::way_by_car(double x1, double y1, uint32_t x2, uint32_t y2) const { return whole_way(m_by_car, m_car_squares_a_minute, x1, y1, x2, y2); }
vehicle_way Routes::way_by_bus(double x1, double y1, uint32_t x2, uint32_t y2) const { return whole_way(m_by_bus, bus_squares_a_minute(), x1, y1, x2, y2); }

bool Routes::cut_at_open_junction(vehicle_way& way, road_user who) const
{
	const roads_for_someone& by = roads_of(who);
	if (by.roads && way.junction != road_map::NONE && by.roads->leads_on(way.junction))
	{
		way.legs.clear();
		return true;
	}
	for (size_t i = 0; by.roads && i < way.legs.size(); i++)
	{
		if (way.legs[i].junction == road_map::NONE || !by.roads->leads_on(way.legs[i].junction)) continue;
		way.legs.resize(i + 1);
		return true;
	}
	return false;
}

uint32_t Routes::drive_minutes(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) const
{
	double by_road = m_by_car.roads ? m_by_car.roads->drive(x1, y1, x2, y2, *m_by_car.known) : -1;
	if (std::isinf(by_road)) return NO_WAY;
	if (by_road >= 0) return (uint32_t)std::ceil(by_road - TOO_SMALL_TO_MATTER);
	return (uint32_t)std::ceil(straight_line(x1, y1, x2, y2) / m_car_squares_a_minute);
}

bool Routes::nearest_parking(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, square& where) const
{
	if (!m_by_car.roads) return false;
	double least = std::numeric_limits<double>::infinity();
	auto walk = [&](uint32_t x, uint32_t y) { return m_on_foot.roads ? squares_by_road(x, y, x2, y2) : walking_pace::squares(x, y, x2, y2); };
	for (const square& junction : m_by_car.roads->to_park(x1, y1, x2, y2, walk, *m_by_car.known))
	{
		double minutes = std::max(0.0, m_by_car.roads->drive(x1, y1, junction.first, junction.second, *m_by_car.known)); // negative if it is there
		if (minutes >= least) continue;
		least = minutes;
		where = junction;
	}
	return !std::isinf(least);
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
	if (std::isinf(by_road)) return NO_WAY;
	if (by_road >= 0) return std::max(1u, (uint32_t)(m_real_speeds ? std::round(by_road) : std::ceil(by_road - TOO_SMALL_TO_MATTER)));
	double squares = straight_line(x1, y1, x2, y2);
	double minutes = m_real_speeds
		? std::round(squares * m_metres_per_square * 60 / 1000 / kilometres_an_hour(type))
		: std::ceil(squares / squares_a_minute(type));
	return std::max(1u, (uint32_t)minutes);
}
