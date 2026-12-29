#include "Editor.h"

#include "Roads.h"

#include <algorithm>
#include <unordered_map>

namespace
{
	const char* const BUILDING_NAMES[] = { "house", "work", "hospital", "nursery", "primary-school", "secondary-school", "college",
		"university", "place-of-worship", "park", "cafe", "restaurant", "cinema", "theatre", "shop", "supermarket", "shopping-centre",
		"pub", "nightclub", "arena", "walking", "playground", "sports-ground", "nature-reserve", "police", "prison" };
	const char* const SIZE_NAMES[] = { "small", "medium", "large" };
	const char* const TRANSPORT_NAMES[] = { "bus", "light-rail", "rapid-transit", "train" };
	const char* const ROAD_NAMES[] = { "road", "street", "footpath" };
	const char* const USER_NAMES[] = { "foot", "car", "bus" };
	static_assert(std::size(ROAD_NAMES) == (size_t)road_type::COUNT);
	static_assert(std::size(USER_NAMES) == (size_t)road_user::COUNT);
	static_assert(std::size(BUILDING_NAMES) == (size_t)building_type::COUNT);
	static_assert(std::size(SIZE_NAMES) == (size_t)building_size::COUNT);
	static_assert(std::size(TRANSPORT_NAMES) == (size_t)transport_type::COUNT);

	template<typename T, size_t N> bool find_name(const char* const (&names)[N], const std::string& name, T& type)
	{
		for (size_t i = 0; i < N; i++)
		{
			if (name == names[i])
			{
				type = (T)i;
				return true;
			}
		}
		return false;
	}

	template<typename List> auto find_at(List& list, uint32_t x, uint32_t y)
	{
		return std::find_if(list.begin(), list.end(), [=](auto& item) { return item.x == x && item.y == y; });
	}

	std::string square(uint32_t x, uint32_t y) { return std::to_string(x) + " " + std::to_string(y); }

	std::string no_line(const std::string& name) { return "There is no line called " + name + "."; }

	scenario_line* find_line(scenario& town, const std::string& name)
	{
		for (auto& line : town.lines) if (line.name == name) return &line;
		return nullptr;
	}

	scenario_road* find_road(scenario& town, const std::string& name)
	{
		for (auto& road : town.roads) if (road.name == name) return &road;
		return nullptr;
	}

	// Doors that were chosen on a road that has gone, moved or been closed to walkers go back to the nearest one.
	void drop_lost_doors(scenario& town)
	{
		std::erase_if(town.doors, [&](auto& door) { return road_at(town, door.onto, road_user::FOOT) == nullptr; });
	}

	// Checks a town in which a road has moved, and joins its roads up again. Slowdowns that begin or end at a junction that is
	// no longer there go. They are kept out of the check, as some of those junctions are only put back by the joining.
	std::string check_and_join(scenario& town)
	{
		std::vector<scenario_slowdown> slowdowns;
		std::swap(slowdowns, town.slowdowns);
		std::string problem = check_scenario(town); // before following any road, as one could lead anywhere
		if (!problem.empty()) return problem;
		join_roads(town);
		std::erase_if(slowdowns, [&](auto& slowdown)
		{
			const scenario_road* road = find_road(town, slowdown.road);
			uint32_t begins, ends;
			return road && slowdown.part != slowed_part::WHOLE_ROAD && !part_of_road(*road, slowdown.from, slowdown.to, begins, ends);
		});
		town.slowdowns = slowdowns;
		return "";
	}

	// Whether a square is on the straight line from one to another. Nothing is on a slanting one.
	bool on_the_way(const road_point& from, const road_point& to, const road_point& where)
	{
		auto between = [](uint32_t value, uint32_t a, uint32_t b) { return value >= std::min(a, b) && value <= std::max(a, b); };
		return (from.x == to.x || from.y == to.y) && between(where.x, from.x, to.x) && between(where.y, from.y, to.y);
	}

	scenario_building new_building(building_type type, uint32_t x, uint32_t y, const place_details& details)
	{
		scenario_building building;
		building.type = type;
		building.x = x;
		building.y = y;
		building.size = details.size.value_or(building_size::MEDIUM);
		building.capacity = details.capacity.value_or(usual_capacity(type, building.size));
		building.staff = details.staff.value_or(usual_staff(type, building.capacity));
		building.opens = details.opens.value_or(0);
		building.closes = details.closes.value_or(0);
		building.garden = type == building_type::HOUSE && details.garden.value_or(false);
		building.beds = details.beds.value_or(type == building_type::HOSPITAL ? building.capacity : 0);
		return building;
	}

