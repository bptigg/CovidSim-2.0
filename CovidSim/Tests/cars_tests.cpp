#include "harness.h"

#include "Editor.h"
#include "EditorCommands.h"
#include "Scenario.h"
#include "Simulation.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <functional>
#include <map>
#include <set>
#include <sstream>

// Cars, and the lifts people give one another. A car keeps whoever is in it away from the people in the street, so
// driving alone is the safest way there is to get about; and it is the smallest and stuffiest room in the model, so
// sharing one is the most dangerous minute for minute. Lifts are the only way a car spreads anything.

namespace
{
	using B = building_type;

	scenario town_from(const std::vector<std::string>& commands, uint32_t people)
	{
		scenario_editor editor;
		editor.start(scenario());
		std::ostringstream out;
		for (auto& command : commands)
		{
			std::string problem = run_command(editor, command, out);
			if (!problem.empty()) std::cout << "    the test's own town is wrong: " << command << ": " << problem << "\n";
		}
		scenario town = editor.town();
		town.people = people;
		return town;
	}

	std::string read_bytes(const std::string& path)
	{
		std::ifstream file(path, std::ios::binary);
		return { std::istreambuf_iterator<char>(file), {} };
	}

	void put_number(std::string& bytes, size_t at, uint32_t value)
	{
		for (int i = 0; i < 4; i++) bytes[at + i] = (char)(uint8_t)(value >> (8 * i));
	}

	uint32_t get_number(const std::string& bytes, size_t at)
	{
		uint32_t value = 0;
		for (int i = 0; i < 4; i++) value |= (uint32_t)(uint8_t)bytes[at + i] << (8 * i);
		return value;
	}

	// The same file without one of its sections, as a version that had never heard of it would have written it.
	std::string without_section(std::string bytes, const std::string& tag)
	{
		const size_t HEADER = 16, LENGTH_AT = 8, CHECKSUM_AT = 12;
		for (size_t at = HEADER; at < bytes.size();)
		{
			size_t whole = 8 + get_number(bytes, at + 4);
			if (bytes.compare(at, 4, tag) == 0) bytes.erase(at, whole);
			else at += whole;
		}
		put_number(bytes, LENGTH_AT, (uint32_t)(bytes.size() - HEADER));
		put_number(bytes, CHECKSUM_AT, 0);
		uint32_t crc = 0xFFFFFFFFu;
		for (unsigned char byte : bytes)
		{
			crc ^= byte;
			for (int bit = 0; bit < 8; bit++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1)));
		}
		put_number(bytes, CHECKSUM_AT, ~crc);
		return bytes;
	}
}

TEST("cars: how many there are and how they are used can be set and saved")
{
	scenario town;
	const std::vector<std::pair<std::string, std::string>> SETTINGS = {
		{ "cars.owned", "0.6" }, { "cars.second_car", "0.3" }, { "cars.drivers", "0.7" }, { "cars.seats", "4" },
		{ "cars.speed", "30" }, { "cars.furthest_walk", "15" }, { "cars.family_lifts", "0.4" },
		{ "cars.friend_lifts", "0.1" }, { "cars.out_of_their_way", "25" } };
	for (auto& [name, value] : SETTINGS)
	{
		CHECK_EQUAL(change_scenario(town, name, value), "");
		CHECK(describe_scenario(town).find(name + " = " + value + "\n") != std::string::npos);
	}

	std::string path = harness::temp_file("covidsim_cars.cvsn");
	CHECK_EQUAL(save_scenario(town, path), "");
	scenario loaded;
	CHECK_EQUAL(load_scenario(loaded, path), "");
	CHECK(loaded == town);
	CHECK_EQUAL(loaded.cars.owned, 0.6);
	CHECK_EQUAL(loaded.cars.seats, 4u);
	CHECK_EQUAL(loaded.cars.out_of_their_way, 25u);
	std::filesystem::remove(path);
}

