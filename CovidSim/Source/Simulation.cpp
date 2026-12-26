#include "Simulation.h"

#include <algorithm>

Simulation::Simulation(const simulation_options& options)
{
	rng::set_seed(options.seed);
	int people = options.town.people;
	int size = options.town.grid_size;

	m_leave_early_for_work = options.town.travel.leave_early_for_work;
	places = Places(options.town);
	routes = Routes(options.town);
	for (const scenario_road& road : options.town.roads) m_road_names.push_back(road.name);
	m_closed_roads.assign(m_road_names.size(), false);
	m_changes = options.town.changes;
	std::stable_sort(m_changes.begin(), m_changes.end(), [](auto& one, auto& other) { return one.minute > other.minute; });
	population = plan_population(options.town, places);
	for (int i = 0; i < people; i++)
	{
		agents.push_back(std::make_shared<Agent>());
		agents[i]->set_number((uint32_t)i);
		agents[i]->set_age(population.people[i].age);

		//people start the run at home; those with no home are spread about the town
		int home = population.people[i].house;
		if (home != NOWHERE)
		{
			const Places::building& house = places.at(population.houses[home]);
			agents[i]->set_location(std::make_pair(house.x, house.y));
		}
		else
		{
			int x = rng::Random_number(0, size);
			int y = rng::Random_number(0, size, std::vector<int>{x});
			agents[i]->set_location(std::make_pair(x, y));
		}
	}

	m_friendships = std::make_unique<friendship>(agents);
	for (int i = 0; i < people; i++)
	{
		//nobody can have more friends than there are other people in the town
		int random_n = rng::Random_number(1, std::min(6, people));
		std::vector<int> used_numbers = { i };
		for (int e = 0; e < random_n; e++)
		{
			int index = rng::Random_number(0, people, used_numbers);
			used_numbers.push_back(index);
			agents[i]->friends.push_back(agents[index]->agent_id);
		}
	}
	m_friendships->update_friendship_network();

	std::shared_ptr<Matrix<double>> bt(new Matrix<double>(5, 5, 0.5));
	std::shared_ptr<Matrix<double>> tm(new Matrix<double>(4, 4, 0.5)); // tempoary transition matracies
	std::shared_ptr<Matrix<double>> wm(new Matrix<double>(4, 4, 0.5));
	world = std::make_shared<Enviroment>(size, people, CONSTANTS::DAY_OF_THE_WEEK::MONDAY,
		std::make_unique<world_clock>(), std::make_unique<weather>(bt, tm, wm));
	world->initilise_agent_location(agents);

	m_located = population.people;
	for (size_t i = 0; i < m_located.size(); i++)
	{
		if (m_located[i].house != NOWHERE) m_located[i].house = (int)population.houses[m_located[i].house];
		if (m_located[i].house != NOWHERE) places.enter((size_t)m_located[i].house, *agents[i], false);
	}

	behaviour = Behaviour(options.town, places, population, routes);
	transport = Transport(options.town, places, routes);
	cars = Cars(options.town, places, population, routes);
	travel = std::make_unique<Travel>(places, transport, cars, routes);
	behaviour.set_travel(travel.get());
	punctuality = Punctuality(population);

	m_movement = std::make_unique<Movement>(size, world, routes);
	infection = std::make_shared<Infection>(world, 1);
	infection->set_disease(options.town.disease);
	infection->set_places(&places);
	infection->set_square_size(options.town.metres_per_square);

	//Children catch it less readily than adults and pass on less of it, and the old catch it a little more readily.
	//The figures are from studies of COVID-19, where they were among the most argued over of all, and they are
	//assumptions here.
	for (size_t i = 0; i < agents.size() && i < population.people.size(); i++)
	{
		uint32_t age = population.people[i].age;
		agents[i]->set_takes_in(age < 10 ? 0.4 : age < 20 ? 0.6 : age < 65 ? 1.0 : 1.1);
		agents[i]->set_spreads_as(age < 10 ? 0.5 : age < 20 ? 0.85 : 1.0);
	}

	std::unique_ptr<Government> government = options.government ? options.government(options.town.government) : make_government(options.town.government);
	if (government != nullptr)
	{
		governance = std::make_unique<Governance>(options.town, places, population, behaviour, std::move(government), options.seed);
		behaviour.set_governance(governance.get());
	}

	infection->start_them_off(std::vector<std::shared_ptr<Agent>>{ agents[0] });
}

//Whatever is due to change this minute does so before anyone moves, and all at once. Everybody knows of it from then on:
//until people have beliefs of their own about the town, they plan by the roads as they really are.
void Simulation::change_the_town()
{
	bool any = false;
	while (!m_changes.empty() && m_changes.back().minute <= m_minute_count)
	{
		const scenario_change& change = m_changes.back();
		size_t road = std::find(m_road_names.begin(), m_road_names.end(), change.road) - m_road_names.begin();
		bool closes = change.type == change_type::ROAD_CLOSES;
		if (road < m_road_names.size() && m_closed_roads[road] != closes)
		{
			m_closed_roads[road] = closes;
			any = true;
		}
		m_changes.pop_back();
	}
	if (!any) return;

	Routes before = routes; //which goes when everyone who is on the move has been told
	routes.close_roads(m_closed_roads);
	m_movement->roads_changed(agents);
	cars.roads_changed(before, places);
	transport.roads_changed(before, places, *world);
}

