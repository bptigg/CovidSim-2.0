#include <algorithm>
#include <map>
#include <random>
#include <set>
#include <sstream>

#include "harness.h"

#include "EditorCommands.h"
#include "Roads.h"
#include "Simulation.h"

// Where cars may stand, what happens when there is no room, and that no place ever holds more than it should.

namespace
{
	scenario_road road(const std::string& name, std::vector<road_point> points, road_type type = road_type::STREET)
	{
		scenario_road one = usual_road(type);
		one.name = name;
		one.points = points;
		one.speed = 0;
		return one;
	}

	scenario_building building_at(uint32_t x, uint32_t y, building_type type, uint32_t capacity, uint32_t staff = 0)
	{
		scenario_building one;
		one.type = type;
		one.x = x;
		one.y = y;
		one.capacity = capacity;
		one.staff = staff;
		return one;
	}

	// Eight houses at one end of a long road, and work or anything else at the other, with one street across each end.
	scenario commuters(building_type to = building_type::GENERIC_WORK, uint32_t staff = 16)
	{
		scenario town;
		town.grid_size = 80;
		town.people = 16;
		town.behaviour = behaviour_model::TIMETABLE;
		town.travel.walk_with_purpose = town.travel.leave_early_for_work = town.travel.real_speeds = true;
		town.cars.owned = town.cars.drivers = 1;
		town.cars.second_car = 0;
		town.cars.family_lifts = town.cars.friend_lifts = 0;
		town.roads = { road("Homes", { { 4, 1 }, { 4, 20 } }), road("Between", { { 4, 10 }, { 70, 10 } }, road_type::ROAD), road("Works", { { 70, 4 }, { 70, 16 } }) };
		for (uint32_t i = 0; i < 8; i++) town.buildings.push_back(building_at(3, 6 + i, building_type::HOUSE, 2));
		town.buildings.push_back(building_at(71, 10, to, 40, staff));
		town.ages.percentage[0] = town.ages.percentage[1] = 0;
		town.ages.percentage[2] = 100;
		town.ages.percentage[3] = town.ages.percentage[4] = 0;
		join_roads(town);
		return town;
	}

	// Follows every car, checking each minute that no group of spaces holds more than it has, that each car that is parked is in
	// one that is counted, and that none is lost.
	struct watched
	{
		Simulation simulation;
		size_t too_many = 0, wrong = 0, driving_nowhere = 0;
		int minutes = 0;

		watched(const simulation_options& options) : simulation(options) { look(); }
		void look()
		{
			const Parking& parking = simulation.cars.parking();
			std::map<int, uint32_t> there, reserved;
			std::map<std::pair<uint32_t, uint32_t>, uint32_t> on_square;
			for (auto& car : simulation.cars.all())
			{
				const Places::building& here = simulation.places.at(car.place);
				reserved[car.own_space]++;
				if (car.moving) { driving_nowhere += here.inside.empty(); continue; }
				on_square[{ here.x, here.y }]++;
				if (car.space == NOWHERE) { wrong += !car.no_space; continue; }
				const Parking::group& in = parking.groups()[(size_t)car.space];
				wrong += car.no_space || in.x != here.x || in.y != here.y;
				bool at_home = car.space == car.own_space;
				if (!at_home) there[car.space]++;
				wrong += car.taken_by == NOWHERE && !at_home;
			}
			for (size_t i = 0; i < parking.groups().size(); i++)
			{
				const Parking::group& one = parking.groups()[i];
				too_many += one.parked + one.reserved > one.spaces;
				wrong += one.parked != there[(int)i] || one.reserved != reserved[(int)i];
			}
			for (auto& [where, count] : on_square) wrong += parking.parked_at(where.first, where.second) != count;
		}
		void run_to(int day, int minute) { while (minutes < (day - 1) * 1440 + minute) { simulation.step(); minutes++; look(); } }
		size_t at(int place) const
		{
			size_t count = 0;
			for (auto& agent : simulation.agents) count += agent->get_inside() == place;
			return count;
		}
		size_t cars_at_home() const
		{
			size_t count = 0;
			for (auto& car : simulation.cars.all()) count += !car.moving && car.space == car.own_space;
			return count;
		}
		size_t taken(parking_kind kind) const { return simulation.cars.parking().all_of(kind).taken; }
		size_t turned_away() const
		{
			size_t count = 0;
			for (size_t kind = 0; kind < (size_t)parking_kind::COUNT; kind++) count += simulation.cars.parking().all_of((parking_kind)kind).turned_away;
			return count;
		}
	};