TEST("cars: a file from before there were cars still loads, and has none")
{
	std::string path = harness::temp_file("covidsim_before_cars.cvsn");
	scenario town;
	town.cars.owned = 0.6;
	CHECK_EQUAL(save_scenario(town, path), "");
	std::string bytes = read_bytes(path);
	std::string older = without_section(bytes, "CARS");
	CHECK(older.size() < bytes.size()); // there was such a section to take out
	std::ofstream(path, std::ios::binary) << older;

	scenario loaded;
	CHECK_EQUAL(load_scenario(loaded, path), "");
	CHECK_EQUAL(loaded.cars.owned, 0.0);
	CHECK_EQUAL(loaded.name, town.name);
	std::filesystem::remove(path);
}

TEST("cars: settings that make no sense are refused")
{
	const std::vector<std::function<void(scenario&)>> mistakes = {
		[](scenario& t) { t.cars.owned = 1.1; },
		[](scenario& t) { t.cars.owned = std::nan(""); },
		[](scenario& t) { t.cars.second_car = -0.1; },
		[](scenario& t) { t.cars.drivers = 2; },
		[](scenario& t) { t.cars.seats = 0; },
		[](scenario& t) { t.cars.seats = 100; },
		[](scenario& t) { t.cars.speed = 0; },
		[](scenario& t) { t.cars.speed = std::nan(""); },
		[](scenario& t) { t.cars.furthest_walk = 100000; },
		[](scenario& t) { t.cars.family_lifts = -1; },
		[](scenario& t) { t.cars.friend_lifts = 1.5; },
		[](scenario& t) { t.cars.out_of_their_way = 100000; },
	};
	for (size_t i = 0; i < mistakes.size(); i++)
	{
		scenario town;
		mistakes[i](town);
		if (check_scenario(town).empty()) CHECK_EQUAL("mistake " + std::to_string(i), "refused");
	}
}

namespace
{
	// Sits people two by two, the first of each pair infectious, in places of the kind asked for, and counts how many
	// of the others have caught it half an hour later. Each pair is on its own, so nobody can catch it from anyone else.
	unsigned int caught_in_pairs(const std::function<size_t(Places&, size_t)>& where_a_pair_sits,
		const std::function<void(disease_profile&)>& change_disease, bool keeping_apart = false)
	{
		const size_t PAIRS = 100;
		scenario town = town_from({ "fill house 0 0 19 19" }, 2 * PAIRS);
		change_scenario(town, "ages", "0,0,100,0,0");
		town.disease.infection_chance = 0.01; // very catching, so that half an hour is enough to show it
		change_disease(town.disease);
		simulation_options options;
		options.seed = 81;
		options.town = town;
		Simulation simulation(options);

		std::vector<std::shared_ptr<Agent>> ill;
		for (auto& agent : simulation.agents) simulation.places.leave(*agent);
		for (size_t pair = 0; pair < PAIRS; pair++)
		{
			size_t where = where_a_pair_sits(simulation.places, pair);
			for (size_t i : { 2 * pair, 2 * pair + 1 }) CHECK(simulation.places.enter(where, *simulation.agents[i], false));
			ill.push_back(simulation.agents[2 * pair]);
			ill.back()->set_keeping_apart(keeping_apart);
		}
		simulation.infection->start_them_off(ill);
		for (int minute = 0; minute < 30; minute++) simulation.infection->run_infection(Infection::infection_type::EVERYWHERE);
		return simulation.infection->num_latent();
	}

	size_t in_a_car(Places& places, size_t) { return places.add_car(5); }
	size_t on_a_bus(Places& places, size_t) { return places.add_vehicle(transport_type::BUS, 100); }
	size_t at_home(Places&, size_t pair) { return pair; }
}

TEST("cars: no room in the town has worse air than a car")
{
	double in_the_car = shared_air_of(air_in_a_car(), car_settings().seats);
	for (int type = 0; type < (int)B::COUNT; type++)
	{
		for (building_size size : { building_size::SMALL, building_size::MEDIUM, building_size::LARGE })
		{
			double here = shared_air_of(air_in((B)type), usual_capacity((B)type, size));
			if (here >= in_the_car) CHECK_EQUAL(type_name(size) + " " + type_name((B)type), "better aired than a car");
		}
	}
	CHECK(in_the_car > shared_air_of(air_in_a_vehicle(), 100));
}