	const size_t MAX_UNDO = 200;
	const size_t MAX_UNDO_BUILDINGS = 5'000'000; // over all the steps, about 200 MB
}

std::string type_name(building_type type) { return BUILDING_NAMES[(size_t)type]; }
std::string type_name(building_size size) { return SIZE_NAMES[(size_t)size]; }
std::string type_name(transport_type type) { return TRANSPORT_NAMES[(size_t)type]; }
std::string type_name(road_type type) { return ROAD_NAMES[(size_t)type]; }
std::string type_name(road_user type) { return USER_NAMES[(size_t)type]; }
bool find_type(const std::string& name, road_type& type) { return find_name(ROAD_NAMES, name, type); }
bool find_type(const std::string& name, road_user& type) { return find_name(USER_NAMES, name, type); }
bool find_type(const std::string& name, building_type& type) { return find_name(BUILDING_NAMES, name, type); }
bool find_type(const std::string& name, building_size& size) { return find_name(SIZE_NAMES, name, size); }
bool find_type(const std::string& name, transport_type& type) { return find_name(TRANSPORT_NAMES, name, type); }

scenario_road usual_road(road_type type)
{
	scenario_road road;
	road.type = type;
	road.by_car = road.by_bus = type != road_type::FOOTPATH;
	road.speed = type == road_type::ROAD ? 50 : type == road_type::STREET ? 30 : 0;
	return road;
}

uint32_t usual_capacity(building_type type, building_size size)
{
	const uint32_t MEDIUM[] = { 4, 50, 500, 50, 300, 1000, 2000, 10000, 200, 2000, 20, 40, 200, 300, 50, 500, 500, 60, 400, 1500, 0,
		50, 300, 5000, 2, 20 };
	static_assert(std::size(MEDIUM) == (size_t)building_type::COUNT);
	uint32_t capacity = MEDIUM[(size_t)type];
	if (size == building_size::SMALL) return capacity / 2;
	if (size == building_size::LARGE) return capacity * 2;
	return capacity;
}

uint32_t usual_staff(building_type type, uint32_t capacity)
{
	// nobody has to work in a house or an open space, so an open space stays open when the workers stay at home
	if (type == building_type::HOUSE || type == building_type::WALKING || type == building_type::PRISON || open_to_the_sky(type)) return 0;
	if (type == building_type::GENERIC_WORK) return capacity; // everyone there works there
	if (type == building_type::POLICE) return 2; // officers, however many cells
	return (capacity + 9) / 10;
}

uint32_t usual_capacity(const std::vector<transport_type>& types)
{
	const uint32_t EACH[] = { 100, 200, 500, 1000 };
	uint32_t capacity = 0;
	for (auto type : types) capacity += EACH[(size_t)type];
	return capacity;
}

void scenario_editor::start(const scenario& town, const std::string& filepath)
{
	m_town = town;
	m_filepath = filepath;
	m_unsaved = false;
	m_undo.clear();
	m_redo.clear();
}

std::string scenario_editor::open(const std::string& filepath)
{
	scenario town;
	std::string problem = load_scenario(town, filepath);
	if (problem.empty()) start(town, filepath);
	return problem;
}

std::string scenario_editor::save(const std::string& filepath)
{
	std::string problem = save_scenario(m_town, filepath);
	if (problem.empty())
	{
		m_filepath = filepath;
		m_unsaved = false;
	}
	return problem;
}

// Makes the change on a copy, and only keeps it if the town still makes sense.
std::string scenario_editor::apply(const std::function<std::string(scenario&)>& edit)
{
	scenario changed = m_town;
	std::string problem = edit(changed);
	if (problem.empty()) problem = check_scenario(changed);
	if (!problem.empty()) return problem;

	m_undo.push_back(std::move(m_town));
	m_town = std::move(changed);
	m_redo.clear();
	m_unsaved = true;

	size_t buildings = 0;
	for (auto& step : m_undo) buildings += step.buildings.size();
	while (m_undo.size() > 1 && (m_undo.size() > MAX_UNDO || buildings > MAX_UNDO_BUILDINGS))
	{
		buildings -= m_undo.front().buildings.size();
		m_undo.erase(m_undo.begin());
	}
	return "";
}