	std::string run(scenario_editor& editor, const std::string& command, std::string* said = nullptr)
	{
		std::ostringstream out;
		std::string problem = run_command(editor, command, out);
		if (said) *said = out.str();
		return problem;
	}
}

TEST("parking: every number can be set, saved, and written as commands, and a town that sets none has no more in its file")
{
	scenario town;
	const std::vector<std::pair<std::string, std::string>> SETTINGS = { { "parking.limits", "off" }, { "parking.drives", "0.6" }, { "parking.drive_spaces", "2" },
		{ "parking.kerb", "7.5" }, { "parking.kerb_on_roads", "1" }, { "parking.kerb_without_roads", "3" }, { "parking.at_work", "0.4" }, { "parking.at_school", "0.2" },
		{ "parking.at_hospital", "0.1" }, { "parking.at_venues", "0.25" }, { "parking.home_walk", "4" }, { "parking.furthest_walk", "9" }, { "parking.tries", "2" } };
	CHECK(town.parking.limits);
	CHECK_EQUAL(town.parking.drives, 1.0);
	for (auto& [name, value] : SETTINGS)
	{
		CHECK_EQUAL(change_scenario(town, name, value), "");
		CHECK(describe_scenario(town).find(name + " = " + value + "\n") != std::string::npos);
	}
	std::string path = harness::temp_file("covidsim_parking.cvsn");
	CHECK_EQUAL(save_scenario(town, path), "");
	scenario loaded;
	CHECK_EQUAL(load_scenario(loaded, path), "");
	CHECK(loaded == town);
	scenario_editor copy;
	copy.start(scenario());
	std::istringstream script(write_script(town));
	for (std::string line; std::getline(script, line);) CHECK_EQUAL(run(copy, line), "");
	CHECK(copy.town() == town);

	CHECK_EQUAL(save_scenario(scenario(), path), "");
	std::ifstream file(path, std::ios::binary);
	CHECK(std::string(std::istreambuf_iterator<char>(file), {}).find("PARK") == std::string::npos);
	for (std::string mistake : { "parking.drives 1.5", "parking.kerb -1", "parking.home_walk 100", "parking.tries 0" })
	{
		scenario_editor editor;
		editor.start(scenario());
		if (run(editor, "set " + mistake).empty()) CHECK_EQUAL(mistake, "refused");
	}
}

TEST("parking: how many spaces there are goes by the kind of place, its staff or its visitors, and the kind of road")
{
	scenario town = commuters();
	town.buildings[8].staff = 16;
	town.buildings.push_back(building_at(60, 20, building_type::PRIMARY_SCHOOL, 100, 10));
	town.buildings.push_back(building_at(61, 20, building_type::HOSPITAL, 100, 30));
	town.buildings.push_back(building_at(62, 20, building_type::PUB, 60, 10));
	town.buildings.push_back(building_at(63, 20, building_type::PARK, 100));
	Places places(town);
	Parking parking(town, places);
	auto spaces = [&](const Parking& of, uint32_t x, uint32_t y) { int count = -1; for (auto& one : of.groups()) if (one.x == x && one.y == y) count = std::max(count, 0) + (int)one.spaces; return count; };
	CHECK_EQUAL(spaces(parking, 71, 10), 8);  // half of sixteen
	CHECK_EQUAL(spaces(parking, 60, 20), 3);
	CHECK_EQUAL(spaces(parking, 61, 20), 9);
	CHECK_EQUAL(spaces(parking, 62, 20), 10); // a fifth of the fifty who are not staff
	CHECK_EQUAL(spaces(parking, 63, 20), 20);
	CHECK_EQUAL(spaces(parking, 4, 5), 10);   // street
	CHECK_EQUAL(spaces(parking, 30, 10), 0);  // road
	CHECK_EQUAL(spaces(parking, 4, 10), 0);   // where they cross
	CHECK_EQUAL(spaces(parking, 40, 40), -1);
	town.metres_per_square = 40;
	CHECK_EQUAL(spaces(Parking(town, places), 4, 5), 5);
	town.roads.clear();
	CHECK_EQUAL(spaces(Parking(town, places), 3, 6), 4);
	CHECK_EQUAL(spaces(Parking(town, places), 62, 20), 14);
	town.parking.limits = false;
	CHECK(Parking(town, places).groups().empty());
}