TEST("cars: half an hour in a car with someone infectious is worse than half an hour at home with them")
{
	auto as_it_is = [](disease_profile&) {};
	unsigned int car = caught_in_pairs(in_a_car, as_it_is), home = caught_in_pairs(at_home, as_it_is);
	std::cout << "    of a hundred people shut in with a case, " << car << " caught it in a car and " << home << " at home\n";
	CHECK(car > 10);
	CHECK(car > home); // by how much is worked out below, where luck has no say
}

TEST("cars: what a car spreads is not scaled up for contacts the model leaves out")
{
	// Everyone in a car is there in the model, so nothing is missing from it that would need making up for. With the
	// scaling taken away altogether a bus spreads nothing, and a car goes on spreading it as before.
	auto unscaled = [](disease_profile& disease) { disease.outside_the_home = 0; };
	CHECK_EQUAL(caught_in_pairs(on_a_bus, unscaled), 0u);
	CHECK(caught_in_pairs(in_a_car, unscaled) > 10);
}

TEST("cars: keeping apart from someone works in a house and not in a car")
{
	auto apart_means_apart = [](disease_profile& disease) { disease.isolation_spread = 0; };
	CHECK_EQUAL(caught_in_pairs(at_home, apart_means_apart, true), 0u);
	CHECK(caught_in_pairs(in_a_car, apart_means_apart, true) > 10);
}

TEST("cars: a minute sharing a car is more catching than a minute sharing any home")
{
	// What the project's owner asked for: a car is not scaled up as other places outside the home are, but it is a small
	// shut space, so it must still be worse than being at home with the same people. Worked out rather than counted, so
	// that luck has no part in it, for a home of any size with as many people in it as a car could hold.
	auto risk = [](const air_space& air, size_t people, uint32_t capacity)
	{
		return air.activity * (shared_air_of(air, capacity) + air.close * crowding_of(air, people, capacity) / (double)people);
	};
	const uint32_t SEATS = car_settings().seats;
	double least_times_worse = 1e9;
	for (building_size size : { building_size::SMALL, building_size::MEDIUM, building_size::LARGE })
	{
		uint32_t house = usual_capacity(B::HOUSE, size);
		for (size_t people = 2; people <= SEATS; people++)
		{
			double times_worse = risk(air_in_a_car(), people, SEATS) / risk(air_in(B::HOUSE), people, house);
			least_times_worse = std::min(least_times_worse, times_worse);
		}
	}
	std::cout << "    a minute in a car is worth at least " << least_times_worse << " at home\n";
	CHECK(least_times_worse > 1);
}

namespace
{
	// Homes at one end of a long town with everything people need at the other, and no buses. On foot it takes the best
	// part of two hours.
	scenario long_town(uint32_t people, const std::string& ages, const std::vector<std::string>& and_also = {})
	{
		std::vector<std::string> commands{ "set grid_size 120", "fill house 0 0 9 4", "place work 115 2 staff=200 capacity=200" };
		commands.insert(commands.end(), and_also.begin(), and_also.end());
		scenario town = town_from(commands, people);
		change_scenario(town, "ages", ages);
		change_scenario(town, "behaviour", "timetable"); // just work, school and home, so journeys are easy to follow
		town.cars.owned = 1;
		town.cars.drivers = 1;
		return town;
	}

	// A town where people go out to all sorts of places, far enough apart to be worth driving between.
	scenario spread_out_town(uint32_t people)
	{
		scenario town = town_from({
			"set grid_size 80",
			"fill house 0 0 9 9",
			"fill house 60 60 69 69",
			"place work 40 5 staff=150 capacity=150",
			"place primary-school 5 40 staff=10 capacity=200",
			"place secondary-school 75 40 staff=10 capacity=200",
			"place supermarket 40 40 staff=20 capacity=200 hours=08:00-20:00",
			"place cafe 42 40 staff=6 capacity=12 hours=08:00-17:00", // small, so that people find it full
			"place pub 44 40 staff=8 capacity=60 hours=11:00-23:00",
			"place hospital 40 75 staff=40 capacity=60",
			"place park 30 30" }, people);
		town.cars.owned = 0.8;
		return town;
	}

	simulation_options options_for(const scenario& town, unsigned int seed)
	{
		simulation_options options;
		options.seed = seed;
		options.town = town;
		return options;
	}