std::string scenario_editor::undo()
{
	if (m_undo.empty()) return "There is nothing to undo.";
	m_redo.push_back(std::move(m_town));
	m_town = std::move(m_undo.back());
	m_undo.pop_back();
	m_unsaved = true;
	return "";
}

std::string scenario_editor::redo()
{
	if (m_redo.empty()) return "There is nothing to redo.";
	m_undo.push_back(std::move(m_town));
	m_town = std::move(m_redo.back());
	m_redo.pop_back();
	m_unsaved = true;
	return "";
}

std::string scenario_editor::set(const std::string& name, const std::string& value)
{
	return apply([&](scenario& town) { return change_scenario(town, name, value); });
}

std::string scenario_editor::place(building_type type, uint32_t x, uint32_t y, const place_details& details)
{
	return apply([&](scenario& town) -> std::string
	{
		if (find_at(town.stations, x, y) != town.stations.end()) return "There is a station at " + square(x, y) + ". Clear it first.";
		scenario_building building = new_building(type, x, y, details);
		auto old = find_at(town.buildings, x, y);
		if (old == town.buildings.end()) town.buildings.push_back(building);
		else
		{
			*old = building;
			//and any other homes that shared the square go
			town.buildings.erase(std::remove_if(old + 1, town.buildings.end(), [=](auto& one) { return one.x == x && one.y == y; }), town.buildings.end());
		}
		return "";
	});
}

std::string scenario_editor::add_homes(uint32_t x, uint32_t y, const std::vector<uint32_t>& capacities, bool garden)
{
	return apply([&](scenario& town) -> std::string
	{
		if (capacities.empty()) return "Say how many each home holds.";
		if (find_at(town.stations, x, y) != town.stations.end()) return "There is a station at " + square(x, y) + ". Clear it first.";
		place_details details;
		details.garden = garden;
		for (uint32_t capacity : capacities)
		{
			details.capacity = capacity;
			town.buildings.push_back(new_building(building_type::HOUSE, x, y, details));
		}
		return "";
	});
}

std::string scenario_editor::fill(building_type type, area where, const place_details& details)
{
	auto [left, right] = std::minmax(where.x1, where.x2);
	auto [bottom, top] = std::minmax(where.y1, where.y2);
	return apply([&, left = left, right = right, bottom = bottom, top = top](scenario& town) -> std::string
	{
		if (right >= town.grid_size || top >= town.grid_size) return "Part of that area is outside the town.";

		std::unordered_map<uint64_t, size_t> buildings;
		std::unordered_map<uint64_t, size_t> stations;
		auto key = [](uint32_t x, uint32_t y) { return ((uint64_t)x << 32) | y; };
		std::vector<size_t> others; // homes that share a square with the one that will be replaced
		for (size_t i = 0; i < town.buildings.size(); i++)
		{
			const scenario_building& one = town.buildings[i];
			bool first = buildings.emplace(key(one.x, one.y), i).second;
			if (!first && one.x >= left && one.x <= right && one.y >= bottom && one.y <= top) others.push_back(i);
		}
		for (size_t i = 0; i < town.stations.size(); i++) stations[key(town.stations[i].x, town.stations[i].y)] = i;

		for (uint32_t y = bottom; y <= top; y++)
		{
			for (uint32_t x = left; x <= right; x++)
			{
				if (stations.count(key(x, y))) continue;
				scenario_building building = new_building(type, x, y, details);
				auto old = buildings.find(key(x, y));
				if (old != buildings.end()) town.buildings[old->second] = building;
				else town.buildings.push_back(building);
			}
		}
		for (size_t i = others.size(); i-- > 0;) town.buildings.erase(town.buildings.begin() + (std::ptrdiff_t)others[i]);
		return "";
	});
}