TEST("parking: every car has a space of its own, on the drive or not far down the street, or the household goes without it")
{
	simulation_options options;
	options.seed = 2;
	options.town = commuters();
	auto count = [&](size_t& on_drives, size_t& on_kerbs)
	{
		watched town(options);
		on_drives = on_kerbs = 0;
		for (auto& car : town.simulation.cars.all())
		{
			const Parking::group& own = town.simulation.cars.parking().groups()[(size_t)car.own_space];
			(own.kind == parking_kind::DRIVE ? on_drives : on_kerbs)++;
			const Places::building& house = town.simulation.places.at(car.house);
			if (own.kind == parking_kind::DRIVE) CHECK_EQUAL(own.place, (int)car.house);
			CHECK(town.simulation.routes.walk_minutes(house.x, house.y, own.x, own.y) <= 5);
		}
		CHECK_EQUAL(town.cars_at_home(), town.simulation.cars.all().size());
		CHECK_EQUAL(town.too_many + town.wrong, 0u);
		return town.simulation.cars.troubles().no_car;
	};
	size_t on_drives, on_kerbs;
	CHECK_EQUAL(count(on_drives, on_kerbs), 0u);
	CHECK_EQUAL(on_drives, 8u);
	CHECK_EQUAL(on_kerbs, 0u);
	options.town.cars.second_car = 1;
	CHECK_EQUAL(count(on_drives, on_kerbs), 0u);
	CHECK_EQUAL(on_drives, 8u);
	CHECK_EQUAL(on_kerbs, 8u);
	options.town.parking.kerb = 0.4; // which is one on each square of street
	options.town.parking.drives = 0;
	size_t without = count(on_drives, on_kerbs);
	CHECK_EQUAL(on_drives, 0u);
	CHECK(on_kerbs >= 8 && without > 0);
	CHECK_EQUAL(on_kerbs + without, 16u);
	options.town.parking.kerb = 0;
	CHECK_EQUAL(count(on_drives, on_kerbs), 16u);
	CHECK_EQUAL(on_drives + on_kerbs, 0u);
}

TEST("parking: when the nearest spaces are full people try the next, nowhere holds more than it has room for, and spaces come free again")
{
	simulation_options options;
	options.seed = 2;
	options.town = commuters();
	options.town.parking.at_work = 0.125; // two spaces, and then one on each square of the street outside
	options.town.parking.kerb = 1;
	watched town(options);
	for (int day = 1; day <= 3; day++)
	{
		size_t turned_away = town.turned_away();
		town.run_to(day, 12 * 60);
		CHECK(town.at(8) >= 14); // somebody may be ill
		CHECK_EQUAL(town.taken(parking_kind::STAFF), 2u);
		CHECK_EQUAL(town.taken(parking_kind::KERB), 8 - 2 - town.cars_at_home());
		CHECK(town.taken(parking_kind::KERB) > 0);
		CHECK(town.turned_away() > turned_away);
		town.run_to(day, 23 * 60);
		CHECK_EQUAL(town.taken(parking_kind::STAFF) + town.taken(parking_kind::KERB), 0u);
		CHECK_EQUAL(town.cars_at_home(), 8u);
		CHECK_EQUAL(town.at(8), 0u);
	}
	CHECK(town.simulation.cars.troubles().searching > 0);
	CHECK(town.simulation.cars.troubles().walking > 0);
	CHECK(town.simulation.cars.walks_back() > 0);
	CHECK_EQUAL(town.simulation.cars.troubles().no_space, 0u);
	CHECK_EQUAL(town.too_many + town.wrong + town.driving_nowhere, 0u);
}

TEST("parking: somebody who finds nowhere takes the car home and goes some other way, and does not try again that day")
{
	simulation_options options;
	options.seed = 2;
	options.town = commuters();
	options.town.parking.at_work = 0.0625; // one space, and no more anywhere
	options.town.parking.kerb = 0;
	watched town(options);
	town.run_to(1, 12 * 60);
	CHECK_EQUAL(town.taken(parking_kind::STAFF), 1u);
	CHECK_EQUAL(town.cars_at_home(), 7u);
	CHECK(town.at(8) >= 14); // somebody may be ill
	size_t gone_home = town.simulation.cars.troubles().gone_home;
	CHECK(gone_home > 0 && gone_home <= 7);
	CHECK_EQUAL(town.turned_away(), gone_home);
	CHECK_EQUAL(town.simulation.cars.troubles().dropped, 0u);
	town.run_to(1, 23 * 60);
	CHECK_EQUAL(town.cars_at_home(), 8u);
	town.run_to(2, 12 * 60);
	CHECK(town.simulation.cars.troubles().gone_home > gone_home); // a new day, and they are hopeful again
	CHECK_EQUAL(town.too_many + town.wrong + town.driving_nowhere, 0u);
}