	const Places::building& inside_of(const Simulation& simulation, const Cars::car& car) { return simulation.places.at(car.place); }

	bool in_the_street(const Agent& agent) { return agent.get_inside() == NOWHERE; }

	int home_of(const Simulation& simulation, size_t person)
	{
		int house = simulation.population.people[person].house;
		return house == NOWHERE ? NOWHERE : (int)simulation.population.houses[(size_t)house];
	}

	bool parked_at_home(const Simulation& simulation, const Cars::car& car)
	{
		const Places::building& house = simulation.places.at(car.house), & here = inside_of(simulation, car);
		return !car.moving && car.taken_by == NOWHERE && here.inside.empty() && here.x == house.x && here.y == house.y;
	}

	// What has to be true of every car at every moment, however strange the day. Returns how much of it was not.
	size_t things_wrong(const Simulation& simulation)
	{
		size_t wrong = 0;
		std::set<int> driving;
		for (const Cars::car& car : simulation.cars.all())
		{
			const Places::building& inside = inside_of(simulation, car);
			if (inside.inside.size() > inside.capacity) wrong++;
			if (!car.moving && !inside.inside.empty()) wrong++;                               // nobody sits in a parked car
			if (car.moving && car.taken_by == NOWHERE) wrong++;                               // and none drives itself
			if (car.taken_by != NOWHERE && !driving.insert(car.taken_by).second) wrong++;      // nobody has two cars out
			if (car.taken_by != NOWHERE && !simulation.cars.can_drive((size_t)car.taken_by)) wrong++;
			if (car.taken_by != NOWHERE && home_of(simulation, (size_t)car.taken_by) != (int)car.house) wrong++;
		}
		size_t people = simulation.agents.size();
		if (simulation.world->count_out_and_about(people + 100) != people) wrong++; // everyone is on one square of the town
		return wrong;
	}
}

TEST("cars: a town with none runs just as it did before there were any")
{
	// Nothing to do with cars may draw a random number when there are none, or every older result would change.
	scenario town = spread_out_town(200);
	town.cars.owned = 0;
	rng::set_seed(9);
	Places places(town);
	population_plan population = plan_population(town, places);
	rng::set_seed(9);
	unsigned int next = rng::Random_number(0, 1000000);
	rng::set_seed(9);
	Routes routes(town);
	Cars cars(town, places, population, routes);
	CHECK_EQUAL(rng::Random_number(0, 1000000), next);
	CHECK(cars.all().empty());
	CHECK(!cars.can_drive(0));

	Simulation simulation(options_for(town, 82));
	rng::set_seed(9);
	simulation.cars.run_cars(simulation.places, *simulation.world, simulation.behaviour, simulation.agents, 600);
	CHECK_EQUAL(simulation.cars.where_next(0, 5, *simulation.agents[0], simulation.places), 5);
	CHECK_EQUAL(rng::Random_number(0, 1000000), next);
}

TEST("cars: as many households have one as the scenario says, and only grown-ups drive")
{
	scenario town = town_from({ "fill house 0 0 29 29" }, 1800);
	town.cars.owned = 0.5;
	town.cars.second_car = 0.5;
	Simulation simulation(options_for(town, 83));

	std::set<int> with_a_grown_up, with_a_driver;
	for (size_t i = 0; i < simulation.agents.size(); i++)
	{
		bool grown_up = simulation.population.people[i].age >= 18;
		if (grown_up) with_a_grown_up.insert(home_of(simulation, i));
		if (!simulation.cars.can_drive(i)) continue;
		CHECK(grown_up);
		with_a_driver.insert(home_of(simulation, i));
	}
	std::map<size_t, size_t> cars_at;
	for (const Cars::car& car : simulation.cars.all())
	{
		cars_at[car.house]++;
		CHECK(parked_at_home(simulation, car));
	}
	size_t with_two = 0;
	for (auto& [house, how_many] : cars_at)
	{
		with_two += how_many == 2 ? 1 : 0;
		CHECK(how_many <= 2);
		CHECK(with_a_driver.count((int)house) == 1); // a car nobody can drive is no use to anyone
	}
	double owned = (double)cars_at.size() / (double)with_a_grown_up.size(), second = (double)with_two / (double)std::max<size_t>(1, cars_at.size());
	std::cout << "    " << owned * 100 << "% of households have a car and " << second * 100 << "% of those have two\n";
	CHECK(owned > 0.4 && owned < 0.6);
	CHECK(second > 0.35 && second < 0.65);
}

