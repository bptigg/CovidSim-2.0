#include "Travel.h"

double Travel::minutes_to(size_t person, int where, const Agent& agent) const
{
	auto [x, y] = agent.get_location();
	const Places::building& there = m_places.at((size_t)where);
	if (x == there.x && y == there.y) return 0;
	double driving = m_cars.minutes_by_car(person, where, agent, m_places);
	return driving >= 0 ? driving : minutes_without_a_car(x, y, where);
}

double Travel::minutes_without_a_car(uint32_t x, uint32_t y, int where) const
{
	const Places::building& there = m_places.at((size_t)where);
	double asking = m_cars.would_ask_for_a_lift(x, y, there) ? 1 : 0;
	double riding = m_transport.minutes_by(x, y, where, m_places);
	return asking + (riding >= 0 ? riding : m_routes.walk_minutes(x, y, there.x, there.y));
}

double Travel::minutes_between(size_t person, int from, int where) const
{
	const Places::building& here = m_places.at((size_t)from);
	const Places::building& there = m_places.at((size_t)where);
	if (here.x == there.x && here.y == there.y) return 0;
	double driving = m_cars.minutes_with_the_car(person, here, there, m_places);
	return driving >= 0 ? driving : minutes_without_a_car(here.x, here.y, where);
}