TEST("parking: with nothing free within reach, people take the nearest space there is, unless they may as well walk from home")
{
	simulation_options options;
	options.seed = 2;
	options.town = commuters();
	options.town.parking.at_work = 0.0625;
	options.town.parking.kerb = 0;
	options.town.car_parks = { { { 50, 9 }, 4 }, { { 40, 9 }, 20 } }; // twenty minutes' walk away, and thirty
	watched town(options);
	town.run_to(1, 12 * 60);
	size_t left_home = 8 - town.cars_at_home();
	CHECK(left_home > 5);
	CHECK_EQUAL(town.simulation.cars.troubles().gone_home, 0u);
	CHECK_EQUAL(town.taken(parking_kind::STAFF), 1u);
	CHECK_EQUAL(town.taken(parking_kind::CAR_PARK), left_home - 1);
	uint32_t nearer = town.simulation.cars.parking().parked_at(50, 9), further = town.simulation.cars.parking().parked_at(40, 9);
	CHECK_EQUAL(nearer, 4u);
	CHECK(further > 0);
	CHECK(town.at(8) >= 14);
	town.run_to(1, 23 * 60);
	CHECK_EQUAL(town.cars_at_home(), 8u);
	CHECK_EQUAL(town.too_many + town.wrong + town.driving_nowhere, 0u);

	options.town.car_parks = { { { 2, 1 }, 20 } }; // the wrong side of home
	watched too_far(options);
	too_far.run_to(1, 12 * 60);
	CHECK(too_far.simulation.cars.troubles().gone_home > 0);
	CHECK_EQUAL(too_far.taken(parking_kind::CAR_PARK), 0u);
	CHECK_EQUAL(too_far.cars_at_home(), 7u);
}

TEST("parking: drivers remember the last three places they found full until four in the morning, and keep away from them")
{
	simulation_options options;
	options.seed = 2;
	options.town = commuters();
	options.town.parking.at_work = 0.0625;
	options.town.parking.kerb = 0.4; // one on each square
	options.town.parking.tries = 6;
	options.town.cars.second_car = 1;
	watched town(options);
	size_t most = 0, some = 0;
	for (int minute = 1; minute <= 1440 + 4 * 60 + 1; minute++)
	{
		town.run_to(1, minute);
		for (size_t person = 0; person < town.simulation.agents.size(); person++)
		{
			std::vector<int> known = town.simulation.cars.knows_to_be_full(person);
			most = std::max(most, known.size());
			some += minute == 1440 && !known.empty();
			CHECK_EQUAL(std::set<int>(known.begin(), known.end()).size(), known.size()); // or they would have gone back to one
			if (minute == 1440 + 4 * 60 + 1) CHECK_EQUAL(known.size(), 0u);
		}
	}
	CHECK_EQUAL(most, 3u);
	CHECK(some > 0);
}