TEST("cars: someone who drives to work is there in minutes and meets nobody in the street")
{
	// One grown-up to a house and a car each, so everyone drives and nobody can be given a lift.
	scenario town = long_town(50, "0,0,100,0,0");
	town.disease.infection_chance = 0; // so that only the first case can be ill and stay at home
	Simulation simulation(options_for(town, 84));
	size_t minutes_in_the_street = 0, at_work = 0, most_in_a_car = 0, wrong = 0;
	for (int minute = 0; minute < 2 * 1440; minute++)
	{
		int now = simulation.minute_of_day();
		simulation.step();
		wrong += things_wrong(simulation);
		for (auto& agent : simulation.agents) minutes_in_the_street += in_the_street(*agent) ? 1 : 0;
		for (const Cars::car& car : simulation.cars.all()) most_in_a_car = std::max(most_in_a_car, inside_of(simulation, car).inside.size());
		// Forty minutes after everyone is due: nine kilometres at the usual speed is a little over twenty.
		if (now == USUAL_OPENING + 40) at_work = simulation.places.at(simulation.population.workplaces[0]).inside.size();
		if (minute == 1439) for (const Cars::car& car : simulation.cars.all()) CHECK(parked_at_home(simulation, car));
	}
	std::cout << "    " << at_work << " of 50 at work by twenty to ten, after " << simulation.cars.journeys() << " journeys in two days\n";
	CHECK(at_work >= 49);
	CHECK_EQUAL(minutes_in_the_street, 0u);
	CHECK_EQUAL(most_in_a_car, 1u);
	CHECK(simulation.cars.journeys() >= 49 * 4); // there and back, twice
	CHECK_EQUAL(wrong, 0u);
}

TEST("cars: nobody drives round the corner")
{
	// The same people with their work close by leave their cars where they are.
	scenario town = town_from({ "fill house 0 0 9 4", "place work 5 6 staff=200 capacity=200" }, 50);
	change_scenario(town, "ages", "0,0,100,0,0");
	change_scenario(town, "behaviour", "timetable");
	town.cars.owned = 1;
	town.cars.drivers = 1;
	Simulation simulation(options_for(town, 85));
	CHECK_EQUAL(simulation.cars.all().size() >= 50, true);
	for (int minute = 0; minute < 1440; minute++) simulation.step();
	CHECK_EQUAL(simulation.cars.journeys(), 0u);
}

TEST("cars: parents run their children to a school too far to walk to, and the cars come home")
{
	scenario town = long_town(150, "0,50,50,0,0", {
		"place primary-school 60 2 staff=0 capacity=200", "place secondary-school 62 2 staff=0 capacity=200",
		"place college 64 2 staff=0 capacity=200" });
	town.cars.second_car = 0;
	town.cars.family_lifts = 1;
	town.cars.friend_lifts = 0;
	town.cars.out_of_their_way = 60;
	Simulation simulation(options_for(town, 86));

	size_t child_minutes = 0, strangers = 0, wrong = 0;
	for (int minute = 0; minute < 2 * 1440; minute++)
	{
		simulation.step();
		wrong += things_wrong(simulation);
		for (const Cars::car& car : simulation.cars.all())
		{
			for (Agent* agent : inside_of(simulation, car).inside)
			{
				child_minutes += simulation.population.people[agent->number()].age < 18 ? 1 : 0;
				strangers += home_of(simulation, agent->number()) != (int)car.house ? 1 : 0;
			}
		}
		if (minute % 1440 == 1439) for (const Cars::car& car : simulation.cars.all()) CHECK(parked_at_home(simulation, car));
	}
	std::cout << "    " << simulation.cars.family_lifts() << " lifts within the family in two days\n";
	CHECK(simulation.cars.family_lifts() > 20);
	CHECK(child_minutes > 100);
	CHECK_EQUAL(strangers, 0u);
	CHECK_EQUAL(simulation.cars.friend_lifts(), 0u);
	CHECK_EQUAL(wrong, 0u);
}