std::string scenario_editor::change(uint32_t x, uint32_t y, const place_details& details)
{
	return apply([&](scenario& town) -> std::string
	{
		auto station = find_at(town.stations, x, y);
		if (station != town.stations.end())
		{
			if (details.size || details.opens || details.closes) return "Stations do not have a size or opening hours.";
			if (details.beds) return "Only a hospital has beds.";
			station->staff = details.staff.value_or(station->staff);
			station->capacity = details.capacity.value_or(station->capacity);
			return "";
		}
		auto building = find_at(town.buildings, x, y);
		if (building == town.buildings.end()) return "There is nothing at " + square(x, y) + ".";
		auto there = std::count_if(building, town.buildings.end(), [=](auto& one) { return one.x == x && one.y == y; });
		if (there > 1) return "There are " + std::to_string(there) + " homes at " + square(x, y) + ". To change them, clear it first.";
		bool usual_beds = building->beds > 0 && building->beds == building->capacity;
		if (details.size)
		{
			// numbers nobody has chosen follow the size
			bool usual_people = building->capacity == usual_capacity(building->type, building->size);
			bool usual_workers = building->staff == usual_staff(building->type, building->capacity);
			building->size = *details.size;
			if (usual_people) building->capacity = usual_capacity(building->type, building->size);
			if (usual_workers) building->staff = usual_staff(building->type, building->capacity);
		}
		building->staff = details.staff.value_or(building->staff);
		building->capacity = details.capacity.value_or(building->capacity);
		building->beds = details.beds.value_or(usual_beds ? building->capacity : building->beds);
		building->opens = details.opens.value_or(building->opens);
		building->closes = details.closes.value_or(building->closes);
		return "";
	});
}

std::string scenario_editor::clear(area where)
{
	auto [left, right] = std::minmax(where.x1, where.x2);
	auto [bottom, top] = std::minmax(where.y1, where.y2);
	return apply([&, left = left, right = right, bottom = bottom, top = top](scenario& town) -> std::string
	{
		auto inside = [&](auto& item) { return item.x >= left && item.x <= right && item.y >= bottom && item.y <= top; };

		size_t cleared = std::erase_if(town.buildings, inside);

		// lines know stations by their place in the list, which moves when others are taken out
		const uint32_t GONE = UINT32_MAX;
		std::vector<uint32_t> new_place;
		std::vector<scenario_station> kept;
		for (auto& station : town.stations)
		{
			new_place.push_back(inside(station) ? GONE : (uint32_t)kept.size());
			if (!inside(station)) kept.push_back(station);
		}
		std::erase_if(town.doors, [&](auto& door) { return inside(door.building); });
		cleared += std::erase_if(town.car_parks, [&](auto& park) { return inside(park.where); });
		cleared += town.stations.size() - kept.size();
		town.stations = kept;
		for (auto& line : town.lines)
		{
			for (auto& stop : line.stops) stop = new_place[stop];
			std::erase(line.stops, GONE);
		}
		return cleared == 0 ? "There is nothing there to clear." : "";
	});
}

std::string scenario_editor::place_station(uint32_t x, uint32_t y, const std::vector<transport_type>& types, const place_details& details)
{
	return apply([&](scenario& town) -> std::string
	{
		if (details.size || details.opens || details.closes) return "Stations do not have a size or opening hours.";
		if (details.beds) return "Only a hospital has beds.";
		if (find_at(town.buildings, x, y) != town.buildings.end()) return "There is a building at " + square(x, y) + ". Clear it first.";

		scenario_station station;
		station.types = types;
		std::sort(station.types.begin(), station.types.end());
		station.types.erase(std::unique(station.types.begin(), station.types.end()), station.types.end());
		station.x = x;
		station.y = y;
		station.capacity = details.capacity.value_or(usual_capacity(station.types));
		station.staff = details.staff.value_or((station.capacity + 49) / 50);

		auto old = find_at(town.stations, x, y);
		if (old != town.stations.end()) *old = station;
		else town.stations.push_back(station);
		return "";
	});
}

std::string scenario_editor::add_line(const scenario_line& line)
{
	return apply([&](scenario& town) -> std::string { town.lines.push_back(line); return ""; });
}

std::string scenario_editor::remove_line(const std::string& name)
{
	return apply([&](scenario& town) { return std::erase_if(town.lines, [&](auto& line) { return line.name == name; }) ? "" : no_line(name); });
}

std::string scenario_editor::rename_line(const std::string& name, const std::string& new_name)
{
	return apply([&](scenario& town) -> std::string
	{
		scenario_line* line = find_line(town, name);
		if (!line) return no_line(name);
		line->name = new_name;
		return "";
	});
}