TEST("parking: the number of spaces on a square can be chosen, whatever is there")
{
	scenario_editor editor;
	scenario town = commuters();
	editor.start(town);
	std::string said;
	run(editor, "car-parks", &said);
	CHECK(said.find("usual") != std::string::npos);
	for (std::string command : { "car-park 71 10 spaces=3", "car-park 3 6 spaces=2", "car-park 3 7 spaces=0", "car-park 4 5 spaces=1", "car-park 30 30 spaces=1", "car-park 30 30 spaces=50" }) CHECK_EQUAL(run(editor, command), "");
	CHECK_EQUAL(editor.town().car_parks.size(), 5u);
	run(editor, "car-parks", &said);
	CHECK(said.find("30 30: 50 spaces") != std::string::npos && said.find("4 5: 1 space\n") != std::string::npos);
	for (std::string mistake : { "car-park 71 10", "car-park 71 10 5", "car-park 80 80 spaces=3", "car-park 1 1 spaces=-4", "remove-car-park 9 9" }) if (run(editor, mistake).empty()) CHECK_EQUAL(mistake, "refused");

	std::string path = harness::temp_file("covidsim_car_parks.cvsn");
	CHECK_EQUAL(save_scenario(editor.town(), path), "");
	scenario loaded;
	CHECK_EQUAL(load_scenario(loaded, path), "");
	CHECK(loaded == editor.town());
	scenario_editor copy;
	copy.start(scenario());
	std::istringstream script(write_script(editor.town()));
	for (std::string line; std::getline(script, line);) CHECK_EQUAL(run(copy, line), "");
	CHECK(copy.town() == editor.town());

	simulation_options options;
	options.seed = 2;
	options.town = editor.town();
	options.town.cars.second_car = 1;
	watched watching(options);
	auto of = [&](uint32_t x, uint32_t y) { const Parking::group* found = nullptr; for (auto& one : watching.simulation.cars.parking().groups()) if (one.x == x && one.y == y) found = &one; return found; };
	CHECK(of(71, 10)->spaces == 3 && of(71, 10)->kind == parking_kind::STAFF);
	CHECK(of(3, 6)->spaces == 2 && of(3, 6)->reserved == 2);  // both of the household's cars
	CHECK(of(3, 7)->spaces == 0 && of(3, 7)->reserved == 0);
	CHECK(of(4, 5)->spaces == 1 && of(4, 5)->kind == parking_kind::CAR_PARK);
	CHECK(of(30, 30)->spaces == 50);

	CHECK_EQUAL(run(editor, "remove-car-park 30 30"), "");
	CHECK_EQUAL(run(editor, "clear 71 10"), "");
	CHECK_EQUAL(editor.town().car_parks.size(), 3u);
	CHECK_EQUAL(run(editor, "undo"), "");
	CHECK_EQUAL(run(editor, "undo"), "");
	CHECK(editor.town() == loaded);
}

TEST("parking: a car kept down the street is walked to, by whoever drives it, whoever goes with them and whoever gives a lift")
{
	simulation_options options;
	options.seed = 2;
	options.town = commuters(building_type::SECONDARY_SCHOOL, 2);
	options.town.parking.drives = 0;
	options.town.cars.family_lifts = 1;
	options.town.people = 24;
	for (int i = 0; i < 8; i++) options.town.buildings[i].capacity = 3;
	options.town.ages.percentage[2] = 60;
	options.town.ages.percentage[1] = 40;
	size_t in_the_street = 0, lifts = 0, journeys = 0;
	for (options.seed = 1; options.seed <= 5; options.seed++)
	{
		watched town(options);
		CHECK_EQUAL(town.simulation.cars.all().size(), 8u);
		for (int minute = 1; minute < 2 * 1440; minute++)
		{
			town.run_to(1, minute);
			for (auto& car : town.simulation.cars.all()) if (car.taken_by != NOWHERE && !car.moving && car.space == car.own_space) in_the_street++;
		}
		lifts += town.simulation.cars.family_lifts();
		journeys += town.simulation.cars.journeys();
		CHECK_EQUAL(town.cars_at_home(), 8u);
		for (auto& car : town.simulation.cars.all()) CHECK_EQUAL(car.taken_by, NOWHERE);
		CHECK_EQUAL(town.too_many + town.wrong + town.driving_nowhere, 0u);
	}
	CHECK(in_the_street > 0);
	CHECK(lifts > 5);
	CHECK(journeys > lifts);
}

TEST("parking: the time a journey is reckoned to take has the walks in it")
{
	simulation_options options;
	options.seed = 2;
	options.town = commuters();
	options.town.parking.at_work = 0;
	watched town(options);
	const Simulation& simulation = town.simulation;
	// from the drive: a minute to get in, sixty-six squares and a bit of driving, one to park, and a step or two from the street
	size_t driver = 0;
	while (!simulation.cars.can_drive(driver)) driver++;
	const Agent& agent = *simulation.agents[driver];
	double reckoned = simulation.travel->minutes_to(driver, 8, agent);
	CHECK(reckoned > 14 && reckoned < 24);
	options.town.parking.drives = 0;
	watched down_the_street(options);
	double further = down_the_street.simulation.travel->minutes_to(driver, 8, *down_the_street.simulation.agents[driver]);
	CHECK(further > reckoned && further < reckoned + 8);
}