TEST("cars: people give their friends lifts, and nobody else's")
{
	// One person to a house, so every lift there is comes from another household, and only half of them have a car.
	scenario town = spread_out_town(200);
	change_scenario(town, "ages", "0,0,60,40,0");
	town.cars.owned = 0.5;
	town.cars.friend_lifts = 1;
	Simulation simulation(options_for(town, 87));

	size_t shared_minutes = 0, not_friends = 0, wrong = 0, at_home_by_night = 0;
	for (int minute = 0; minute < 4 * 1440; minute++)
	{
		int now = simulation.minute_of_day();
		simulation.step();
		wrong += things_wrong(simulation);
		for (const Cars::car& car : simulation.cars.all())
		{
			for (Agent* agent : inside_of(simulation, car).inside)
			{
				if ((int)agent->number() == car.taken_by) continue;
				shared_minutes++;
				auto& friends = simulation.behaviour.friends_of(agent->number());
				if (std::find(friends.begin(), friends.end(), (uint32_t)car.taken_by) == friends.end()) not_friends++;
			}
		}
		// A lift there is not a lift back, so whoever was left without one has to have found their own way home.
		if (now != 4 * 60) continue;
		for (size_t i = 0; i < simulation.agents.size(); i++) at_home_by_night += simulation.agents[i]->get_inside() == home_of(simulation, i) ? 1 : 0;
	}
	std::cout << "    " << simulation.cars.friend_lifts() << " lifts for friends in four days, among " << simulation.cars.journeys() << " journeys\n";
	CHECK(simulation.cars.friend_lifts() > 10);
	CHECK(shared_minutes > 0);
	CHECK_EQUAL(not_friends, 0u);
	CHECK_EQUAL(simulation.cars.family_lifts(), 0u);
	CHECK(at_home_by_night > 4 * 200 * 8 / 10); // all but the night shift at the hospital
	CHECK_EQUAL(wrong, 0u);
}

TEST("cars: with no lifts nobody ever shares one, so nothing is caught in a car")
{
	scenario town = spread_out_town(200); // one to a house again
	change_scenario(town, "ages", "0,0,60,40,0");
	town.cars.friend_lifts = 0;
	town.disease.infection_chance = 0.01;
	town.disease.latent_min = town.disease.latent_max = 60;
	for (double& chance : town.disease.hospital_chance.chance) chance = 0;
	Simulation simulation(options_for(town, 88));
	std::vector<std::shared_ptr<Agent>> ill(simulation.agents.begin(), simulation.agents.begin() + 40);
	simulation.infection->start_them_off(ill);
	size_t shared = 0, caught_in_a_car = 0;
	std::vector<bool> had_it(200, false);
	std::fill(had_it.begin(), had_it.begin() + 40, true);
	for (int minute = 0; minute < 3 * 1440; minute++)
	{
		simulation.step();
		for (const Cars::car& car : simulation.cars.all()) shared += inside_of(simulation, car).inside.size() > 1 ? 1 : 0;
		for (size_t i = 0; i < 200; i++)
		{
			const Agent& agent = *simulation.agents[i];
			if (had_it[i] || agent.get_infection_state() == Agent::infection_state::SUCEPTIBLE) continue;
			had_it[i] = true;
			if (agent.get_inside() != NOWHERE && simulation.places.at((size_t)agent.get_inside()).car) caught_in_a_car++;
		}
	}
	CHECK(simulation.cars.journeys() > 100);
	std::cout << "    " << 160 - simulation.infection->num_sucept() << " people caught it, none of them on the road\n";
	CHECK(simulation.infection->num_sucept() < 150); // it went round the town all the same
	CHECK_EQUAL(shared, 0u);
	CHECK_EQUAL(caught_in_a_car, 0u);
}

