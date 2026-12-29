#pragma once

// Everything that can be done to a scenario while editing it, with undo. Both the command-line editor and the
// graphical one are meant to make their changes through this, so that they follow the same rules.

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "Scenario.h"

// What to change about a building or station. Anything left empty stays as it is, or gets its usual value when new.
struct place_details
{
	std::optional<building_size> size;
	std::optional<uint32_t> staff;
	std::optional<uint32_t> capacity;
	std::optional<uint32_t> opens;
	std::optional<uint32_t> closes;
	std::optional<bool> garden; // houses only
	std::optional<uint32_t> beds; // hospitals only
};

struct area
{
	uint32_t x1, y1, x2, y2; // two opposite corners, both included, in any order
};

// Every change either works completely and can be undone, or returns a sentence saying why not and changes nothing.
class scenario_editor
{
public:
	const scenario& town() const { return m_town; }
	const std::string& filepath() const { return m_filepath; }
	bool unsaved() const { return m_unsaved; }

	// Begin again with this town and nothing to undo. The path is where a new town will be saved.
	void start(const scenario& town, const std::string& filepath = "");
	std::string open(const std::string& filepath);
	std::string save(const std::string& filepath);

	std::string set(const std::string& name, const std::string& value);

	std::string place(building_type type, uint32_t x, uint32_t y, const place_details& details = {}); // replaces what is built there
	std::string fill(building_type type, area where, const place_details& details = {});              // goes around stations
	// A home for each number, holding that many, beside any homes already on the square. Only homes can share one.
	std::string add_homes(uint32_t x, uint32_t y, const std::vector<uint32_t>& capacities, bool garden);
	std::string change(uint32_t x, uint32_t y, const place_details& details);                       // not where homes share a square
	std::string clear(area where); // lines no longer stop at a station that is cleared

	std::string place_station(uint32_t x, uint32_t y, const std::vector<transport_type>& types, const place_details& details = {});

	std::string add_line(const scenario_line& line);
	std::string remove_line(const std::string& name);
	std::string rename_line(const std::string& name, const std::string& new_name);
	std::string set_loop(const std::string& name, bool loop);
	std::string add_stop(const std::string& line, uint32_t x, uint32_t y, std::optional<size_t> position = {}); // the first is 1
	std::string remove_stop(const std::string& line, size_t position);

	std::string add_road(const scenario_road& road); // joining it to the others wherever it crosses or touches them
	std::string remove_road(const std::string& name); // and any door that was chosen to be on it, as with change_road and move_junction
	std::string change_road(const std::string& name, const scenario_road& road); // to this, name and all
	std::string add_junction(const std::string& road, road_point where);  // somewhere it already goes through
	std::string move_junction(road_point from, road_point to);            // with every road that goes through it
	std::string remove_junction(road_point where);                        // where one road carries straight on
	std::string choose_door(road_point building, road_point onto);
	std::string remove_door(road_point building); // back to the nearest road

	std::string set_car_park(road_point where, uint32_t spaces); // in place of whatever would be there; 0 for none
	std::string remove_car_park(road_point where);               // back to the usual number

	std::string add_change(const scenario_change& change); // kept in order of time
	std::string remove_change(size_t position);            // the first is 1
	std::string add_slowdown(const scenario_slowdown& slowdown); // kept in order of when they start; town().slowdowns lists them
	std::string remove_slowdown(size_t position);                // the first is 1

	std::string undo();
	std::string redo();

private:
	scenario m_town;
	std::string m_filepath;
	bool m_unsaved = false;
	std::vector<scenario> m_undo;
	std::vector<scenario> m_redo;

	std::string apply(const std::function<std::string(scenario&)>& edit);
};

// Names as typed and shown, such as "place-of-worship", "large" and "light-rail"
std::string type_name(building_type type);
std::string type_name(building_size size);
std::string type_name(transport_type type);
std::string type_name(road_type type);
std::string type_name(road_user type);
bool find_type(const std::string& name, building_type& type);
bool find_type(const std::string& name, building_size& size);
bool find_type(const std::string& name, transport_type& type);
bool find_type(const std::string& name, road_type& type);
bool find_type(const std::string& name, road_user& type);

// A new road of this type: who may use it and how fast they go, until something else is asked for.
scenario_road usual_road(road_type type);

// Assumed values for a new building or station. The public buildings and transport match the simulation's Constants.h.
uint32_t usual_capacity(building_type type, building_size size);
uint32_t usual_staff(building_type type, uint32_t capacity);
uint32_t usual_capacity(const std::vector<transport_type>& types);