TEST("parking: a week in a crowded town leaves no place over its limit, no car unaccounted for and nobody stuck")
{
	for (bool roads : { true, false })
	{
		simulation_options options;
		options.seed = roads ? 3 : 4;
		scenario& town = options.town;
		town.grid_size = 40;
		town.people = 300;
		town.cars.owned = 1;
		town.cars.furthest_walk = 5;
		town.travel.walk_with_purpose = town.travel.leave_early_for_work = town.travel.leave_in_time = town.travel.real_speeds = true;
		town.meet_ups = 0.5;
		town.parking.drives = 0.3;
		town.parking.kerb = 2;
		town.parking.kerb_without_roads = 1;
		town.parking.at_work = 0.1;
		town.parking.at_venues = 0.04;
		for (uint32_t i = 0; i < 36; i++) for (uint32_t row : { 5, 15, 25 }) town.buildings.push_back(building_at(2 + i, row, building_type::HOUSE, 3));
		town.buildings.push_back(building_at(20, 36, building_type::GENERIC_WORK, 200, 120));
		town.buildings.push_back(building_at(5, 36, building_type::PUB, 80, 6));
		town.buildings.push_back(building_at(35, 36, building_type::SUPERMARKET, 80, 8));
		town.buildings.push_back(building_at(30, 36, building_type::HOSPITAL, 50, 10));
		if (roads) for (uint32_t line : { 1, 6, 16, 26, 37 })
		{
			town.roads.push_back(road("A" + std::to_string(line), { { 1, line }, { 38, line } }));
			town.roads.push_back(road("U" + std::to_string(line), { { line, 1 }, { line, 38 } }));
		}
		join_roads(town);
		CHECK_EQUAL(check_scenario(town), "");
		watched watching(options);
		watching.simulation.infection->start_them_off(std::vector<std::shared_ptr<Agent>>(watching.simulation.agents.begin(), watching.simulation.agents.begin() + 40));
		std::vector<std::pair<unsigned int, unsigned int>> at(town.people);
		std::vector<int> still(town.people, 0);
		size_t stuck = 0;
		for (int minute = 1; minute <= 10 * 1440; minute++)
		{
			watching.run_to(1, minute);
			for (size_t i = 0; i < still.size(); i++)
			{
				const Agent& agent = *watching.simulation.agents[i];
				bool idle = agent.get_inside() == NOWHERE && agent.get_location() == at[i] && agent.get_infection_state() != Agent::infection_state::DEAD;
				still[i] = idle ? still[i] + 1 : 0;
				at[i] = agent.get_location();
				stuck += still[i] == 120;
			}
		}
		const Cars::parking_troubles& troubles = watching.simulation.cars.troubles();
		std::cout << "    " << (roads ? "roads" : "no roads") << ": " << watching.simulation.cars.all().size() << " cars, " << troubles.no_car << " done without, " << watching.simulation.cars.journeys() << " journeys, "
			<< watching.turned_away() << " turned away, " << troubles.gone_home << " taken home, " << troubles.dropped << " dropped, " << troubles.no_space << " with no space\n";
		CHECK(watching.simulation.cars.journeys() > 300);
		CHECK(watching.turned_away() > 20);
		CHECK_EQUAL(stuck, 0u);
		CHECK_EQUAL(watching.too_many, 0u);
		CHECK_EQUAL(watching.wrong, 0u);
		CHECK_EQUAL(watching.driving_nowhere, 0u);
	}
}

TEST("parking: with the street to work closed, cars go to the nearest space an open road leads to, and none goes to a closed one")
{
	simulation_options options;
	options.seed = 2;
	options.town = commuters();
	options.town.buildings[8].y = 16; // up the street from where the road joins it
	options.town.parking.at_work = 0.25;
	options.town.car_parks = { { { 58, 9 }, 5 }, { { 50, 9 }, 20 } };
	join_roads(options.town);
	options.town.changes = { { change_type::ROAD_CLOSES, 60, "Works" }, { change_type::ROAD_REOPENS, 1440 + 60, "Works" }, { change_type::ROAD_CLOSES, 1440 + 720, "Works" },
		{ change_type::ROAD_REOPENS, 2 * 1440 + 720, "Works" } };
	watched town(options);
	town.run_to(1, 12 * 60);
	size_t out = 8 - town.cars_at_home();
	CHECK(out > 5);
	CHECK_EQUAL(town.simulation.cars.parking().parked_at(58, 9), 5u);
	CHECK_EQUAL(town.simulation.cars.parking().parked_at(50, 9), out - 5);
	CHECK_EQUAL(town.simulation.cars.parked_short(), out);
	CHECK(town.at(8) >= 14);
	town.run_to(1, 23 * 60);
	CHECK_EQUAL(town.cars_at_home(), 8u);
	// open again, and then it closes with the cars at work, which keep their spaces while their drivers walk
	town.run_to(2, 11 * 60);
	uint32_t at_work = town.simulation.cars.parking().parked_at(71, 16);
	CHECK_EQUAL(at_work, 4u);
	size_t home = town.cars_at_home();
	town.run_to(3, 5 * 60);
	CHECK_EQUAL(town.simulation.cars.parking().parked_at(71, 16), 4u);
	CHECK_EQUAL(town.cars_at_home(), home);
	CHECK_EQUAL(town.at(8), 0u);
	town.run_to(4, 23 * 60);
	CHECK_EQUAL(town.cars_at_home(), 8u);
	CHECK_EQUAL(town.too_many + town.wrong + town.driving_nowhere, 0u);
}