TEST("cars: people catch it from the lifts they are given")
{
	scenario town = spread_out_town(500);
	town.cars.friend_lifts = 1;
	town.cars.family_lifts = 1;
	Simulation simulation(options_for(town, 89));
	// Half the town has it, so any lift may pass it on, and nobody who catches it is ill in time to pass it on again.
	std::vector<std::shared_ptr<Agent>> ill;
	for (size_t i = 0; i < simulation.agents.size(); i += 2) ill.push_back(simulation.agents[i]);
	disease_profile disease = town.disease;
	disease.infection_chance = 0.002;
	disease.outside_the_home = 0;
	for (double& chance : disease.hospital_chance.chance) chance = 0;
	disease.latent_min = disease.latent_max = 100000;
	simulation.infection->set_disease(disease);
	simulation.infection->start_them_off(ill);
	simulation.behaviour.set_caution_for_everyone(0); // and they carry on as usual

	size_t caught_in_a_car = 0;
	std::vector<bool> had_it(simulation.agents.size(), false);
	for (size_t i = 0; i < had_it.size(); i++) had_it[i] = i % 2 == 0;
	for (int minute = 0; minute < 3 * 1440; minute++)
	{
		simulation.step();
		for (size_t i = 0; i < had_it.size(); i++)
		{
			const Agent& agent = *simulation.agents[i];
			if (had_it[i] || agent.get_infection_state() == Agent::infection_state::SUCEPTIBLE) continue;
			had_it[i] = true;
			if (agent.get_inside() != NOWHERE && simulation.places.at((size_t)agent.get_inside()).car) caught_in_a_car++;
		}
	}
	std::cout << "    " << caught_in_a_car << " caught it in a car, from " << simulation.cars.family_lifts() << " lifts in the family and "
		<< simulation.cars.friend_lifts() << " for friends\n";
	CHECK(caught_in_a_car > 3);
}

namespace
{
	// Steps until somebody is being carried by somebody else, and gives back which car they are in.
	size_t find_a_lift_under_way(Simulation& simulation)
	{
		for (int minute = 0; minute < 7 * 1440; minute++)
		{
			simulation.step();
			for (size_t i = 0; i < simulation.cars.all().size(); i++)
			{
				if (inside_of(simulation, simulation.cars.all()[i]).inside.size() > 1) return i;
			}
		}
		std::cout << "    nobody was ever given a lift\n";
		return simulation.cars.all().size();
	}
}

TEST("cars: when the driver dies at the wheel everyone gets out, and the car is home by morning")
{
	scenario town = spread_out_town(500);
	town.cars.family_lifts = town.cars.friend_lifts = 1;
	Simulation simulation(options_for(town, 91));
	size_t which = find_a_lift_under_way(simulation);
	CHECK(which < simulation.cars.all().size());
	if (which >= simulation.cars.all().size()) return;
	const Cars::car& car = simulation.cars.all()[which];
	size_t driver = (size_t)car.taken_by;
	simulation.agents[driver]->set_infection_state(Agent::infection_state::DEAD);
	simulation.step();
	CHECK(!car.moving);
	CHECK(inside_of(simulation, car).inside.empty());
	size_t wrong = things_wrong(simulation);
	for (int minute = 0; minute < 1440 || simulation.minute_of_day() != 5 * 60; minute++)
	{
		simulation.step();
		wrong += things_wrong(simulation);
	}
	CHECK_EQUAL(wrong, 0u);
	CHECK(car.taken_by != (int)driver); // somebody has fetched it, and somebody else may have it out by now
}

TEST("cars: a driver who falls badly ill stops driving, and still gets to hospital")
{
	scenario town = spread_out_town(500);
	town.cars.family_lifts = town.cars.friend_lifts = 1;
	Simulation simulation(options_for(town, 92));
	size_t which = find_a_lift_under_way(simulation);
	CHECK(which < simulation.cars.all().size());
	if (which >= simulation.cars.all().size()) return;
	const Cars::car& car = simulation.cars.all()[which];
	Agent& driver = *simulation.agents[(size_t)car.taken_by];
	driver.set_needs_care(true);
	driver.set_ready_for_care(true);
	simulation.step();
	CHECK(!car.moving);
	CHECK(inside_of(simulation, car).inside.empty());
	bool got_there = false;
	size_t still_driving = 0;
	for (int minute = 0; minute < 6 * 60; minute++)
	{
		simulation.step();
		int inside = driver.get_inside();
		got_there = got_there || (inside != NOWHERE && simulation.places.at((size_t)inside).type == B::HOSPITAL);
		still_driving += car.moving && car.taken_by == (int)driver.number() ? 1 : 0;
	}
	CHECK(got_there);
	CHECK_EQUAL(still_driving, 0u);
}

