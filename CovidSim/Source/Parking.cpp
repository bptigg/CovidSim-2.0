#include "Parking.h"

#include <algorithm>
#include <cmath>
#include <map>

#include "Roads.h"

namespace
{
	const double METRES_OF_KERB = 80; //that the settings are given for

	bool is_a_school(building_type type)
	{
		return type == building_type::NURSERY || type == building_type::PRIMARY_SCHOOL || type == building_type::SECONDARY_SCHOOL
			|| type == building_type::COLLEGE || type == building_type::UNIVERSITY;
	}
}

Parking::Parking(const scenario& town, const Places& places) : m_settings(town.parking)
{
	if (!m_settings.limits) return;
	m_width = town.grid_size;
	std::map<std::pair<uint32_t, uint32_t>, uint32_t> elsewhere;
	for (const scenario_car_park& park : town.car_parks)
	{
		m_chosen[square(park.where.x, park.where.y)] = park.spaces;
		elsewhere[{ park.where.x, park.where.y }] = park.spaces;
	}
	for (size_t i = 0; i < places.count(); i++)
	{
		const Places::building& place = places.at(i);
		if (place.station || place.vehicle || place.type == building_type::WALKING) continue;
		elsewhere.erase({ place.x, place.y });
		if (town.roads.empty()) add(place.x, place.y, parking_kind::KERB, NOWHERE, m_settings.kerb_without_roads);
		if (place.type == building_type::HOUSE) continue;
		if (place.type == building_type::GENERIC_WORK) add(place.x, place.y, parking_kind::STAFF, (int)i, m_settings.at_work * place.staff_needed / std::max(1u, place.shifts));
		else if (is_a_school(place.type)) add(place.x, place.y, parking_kind::STAFF, (int)i, m_settings.at_school * place.staff_needed);
		//a police station's capacity is its cells, so it is not one of the places below
		else if (place.type == building_type::HOSPITAL || place.type == building_type::POLICE) add(place.x, place.y, parking_kind::STAFF, (int)i, m_settings.at_hospital * place.staff_needed);
		else add(place.x, place.y, parking_kind::VISITORS, (int)i, m_settings.at_venues * (place.capacity - std::min(place.capacity, place.staff_needed)));
	}

	//A square that both a road and a street go through counts as road
	std::map<std::pair<uint32_t, uint32_t>, double> kerbs;
	double each = town.metres_per_square / METRES_OF_KERB;
	for (const scenario_road& road : town.roads)
	{
		if (!road.by_car || road.type == road_type::FOOTPATH) continue;
		double spaces = each * (road.type == road_type::STREET ? m_settings.kerb : m_settings.kerb_on_roads);
		for (size_t i = 1; i < road.points.size(); i++)
		{
			const road_point& from = road.points[i - 1], & to = road.points[i];
			for (uint32_t y = std::min(from.y, to.y); y <= std::max(from.y, to.y); y++)
			{
				for (uint32_t x = std::min(from.x, to.x); x <= std::max(from.x, to.x); x++)
				{
					auto [here, is_new] = kerbs.emplace(std::make_pair(x, y), spaces);
					if (!is_new && road.type == road_type::ROAD) here->second = spaces;
				}
			}
		}
	}
	for (auto& [where, spaces] : kerbs) if (!elsewhere.count(where)) add(where.first, where.second, parking_kind::KERB, NOWHERE, spaces);
	for (auto& [where, spaces] : elsewhere) add(where.first, where.second, parking_kind::CAR_PARK, NOWHERE, spaces);
}

uint32_t Parking::add(uint32_t x, uint32_t y, parking_kind kind, int place, double spaces)
{
	//A small place has one space rather than none, as long as it is meant to have any
	auto chosen = m_chosen.find(square(x, y));
	if (chosen != m_chosen.end() && kind != parking_kind::KERB) spaces = chosen->second;
	group one{ x, y, kind, place, (uint32_t)std::ceil(spaces - 0.001) };
	m_groups.push_back(one);
	m_tallies[(size_t)kind].spaces += one.spaces;
	if (kind != parking_kind::DRIVE) m_public[square(x, y)].push_back((uint32_t)m_groups.size() - 1);
	return (uint32_t)m_groups.size() - 1;
}

const std::vector<uint32_t>& Parking::close_to(size_t place, const Places& places) const
{
	auto known = m_near.find(place);
	if (known != m_near.end()) return known->second;
	const Places::building& there = places.at(place);
	int64_t reach = std::max(m_settings.furthest_walk, m_settings.home_walk); //squares, as nobody walks more than one a minute
	std::vector<std::pair<int64_t, uint32_t>> found; //how far, squared
	for (int64_t across = -reach; across <= reach; across++) for (int64_t up = -reach; up <= reach; up++)
	{
		if (across * across + up * up > reach * reach || there.x + across < 0 || there.y + up < 0) continue;
		auto here = m_public.find(square((uint32_t)(there.x + across), (uint32_t)(there.y + up)));
		if (here == m_public.end()) continue;
		//its own spaces before the kerb outside
		for (uint32_t which : here->second) found.push_back({ (across * across + up * up) * 2 + (m_groups[which].place != (int)place), which });
	}
	std::sort(found.begin(), found.end());
	std::vector<uint32_t>& nearest = m_near[place];
	for (auto& [far, which] : found) nearest.push_back(which);
	return nearest;
}