TEST("parking: a car with no space is moved in the night, to its own if it can be got there and to the nearest free one if not")
{
	size_t without = 0;
	for (int minute = 2; minute < 16; minute += 3) // of the drive, when the driver dies
	{
		simulation_options options;
		options.seed = 2;
		options.town = commuters();
		watched town(options);
		while (town.simulation.cars.journeys() == 0 && town.minutes < 1440) town.run_to(1, town.minutes + 1);
		town.run_to(1, town.minutes + minute);
		size_t which = 0;
		while (which < 7 && !town.simulation.cars.all()[which].moving) which++;
		const Cars::car& car = town.simulation.cars.all()[which];
		if (!car.moving) continue;
		town.simulation.agents[(size_t)car.taken_by]->set_infection_state(Agent::infection_state::DEAD);
		town.run_to(1, 23 * 60);
		without += car.no_space;
		CHECK(car.space != car.own_space);
		town.run_to(2, 5 * 60);
		CHECK(!car.no_space && car.space == car.own_space && car.taken_by == NOWHERE);
		CHECK_EQUAL(town.too_many + town.wrong + town.driving_nowhere, 0u);
	}
	CHECK(without > 0);

	// the only space at work is taken, the road home has closed, and what is free is further from work than home is
	simulation_options options;
	options.seed = 2;
	options.town = commuters();
	options.town.roads[1].points = { { 1, 10 }, { 70, 10 } };
	join_roads(options.town);
	options.town.parking.at_work = options.town.parking.kerb = 0;
	options.town.car_parks = { { { 68, 9 }, 1 }, { { 1, 11 }, 10 } };
	watched open(options);
	while (open.simulation.cars.troubles().searching == 0 && open.simulation.cars.troubles().gone_home == 0 && open.minutes < 1440) open.run_to(1, open.minutes + 1); // until one is turned away
	options.town.changes = { { change_type::ROAD_CLOSES, (uint32_t)open.minutes - 3, "Homes" }, { change_type::ROAD_REOPENS, 2 * 1440 + 60, "Homes" } };
	watched town(options);
	town.run_to(1, 12 * 60);
	std::vector<size_t> had_none;
	for (size_t i = 0; i < 8; i++) if (town.simulation.cars.all()[i].no_space) had_none.push_back(i);
	CHECK(had_none.size() > 0);
	for (size_t i : had_none) town.simulation.agents[(size_t)town.simulation.cars.all()[i].taken_by]->set_infection_state(Agent::infection_state::DEAD); // or they would fetch it
	town.run_to(2, 4 * 60 - 1);
	for (size_t i : had_none) CHECK(town.simulation.cars.all()[i].no_space);
	town.run_to(2, 5 * 60);
	for (size_t i : had_none) CHECK(!town.simulation.cars.all()[i].no_space && town.simulation.cars.all()[i].space != town.simulation.cars.all()[i].own_space);
	CHECK(town.simulation.cars.parking().parked_at(1, 11) >= had_none.size());
	town.run_to(4, 23 * 60);
	for (size_t i : had_none) CHECK_EQUAL(town.simulation.cars.all()[i].space, town.simulation.cars.all()[i].own_space); // once the road is open
	CHECK_EQUAL(town.too_many + town.wrong + town.driving_nowhere, 0u);
}