TEST("cars: a week of full cafes, changed minds and people dying on the way leaves nothing stuck")
{
	scenario town = spread_out_town(500);
	town.cars.family_lifts = town.cars.friend_lifts = 1;
	Simulation simulation(options_for(town, 93));
	size_t wrong = 0, longest = 0;
	std::vector<size_t> in_a_car_for(simulation.agents.size(), 0);
	for (int minute = 0; minute < 7 * 1440; minute++)
	{
		// Every hour somebody dies wherever they happen to be, in a car if anyone is.
		if (minute % 60 == 59)
		{
			size_t who = rng::Random_number(0, (int)simulation.agents.size());
			for (const Cars::car& car : simulation.cars.all())
			{
				if (!inside_of(simulation, car).inside.empty()) who = inside_of(simulation, car).inside.back()->number();
			}
			simulation.agents[who]->set_infection_state(Agent::infection_state::DEAD);
		}
		simulation.step();
		wrong += things_wrong(simulation);
		for (size_t i = 0; i < in_a_car_for.size(); i++)
		{
			int inside = simulation.agents[i]->get_inside();
			bool riding = inside != NOWHERE && simulation.places.at((size_t)inside).car;
			in_a_car_for[i] = riding ? in_a_car_for[i] + 1 : 0;
			longest = std::max(longest, in_a_car_for[i]);
		}
	}
	std::cout << "    " << simulation.cars.journeys() << " journeys, the longest " << longest << " minutes\n";
	CHECK(simulation.cars.journeys() > 100);
	CHECK_EQUAL(wrong, 0u);
	// The town is 113 squares corner to corner, about 22 minutes, and nobody goes more than 20 out of their way.
	CHECK(longest < 60);
}

TEST("cars: nobody waits for a lift inside a place that has shut, or goes on serving after their shift")
{
	// Nobody can get far without a lift, and most of them come from somewhere else, so there is plenty of waiting.
	scenario town = spread_out_town(500);
	town.cars.family_lifts = town.cars.friend_lifts = 1;
	Simulation simulation(options_for(town, 95));
	size_t waited = 0, in_a_shut_place = 0, still_serving = 0, wrong = 0;
	for (int minute = 0; minute < 4 * 1440; minute++)
	{
		int now = simulation.minute_of_day();
		CONSTANTS::DAY_OF_THE_WEEK today = simulation.day();
		simulation.step();
		wrong += things_wrong(simulation);
		for (size_t i = 0; i < simulation.agents.size(); i++)
		{
			const Agent& agent = *simulation.agents[i];
			if (!simulation.cars.waiting(i)) continue;
			waited++;
			if (agent.get_inside() == NOWHERE) continue;
			in_a_shut_place += simulation.places.within_hours((size_t)agent.get_inside(), now, today) ? 0 : 1;
			still_serving += agent.working_here() ? 1 : 0;
		}
	}
	std::cout << "    " << waited << " minutes spent waiting for lifts\n";
	CHECK(waited > 100);
	CHECK_EQUAL(in_a_shut_place, 0u);
	CHECK_EQUAL(still_serving, 0u);
	CHECK_EQUAL(wrong, 0u);
}

TEST("cars: how long a journey takes depends on whether there is a car to take")
{
	scenario town = long_town(50, "0,0,100,0,0");
	Simulation simulation(options_for(town, 94));
	int work = (int)simulation.population.workplaces[0];
	double driving = simulation.travel->minutes_to(0, work, *simulation.agents[0]);
	town.cars.owned = 0;
	Simulation on_foot(options_for(town, 94));
	double walking = on_foot.travel->minutes_to(0, work, *on_foot.agents[0]);
	std::cout << "    " << driving << " minutes by car, " << walking << " on foot\n";
	CHECK(walking > 100);
	CHECK(driving > 15 && driving < 40);
}
