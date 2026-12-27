#include "RoadOrders.h"

#include <algorithm>

#include "Roads.h"

namespace
{
	uint8_t bit(road_owner whose) { return (uint8_t)(1u << (unsigned)whose); }
}

RoadOrders::RoadOrders(const scenario& town)
	: m_roads(town.roads), m_closed_by(town.roads.size(), 0), m_closed(town.roads.size(), false), m_changes(town.changes)
{
	std::stable_sort(m_changes.begin(), m_changes.end(), [](auto& one, auto& other) { return one.minute > other.minute; });
	for (const scenario_slowdown& planned : town.slowdowns) slow(planned, road_owner::SCENARIO);
}

size_t RoadOrders::find_road(const std::string& name) const
{
	return (size_t)(std::find_if(m_roads.begin(), m_roads.end(), [&](auto& road) { return road.name == name; }) - m_roads.begin());
}

void RoadOrders::close(size_t road, road_owner whose) { m_closed_by[road] |= bit(whose); }
void RoadOrders::reopen(size_t road, road_owner whose) { m_closed_by[road] &= (uint8_t)~bit(whose); }
bool RoadOrders::closed_by(size_t road, road_owner whose) const { return (m_closed_by[road] & bit(whose)) != 0; }

uint32_t RoadOrders::slow(const scenario_slowdown& wanted, road_owner whose)
{
	size_t which = find_road(wanted.road);
	if (which == m_roads.size() || wanted.ends <= wanted.starts || !(wanted.speed >= SLOWEST_SHARE && wanted.speed <= 1)) return 0;
	uint32_t begins = 0, ends = 0;
	if (wanted.part == slowed_part::WHOLE_ROAD) for_each_square(m_roads[which], [&, first = true](uint32_t, uint32_t) mutable { ends += !first; first = false; });
	else if (!part_of_road(m_roads[which], wanted.from, wanted.to, begins, ends)) return 0;

	slowdown one{ m_next_number++, whose, wanted.starts, wanted.ends, { { (uint32_t)which, begins, ends, wanted.speed } } };
	if (wanted.part != slowed_part::ONE_WAY) one.parts.push_back({ (uint32_t)which, ends, begins, wanted.speed });
	m_slowdowns.push_back(one);
	m_look_again = 0;
	return one.number;
}

bool RoadOrders::lift(uint32_t number, road_owner whose)
{
	m_look_again = 0;
	return std::erase_if(m_slowdowns, [&](const slowdown& one) { return one.number == number && one.owner == whose; }) > 0;
}

RoadOrders::changed RoadOrders::pass_to(uint32_t minute)
{
	m_minute = minute;
	changed what;
	while (!m_changes.empty() && m_changes.back().minute <= minute)
	{
		const scenario_change& change = m_changes.back();
		size_t road = find_road(change.road);
		if (road < m_roads.size()) change.type == change_type::ROAD_CLOSES ? close(road, road_owner::SCENARIO) : reopen(road, road_owner::SCENARIO);
		m_changes.pop_back();
	}
	for (size_t road = 0; road < m_roads.size(); road++)
	{
		bool closed = m_closed_by[road] != 0;
		what.closures = what.closures || closed != m_closed[road];
		m_closed[road] = closed;
	}

	if (minute < m_look_again) return what;
	std::erase_if(m_slowdowns, [&](const slowdown& one) { return one.ends <= minute; });
	std::vector<uint32_t> under_way;
	m_look_again = UINT32_MAX;
	for (const slowdown& one : m_slowdowns)
	{
		if (one.starts <= minute) under_way.push_back(one.number);
		m_look_again = std::min(m_look_again, one.starts <= minute ? one.ends : one.starts);
	}
	what.slowdowns = under_way != m_under_way;
	m_under_way = under_way;
	return what;
}

std::vector<slower_part> RoadOrders::slower() const
{
	std::vector<slower_part> parts;
	for (const slowdown& one : m_slowdowns) if (one.starts <= m_minute) parts.insert(parts.end(), one.parts.begin(), one.parts.end());
	return parts;
}