TEST("parking: in a crowded town with roads closing and opening for a week, every rule still holds")
{
	std::mt19937 random(9);
	for (unsigned int seed = 1; seed <= 3; seed++)
	{
		simulation_options options;
		options.seed = seed;
		scenario& town = options.town;
		town.grid_size = 40;
		town.people = 250;
		town.cars.owned = 1;
		town.cars.furthest_walk = 5;
		town.travel.walk_with_purpose = seed % 2;
		town.travel.leave_early_for_work = town.travel.leave_in_time = town.travel.real_speeds = true;
		town.meet_ups = 0.5;
		town.parking.drives = 0.5;
		town.parking.kerb = 1;
		town.parking.at_work = 0.1;
		town.parking.at_venues = 0.05;
		town.car_parks = { { { 10, 30 }, 6 } };
		for (uint32_t i = 0; i < 36; i++) for (uint32_t row : { 5, 15, 25 }) town.buildings.push_back(building_at(2 + i, row, building_type::HOUSE, 3));
		town.buildings.push_back(building_at(20, 36, building_type::GENERIC_WORK, 200, 100));
		town.buildings.push_back(building_at(5, 36, building_type::PUB, 80, 6));
		town.buildings.push_back(building_at(35, 36, building_type::SUPERMARKET, 80, 8));
		for (uint32_t line : { 1, 6, 16, 26, 37 })
		{
			town.roads.push_back(road("A" + std::to_string(line), { { 1, line }, { 38, line } }));
			town.roads.push_back(road("U" + std::to_string(line), { { line, 1 }, { line, 38 } }));
		}
		join_roads(town);
		for (int i = 0; i < 40; i++)
		{
			uint32_t closes = 300 + random() % (6 * 1440);
			std::string name = town.roads[random() % town.roads.size()].name;
			town.changes.push_back({ change_type::ROAD_CLOSES, closes, name });
			town.changes.push_back({ change_type::ROAD_REOPENS, closes + 100 + (uint32_t)(random() % 1500), name });
		}
		for (auto& one : town.roads) town.changes.push_back({ change_type::ROAD_REOPENS, 8 * 1440, one.name });
		CHECK_EQUAL(check_scenario(town), "");
		watched watching(options);
		size_t onto_closed = 0, stuck = 0, still_without = 0;
		std::map<size_t, int> stood;
		auto on_a_line = [](uint32_t value) { return value == 1 || value == 6 || value == 16 || value == 26 || value == 37 ? 1 : 0; };
		std::vector<int> still(town.people, 0);
		std::vector<std::pair<unsigned int, unsigned int>> at(town.people);
		for (int minute = 1; minute <= 10 * 1440; minute++)
		{
			watching.run_to(1, minute);
			const Simulation& simulation = watching.simulation;
			for (size_t i = 0; i < simulation.cars.all().size(); i++)
			{
				const Cars::car& car = simulation.cars.all()[i];
				const Places::building& here = simulation.places.at(car.place);
				bool just_parked = !car.moving && stood[i]++ == 0;
				if (car.moving) stood[i] = 0;
				// whoever was already on the last stretch of the way when it closed is let in, and nobody else
				if (just_parked && minute > 1 && !car.no_space && on_a_line(here.y) + on_a_line(here.x) > 0)
				{
					int open = 0, closed = 0;
					auto look = [&](uint32_t x, uint32_t y) { (simulation.routes.along_a_closed_road(here.x, here.y, x, y) ? closed : open)++; };
					if (on_a_line(here.y)) { look(here.x - 1, here.y); look(here.x + 1, here.y); }
					if (on_a_line(here.x)) { look(here.x, here.y - 1); look(here.x, here.y + 1); }
					onto_closed += open == 0;
				}
				if (minute == 10 * 1440) still_without += car.no_space;
			}
			for (size_t i = 0; i < still.size(); i++)
			{
				const Agent& agent = *simulation.agents[i];
				bool idle = agent.get_inside() == NOWHERE && agent.get_location() == at[i] && agent.get_infection_state() != Agent::infection_state::DEAD;
				still[i] = idle ? still[i] + 1 : 0;
				at[i] = agent.get_location();
				stuck += still[i] == 120;
			}
		}
		const Cars& cars = watching.simulation.cars;
		std::cout << "    seed " << seed << ": " << cars.all().size() << " cars, " << cars.journeys() << " journeys, " << cars.parked_short() << " parked short, " << watching.turned_away() << " turned away, "
			<< cars.troubles().gone_home << " taken home, " << cars.troubles().no_space << " with no space, " << onto_closed << " onto a road as it closed\n";
		CHECK(cars.parked_short() > 20);
		CHECK(onto_closed * 100 <= cars.journeys());
		CHECK_EQUAL(still_without, 0u);
		CHECK_EQUAL(stuck, 0u);
		CHECK_EQUAL(watching.too_many, 0u);
		CHECK_EQUAL(watching.wrong, 0u);
		CHECK_EQUAL(watching.driving_nowhere, 0u);
	}
}