int Parking::nearest_free(uint32_t x, uint32_t y, double furthest, const std::function<bool(uint32_t)>& suits) const
{
	int64_t reach = (int64_t)std::min<double>(furthest, m_width);
	std::vector<std::pair<int64_t, uint32_t>> found; //how far, squared, of those in the squares so far that may yet be the nearest
	auto look = [&](int64_t across, int64_t up)
	{
		if (x + across < 0 || y + up < 0 || x + across >= m_width || y + up >= m_width) return;
		auto here = m_public.find(square((uint32_t)(x + across), (uint32_t)(y + up)));
		if (here == m_public.end()) return;
		for (uint32_t which : here->second)
		{
			const group& one = m_groups[which];
			if ((one.kind == parking_kind::KERB || one.kind == parking_kind::CAR_PARK) && !one.full()) found.push_back({ across * across + up * up, which });
		}
	};
	//round and round in bigger and bigger squares, which only ever have further corners than sides
	for (int64_t ring = 0; ring <= reach; ring++)
	{
		for (int64_t along = -ring; along <= ring; along++)
		{
			look(along, -ring);
			if (ring == 0) break;
			look(along, ring);
			if (std::abs(along) == ring) continue;
			look(-ring, along);
			look(ring, along);
		}
		std::sort(found.begin(), found.end());
		size_t sure = 0;
		for (; sure < found.size() && (found[sure].first <= ring * ring || ring == reach); sure++) if (suits(found[sure].second)) return (int)found[sure].second;
		found.erase(found.begin(), found.begin() + sure);
	}
	return NOWHERE;
}

int Parking::reserve_near(size_t house, bool has_drive, const Places& places, const Routes& routes)
{
	const Places::building& home = places.at(house);
	auto reserve = [&](uint32_t which)
	{
		if (m_groups[which].reserved >= m_groups[which].spaces) return false;
		m_groups[which].reserved++;
		return true;
	};
	if (has_drive || m_chosen.count(square(home.x, home.y)))
	{
		auto drive = m_drives.find(house);
		if (drive == m_drives.end()) drive = m_drives.emplace(house, add(home.x, home.y, parking_kind::DRIVE, (int)house, m_settings.drive_spaces)).first;
		if (reserve(drive->second)) return (int)drive->second;
	}
	for (uint32_t which : close_to(house, places))
	{
		const group& kerb = m_groups[which];
		if (kerb.kind != parking_kind::KERB || routes.walk_minutes(home.x, home.y, kerb.x, kerb.y) > m_settings.home_walk) continue;
		if (routes.drive_minutes(kerb.x, kerb.y, home.x, home.y) != Routes::NO_WAY && reserve(which)) return (int)which;
	}
	return NOWHERE;
}

bool Parking::claim(uint32_t x, uint32_t y, int which, bool own)
{
	if (which != NOWHERE)
	{
		group& here = m_groups[(size_t)which];
		if (!own && here.full()) return false;
		here.parked += !own;
		tally& all = m_tallies[(size_t)here.kind];
		all.most_taken = std::max(all.most_taken, ++all.taken);
	}
	m_parked[square(x, y)]++;
	return true;
}

void Parking::release(uint32_t x, uint32_t y, int which, bool own)
{
	if (which != NOWHERE)
	{
		m_groups[(size_t)which].parked -= !own;
		m_tallies[(size_t)m_groups[(size_t)which].kind].taken--;
	}
	auto here = m_parked.find(square(x, y));
	if (--here->second == 0) m_parked.erase(here);
}

void Parking::turn_away(int which)
{
	m_groups[(size_t)which].turned_away++;
	m_tallies[(size_t)m_groups[(size_t)which].kind].turned_away++;
}

int Parking::any_free_on(uint32_t x, uint32_t y) const
{
	auto here = m_public.find(square(x, y));
	if (here == m_public.end()) return NOWHERE;
	for (uint32_t which : here->second) if ((m_groups[which].kind == parking_kind::KERB || m_groups[which].kind == parking_kind::CAR_PARK) && !m_groups[which].full()) return (int)which;
	return NOWHERE;
}

uint32_t Parking::parked_at(uint32_t x, uint32_t y) const
{
	auto here = m_parked.find(square(x, y));
	return here == m_parked.end() ? 0 : here->second;
}