std::string scenario_editor::set_loop(const std::string& name, bool loop)
{
	return apply([&](scenario& town) -> std::string
	{
		scenario_line* line = find_line(town, name);
		if (!line) return no_line(name);
		line->loop = loop;
		return "";
	});
}

std::string scenario_editor::add_stop(const std::string& name, uint32_t x, uint32_t y, std::optional<size_t> position)
{
	return apply([&](scenario& town) -> std::string
	{
		scenario_line* line = find_line(town, name);
		if (!line) return no_line(name);
		auto station = find_at(town.stations, x, y);
		if (station == town.stations.end()) return "There is no station at " + square(x, y) + ".";
		size_t place = position.value_or(line->stops.size() + 1);
		if (place < 1 || place > line->stops.size() + 1) return "The line has " + std::to_string(line->stops.size()) + " stops, so there is no place " + std::to_string(place) + ".";
		line->stops.insert(line->stops.begin() + (place - 1), (uint32_t)(station - town.stations.begin()));
		return "";
	});
}

std::string scenario_editor::remove_stop(const std::string& name, size_t position)
{
	return apply([&](scenario& town) -> std::string
	{
		scenario_line* line = find_line(town, name);
		if (!line) return no_line(name);
		if (position < 1 || position > line->stops.size()) return "The line has " + std::to_string(line->stops.size()) + " stops, so there is no stop " + std::to_string(position) + ".";
		line->stops.erase(line->stops.begin() + (position - 1));
		return "";
	});
}

std::string scenario_editor::add_road(const scenario_road& road)
{
	return apply([&](scenario& town) -> std::string
	{
		town.roads.push_back(road);
		std::string problem = check_scenario(town); // before following it, as it could lead anywhere
		if (problem.empty()) join_roads(town);
		return problem;
	});
}

std::string scenario_editor::remove_road(const std::string& name)
{
	return apply([&](scenario& town) -> std::string
	{
		if (std::erase_if(town.roads, [&](auto& road) { return road.name == name; }) == 0) return "There is no road called " + name + ".";
		std::erase_if(town.changes, [&](auto& change) { return change.road == name; });
		std::erase_if(town.slowdowns, [&](auto& slowdown) { return slowdown.road == name; });
		drop_lost_doors(town);
		return "";
	});
}

std::string scenario_editor::change_road(const std::string& name, const scenario_road& road)
{
	return apply([&](scenario& town) -> std::string
	{
		scenario_road* old = find_road(town, name);
		if (!old) return "There is no road called " + name + ".";
		*old = road;
		for (auto& change : town.changes) if (change.road == name) change.road = road.name;
		for (auto& slowdown : town.slowdowns) if (slowdown.road == name) slowdown.road = road.name;
		drop_lost_doors(town);
		return check_and_join(town);
	});
}

std::string scenario_editor::add_junction(const std::string& name, road_point where)
{
	return apply([&](scenario& town) -> std::string
	{
		scenario_road* road = find_road(town, name);
		if (!road) return "There is no road called " + name + ".";
		auto& points = road->points;
		if (std::find(points.begin(), points.end(), where) != points.end()) return name + " already has a junction at " + square(where.x, where.y) + ".";
		for (size_t i = 1; i < points.size(); i++)
		{
			if (!on_the_way(points[i - 1], points[i], where)) continue;
			points.insert(points.begin() + i, where);
			return "";
		}
		return name + " does not go through " + square(where.x, where.y) + ".";
	});
}

std::string scenario_editor::move_junction(road_point from, road_point to)
{
	return apply([&](scenario& town) -> std::string
	{
		bool found = false;
		for (scenario_road& road : town.roads)
		{
			std::vector<road_point> moved;
			// The parts of the road either side shift with it, and turn a corner at their far ends to meet the rest. Were the
			// corner at this end they would still cross where they did.
			auto corner = [&](const road_point& other) { return other.y == from.y ? road_point{ other.x, to.y } : road_point{ to.x, other.y }; };
			auto add = [&](const road_point& next) { if (moved.empty() || !(moved.back() == next)) moved.push_back(next); };
			for (size_t i = 0; i < road.points.size(); i++)
			{
				bool here = road.points[i] == from;
				found = found || here;
				if (i > 0 && here) add(corner(road.points[i - 1]));
				if (i > 0 && !here && road.points[i - 1] == from) add(corner(road.points[i]));
				add(here ? to : road.points[i]);
			}
			road.points = moved;
		}
		if (!found) return "There is no junction at " + square(from.x, from.y) + ".";
		drop_lost_doors(town);
		for (auto& slowdown : town.slowdowns)
		{
			if (slowdown.part == slowed_part::WHOLE_ROAD) continue;
			for (road_point* end : { &slowdown.from, &slowdown.to }) if (*end == from) *end = to;
		}
		return check_and_join(town);
	});
}