void Simulation::step()
{
	change_the_town();
	int minute = minute_of_day();
	CONSTANTS::DAY_OF_THE_WEEK today = day();
	m_weather = (world->get_weather_score() - world->min_weather_score) / (world->max_weather_score - world->min_weather_score);

	m_movement->set_minute(m_minute_count);
	transport.run_vehicles(places, *world);
	cars.run_cars(places, *world, behaviour, agents, minute);
	behaviour.clear_away_meet_ups(m_minute_count);

	for (size_t i = 0; i < agents.size(); i++)
	{
		Agent& agent = *agents[i];
		if (agent.get_infection_state() == Agent::infection_state::DEAD)
		{
			transport.note_death(agent);
			places.leave(agent); //the dead are taken away, and go nowhere else
			continue;
		}
		int wanted = behaviour.where_to_be(i, m_minute_count, minute, today, m_weather, places, agent);
		punctuality.watch(i, m_minute_count, behaviour.expected_at(i), agent, places, *travel);
		int heading_for = cars.where_next(i, wanted, agent, places);
		if (heading_for == wanted) heading_for = transport.where_next(i, wanted, agent, places);
		else transport.goes_by_car(i); //going by car, so whatever bus they had in mind can leave without them
		if (heading_for == NOWHERE && wanted != NOWHERE)
		{
			//Whoever is waiting for a lift waits outside if the place has shut, or if they work there and have finished.
			//Otherwise a shop would count them as its staff, and stay open, until their car came.
			int inside = agent.get_inside();
			if (inside != NOWHERE && cars.waiting(i) && (agent.working_here() || places.at((size_t)inside).ordered_shut
				|| !places.within_hours((size_t)inside, minute, today)))
			{
				places.leave(agent);
			}
			behaviour.pass_a_minute(i, agent, m_minute_count, minute, places); //aboard something, and being carried
			continue;
		}
		wanted = heading_for;

		if (wanted == NOWHERE)
		{
			//nowhere to be: wander, as people did before there were buildings
			agent.set_task_state(Agent::task_state::IDLE);
			m_movement->update_agent(agents[i]);
			behaviour.pass_a_minute(i, agent, m_minute_count, minute, places);
			continue;
		}
		//A nurse too ill to be at work is a patient like any other, and one again on the staff once they are over it
		bool working_here = behaviour.working_now(i, wanted, minute, today) && !(agent.needs_care() && agent.ready_for_care());
		if (agent.get_inside() == wanted)
		{
			const Places::building& here = places.at((size_t)wanted);
			bool can_change = here.type == building_type::HOSPITAL || m_leave_early_for_work;
			if (can_change && !here.station && !here.vehicle && agent.working_here() != working_here)
			{
				places.leave(agent);
				places.enter((size_t)wanted, agent, working_here); //there is room: they were in it
			}
			behaviour.pass_a_minute(i, agent, m_minute_count, minute, places);
			continue;
		}
		const Places::building& destination = places.at((size_t)wanted);
		std::pair<unsigned int, unsigned int> door(destination.x, destination.y);
		if (agent.get_location() == door)
		{
			//at the door: go in, or wait outside if it is full
			//A station is a platform: people wait there whether or not anyone is on duty. Its staff are modelled as
			//people with a job to go to, not as a condition for the buses running.
			bool welcome = working_here || wanted == m_located[i].house || places.at((size_t)wanted).station
				|| places.serving((size_t)wanted, minute, today);
			places.leave(agent);
			if (!welcome || !places.enter((size_t)wanted, agent, working_here))
			{
				behaviour.turned_away(i, m_minute_count, !welcome); //full or shut, so they will think again
			}
			behaviour.pass_a_minute(i, agent, m_minute_count, minute, places);
			continue;
		}

		//out in the town, heading somewhere
		places.leave(agent);
		agent.set_task_state(Agent::task_state::TRANSIT);
		agent.set_target_location(door);
		m_movement->update_agent(agents[i]);
		behaviour.pass_a_minute(i, agent, m_minute_count, minute, places);
	}

	if (governance != nullptr) governance->pass_a_minute(m_minute_count, places, agents);
	infection->run_infection(Infection::infection_type::EVERYWHERE);
	transport.note_infections(infection->just_caught_it(), m_minute_count, places);
	world->update_world_clock();
	m_minute_count++;
}

void Simulation::walk(size_t person, uint32_t minute)
{
	m_movement->set_minute(minute);
	m_movement->update_agent(agents[person]);
}

int Simulation::minute_of_day() const
{
	return world->time_of_day;
}

CONSTANTS::DAY_OF_THE_WEEK Simulation::day() const
{
	return world->day;
}