std::string scenario_editor::remove_junction(road_point where)
{
	return apply([&](scenario& town) -> std::string
	{
		std::vector<road_point>* only = nullptr;
		size_t place = 0;
		for (scenario_road& road : town.roads)
		{
			for (size_t i = 0; i < road.points.size(); i++)
			{
				if (!(road.points[i] == where)) continue;
				if (only) return "Roads join at " + square(where.x, where.y) + ", so there has to be a junction.";
				only = &road.points;
				place = i;
			}
		}
		if (!only) return "There is no junction at " + square(where.x, where.y) + ".";
		if (place == 0 || place + 1 == only->size()) return "A road ends at " + square(where.x, where.y) + ", so there has to be a junction.";
		if (!on_the_way((*only)[place - 1], (*only)[place + 1], where)) return "A road turns at " + square(where.x, where.y) + ", so there has to be a junction.";
		only->erase(only->begin() + place);
		return "";
	});
}

std::string scenario_editor::set_car_park(road_point where, uint32_t spaces)
{
	return apply([&](scenario& town) -> std::string
	{
		std::erase_if(town.car_parks, [&](auto& park) { return park.where == where; });
		town.car_parks.push_back({ where, spaces });
		return "";
	});
}

std::string scenario_editor::remove_car_park(road_point where)
{
	return apply([&](scenario& town) -> std::string
	{
		return std::erase_if(town.car_parks, [&](auto& park) { return park.where == where; }) ? ""
			: "Nobody has chosen how many cars can park at " + square(where.x, where.y) + ".";
	});
}

std::string scenario_editor::add_change(const scenario_change& change)
{
	return apply([&](scenario& town) -> std::string
	{
		auto later = [](const scenario_change& one, const scenario_change& other) { return one.minute < other.minute; };
		town.changes.insert(std::upper_bound(town.changes.begin(), town.changes.end(), change, later), change);
		return "";
	});
}

std::string scenario_editor::remove_change(size_t position)
{
	return apply([&](scenario& town) -> std::string
	{
		if (position < 1 || position > town.changes.size()) return "There is no change number " + std::to_string(position) + ".";
		town.changes.erase(town.changes.begin() + (position - 1));
		return "";
	});
}

std::string scenario_editor::add_slowdown(const scenario_slowdown& slowdown)
{
	return apply([&](scenario& town) -> std::string
	{
		const scenario_road* road = find_road(town, slowdown.road);
		if (road && !road->by_car && !road->by_bus) return "Neither cars nor buses use " + slowdown.road + ", and nobody else is slowed down.";
		auto later = [](const scenario_slowdown& one, const scenario_slowdown& other) { return one.starts < other.starts; };
		town.slowdowns.insert(std::upper_bound(town.slowdowns.begin(), town.slowdowns.end(), slowdown, later), slowdown);
		return "";
	});
}

std::string scenario_editor::remove_slowdown(size_t position)
{
	return apply([&](scenario& town) -> std::string
	{
		if (position < 1 || position > town.slowdowns.size()) return "There is no slowdown number " + std::to_string(position) + ".";
		town.slowdowns.erase(town.slowdowns.begin() + (position - 1));
		return "";
	});
}

std::string scenario_editor::choose_door(road_point building, road_point onto)
{
	return apply([&](scenario& town) -> std::string
	{
		std::erase_if(town.doors, [&](auto& door) { return door.building == building; });
		town.doors.push_back({ building, onto });
		return "";
	});
}

std::string scenario_editor::remove_door(road_point building)
{
	return apply([&](scenario& town) -> std::string
	{
		return std::erase_if(town.doors, [&](auto& door) { return door.building == building; }) ? ""
			: "Nobody has chosen a door at " + square(building.x, building.y) + ".";
	});
}
