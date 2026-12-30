#include "Simulation.h"

#include <algorithm>

#include "setting_kind.h"

Simulation::Simulation(const simulation_options& options)
{
	rng::set_seed(options.seed);
	int people = options.town.people;
	int size = options.town.grid_size;

	m_leave_early_for_work = options.town.travel.leave_early_for_work;
	m_town_government = options.town.government;
	places = Places(options.town);
	routes = Routes(options.town);
	roads = RoadOrders(options.town);
	population = plan_population(options.town, places);
	const crime_settings& asked = options.town.crime;
	bool imprisons = asked.offences && asked.police && asked.prison_on;
	//before anything that goes by where people work
	if (imprisons) hire_guards(population, places, size_of_prison(asked, (uint32_t)people).staff, options.seed);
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
	behaviour.seed_friendships(options.seed);
	transport = Transport(options.town, places, routes);
	cars = Cars(options.town, places, population, routes);
	//after every place there is, so that none of them changes its number
	size_t prison_place = 0;
	if (imprisons)
	{
		std::pair<uint32_t, uint32_t> square(0, 0);
		for (size_t i = places.count(); i-- > 0;) if (places.at(i).is_a_police_station()) square = { places.at(i).x, places.at(i).y };
		prison_size room = size_of_prison(asked, (uint32_t)people);
		prison_place = places.add_prison(room.places, room.staff, (uint32_t)asked.prison_cell, asked.prison_airing, asked.prison_close,
			square.first, square.second);
	}
	travel = std::make_unique<Travel>(places, transport, cars, routes);
	behaviour.set_travel(travel.get());
	punctuality = Punctuality(population);

	m_movement = std::make_unique<Movement>(size, world, routes);
	infection = std::make_shared<Infection>(world, 1);
	infection->set_disease(options.town.disease);
	infection->set_places(&places);
	infection->set_square_size(options.town.metres_per_square);
	infection->set_station_spread(options.town.crime.station_spread); //police or none, as the building is there either way
	infection->set_prison_spread(options.town.crime.prison_spread);

	for (size_t i = 0; i < agents.size() && i < population.people.size(); i++) set_by_age(*agents[i], population.people[i].age);

	std::unique_ptr<Government> government = options.government ? options.government(options.town.government) : make_government(options.town.government);
	if (government != nullptr)
	{
		governance = std::make_unique<Governance>(options.town, places, population, behaviour, std::move(government), options.seed);
		behaviour.set_governance(governance.get());
	}

	if (options.town.approval.on || options.town.crime.offences || options.town.budget.on)
	{
		money = std::make_unique<Money>(options.town.money, population, options.town.budget, &places, options.seed,
			options.town.benefits);
		m_seed = options.seed;
		m_job_found = options.town.budget.job_found;
	}
	if (options.town.approval.on)
	{
		approval = std::make_unique<Approval>(options.town, behaviour, options.seed);
		if (governance != nullptr) governance->set_approval(approval.get());
		behaviour.set_approval(approval.get()); //with or without a government, for the frightened
	}

	if (asked.offences) crime = std::make_unique<Crime>(options.town, places, population, options.seed);
	if (asked.offences && asked.police)
	{
		police = std::make_unique<Police>(options.town, places, population, governance != nullptr, options.seed);
		crime->set_deterrence(police->deterrence());
	}
	if (asked.offences && (asked.breaches || asked.effects || asked.wariness))
	{
		int squares = reach_outdoors(options.town.disease.infection_radius, options.town.metres_per_square).squares;
		harm = std::make_unique<Harm>(asked, population, options.seed, squares);
		behaviour.set_wary_trips(asked.wary_trips);
	}

	//the outsiders last of all, so that the town's people are drawn the same way with a prison or without
	if (imprisons) prison = std::make_unique<Prison>(options.town, prison_place, places, population, m_located, behaviour, *police,
		options.seed);

	infection->start_them_off(std::vector<std::shared_ptr<Agent>>{ agents[0] });
	if (prison != nullptr)
	{
		infection->start_outsiders_off({ prison->outsiders().begin(), prison->outsiders().begin() + prison->start_infected() });
	}
}

//Whatever is due to change this minute does so before anyone moves, and all at once. Everybody knows of it from then on:
//until people have beliefs of their own about the town, they plan by the roads as they really are.
void Simulation::change_the_town()
{
	RoadOrders::changed what = roads.pass_to(m_minute_count);
	if (!what.closures && !what.slowdowns) return;

	Routes before = routes; //which goes when everyone who is on the move has been told
	bool slower = what.slowdowns && routes.slow_roads(roads.slower());
	if (what.closures)
	{
		routes.close_roads(roads.closed());
		m_movement->roads_changed(agents); //nobody on foot is slowed down
	}
	if (!what.closures && !slower) return;
	cars.roads_changed(before, places);
	transport.roads_changed(before, places, *world);
}

//Once a day, at midnight, people take in what happened on the day that has just ended. The places are still shut as they
//were ordered to be then, because the government has not spoken yet. Nothing here is drawn at random. What they think decides
//who keeps to the orders from now until the next midnight.
//Once a day: the jobs that sentences have cost since the last look come free, and those without work may find one.
void Simulation::find_work(int day)
{
	if (!money->budgets() || prison == nullptr) return; //nothing else costs anyone their job
	const std::vector<prisoner>& sentences = prison->sentences();
	for (; m_sentences_seen < sentences.size(); m_sentences_seen++)
	{
		const prisoner& one = sentences[m_sentences_seen];
		//a guard's seat stays empty
		if (!one.lost_job || prison->guard(one.person)) continue;
		m_jobs.comes_free({ one.job.daily_place, one.job.shift_starts, one.job.shift_ends, one.job.rest_days });
	}
	auto looking = [&](size_t i)
	{
		const person_plan& person = population.people[i];
		if (person.staff || person.daily_place != NOWHERE) return false; //in work, or a student
		if (!person.in_workforce) return false;
		if (!of_working_age(person.age) && !money->has_lost_job(i)) return false;
		return agents[i]->get_infection_state() != Agent::infection_state::DEAD && !agents[i]->in_hospital()
			&& !behaviour.held(i) && !prison->holds(i) && !prison->guard(i);
	};
	for (const auto& [person, one] : m_jobs.fill(m_seed, (uint32_t)day, m_job_found, population.people.size(), looking)) give_job(person, one);
}

//Every copy of the plan that goes by where people work.
void Simulation::give_job(size_t person, const job& one)
{
	behaviour.give_job(person, one);
	money->give_job(person, places, one);
	if (police != nullptr) police->give_job(person, one, places.at((size_t)one.place).is_a_police_station());
	if (harm != nullptr) harm->give_job(person, one);
	cars.give_job(person, one.place);
	prison->give_job(person);
	for (person_plan* copy : { &population.people[person], &m_located[person] })
	{
		copy->staff = true;
		copy->daily_place = one.place;
		copy->shift_starts = one.shift_starts;
		copy->shift_ends = one.shift_ends;
		copy->rest_days = one.rest_days;
	}
}

//Once the day's money is counted: how much each person will cut back until the next count.
void Simulation::go_without()
{
	if (!money->budgets()) return;
	for (size_t i = 0; i < population.people.size(); i++) behaviour.set_cut_back(i, money->cut_back(i));
	money->outings_were_cut(behaviour.take_outings_cut());
}

void Simulation::take_the_mood(CONSTANTS::DAY_OF_THE_WEEK today)
{
	const uint32_t MINUTES_IN_DAY = 1440;
	if (money == nullptr || m_minute_count % MINUTES_IN_DAY != 0) return; //there is money wherever there is approval
	int day = (int)(m_minute_count / MINUTES_IN_DAY);
	auto ended = (CONSTANTS::DAY_OF_THE_WEEK)(((int)today + 6) % 7);
	//whom crime kept from work on the day that ended
	const std::vector<bool> nobody;
	const std::vector<bool>& hurt = harm != nullptr ? harm->kept_from_work() : nobody;
	std::vector<bool> off_sick;
	if (day > 0 && money->budgets())
	{
		for (size_t i = 0; i < population.people.size(); i++) off_sick.push_back(behaviour.off_sick(i, day - 1));
	}
	std::vector<bool> away; //in prison, or waiting to go
	if (day > 0 && money->budgets() && prison != nullptr)
	{
		for (size_t i = 0; i < population.people.size(); i++) away.push_back(prison->holds(i));
	}
	if (approval == nullptr)
	{
		if (day > 0) money->end_the_day(places, ended, agents, {}, hurt, off_sick, away);
		if (day > 0) find_work(day);
		if (day > 0) go_without();
		if (day > 0 && harm != nullptr) harm->paid(m_minute_count - MINUTES_IN_DAY, money->kept_pay());
		return;
	}
	double people = (double)agents.size();

	town_news town;
	std::vector<person_news> news(agents.size());
	std::vector<uint32_t> ill_at_home(population.houses.size()), no_bed_at_home(population.houses.size());
	std::vector<bool> ill(agents.size()), no_bed(agents.size());
	//Everyone has already moved this minute, so the day that counts is the last 1440 minutes with this one in it. That way
	//each minute belongs to one day and no other.
	uint32_t since = day == 0 ? 0 : m_minute_count - (MINUTES_IN_DAY - 1);
	uint32_t needed_a_bed = 0, had_none = 0;
	for (size_t i = 0; i < agents.size(); i++)
	{
		const Agent& agent = *agents[i];
		news[i].dead = agent.get_infection_state() == Agent::infection_state::DEAD;
		ill[i] = visibly_ill(agent);
		no_bed[i] = !news[i].dead && behaviour.had_no_bed(i, since);
		town.visibly_ill += ill[i] ? 1 / people : 0;
		had_none += no_bed[i] ? 1 : 0;
		needed_a_bed += no_bed[i] || agent.in_hospital() || (agent.needs_care() && agent.ready_for_care()) ? 1 : 0;
		int house = population.people[i].house;
		if (house == NOWHERE) continue;
		ill_at_home[(size_t)house] += ill[i] ? 1 : 0;
		no_bed_at_home[(size_t)house] += no_bed[i] ? 1 : 0;
	}
	if (day == 0)
	{
		approval->start_the_day(0, orders(), town, news);
		return;
	}
	town.no_bed = needed_a_bed == 0 ? 0 : (double)had_none / needed_a_bed;
	town.governed = governance != nullptr;
	if (governance != nullptr) town.reported = governance->what_it_knows().cases_this_week / people; //as it was yesterday

	std::vector<bool> stayed_off(agents.size());
	for (const Behaviour::absence& one : behaviour.stayed_off())
	{
		if (one.day != day - 1) continue;
		stayed_off[one.person] = true;
		town.stayed_off++;
	}
	money->end_the_day(places, ended, agents, stayed_off, hurt, off_sick, away);
	find_work(day);
	go_without();
	if (harm != nullptr) harm->paid(m_minute_count - MINUTES_IN_DAY, money->kept_pay());
	//Yesterday's masks and orders still stand, so this counts those who wore one with nobody having told them to
	for (size_t i = 0; i < agents.size(); i++)
	{
		bool told = governance != nullptr && governance->in_force().has(measure::MASKS) && governance->keeps_to(i, measure::MASKS);
		if (!news[i].dead && !told && approval->masks_unasked(i) && old_enough_for_a_mask(population.people[i].age)) town.masked_unasked++;
	}
	for (size_t i = 0; i < agents.size(); i++)
	{
		person_news& one = news[i];
		const person_plan& plan = population.people[i];
		one.kept_away = governance != nullptr && plan.daily_place != NOWHERE && !plan.rests_on(ended)
			&& governance->sent_home(i, places.at((size_t)plan.daily_place));
		//with budgets it is going without that costs approval, however it came about
		one.pay_lost = money->budgets() ? money->disgruntled(i) : money->lost(i);
		one.pay_covered = money->covered(i);
		one.no_bed_close = no_bed[i];
		if (plan.house != NOWHERE)
		{
			one.someone_close_ill = ill_at_home[(size_t)plan.house] > (ill[i] ? 1u : 0u); //besides themselves
			one.no_bed_close = no_bed_at_home[(size_t)plan.house] > 0;
		}
		for (uint32_t friend_of : behaviour.friends_of(i))
		{
			if (behaviour.fallen_out(i, friend_of)) continue;
			one.someone_close_ill = one.someone_close_ill || ill[friend_of];
			one.no_bed_close = one.no_bed_close || no_bed[friend_of];
		}
	}
	approval->start_the_day(day, governance != nullptr ? governance->in_force() : orders(), town, news);
}

//With no government nobody is dressed by one, so the frightened who put a mask on are seen to here. As there, only those
//who have gone in or out of somewhere can have anything to change, except at the start of a day.
void Simulation::wear_masks_unasked()
{
	if (approval == nullptr) return;
	bool new_day = m_minute_count % 1440 == 0;
	bool anyone = approval->anyone_masks_unasked();
	std::vector<Agent*>& moved = places.moved();
	if (anyone || m_masks_unasked)
	{
		places.note_who_moves();
		const government_settings& masks = m_town_government;
		auto dress = [&](Agent& agent)
		{
			if (agent.outsider()) return; //who wears nothing, and is past the end of the town's people
			size_t i = (size_t)agent.number();
			bool wears = approval->masks_unasked(i) && old_enough_for_a_mask(population.people[i].age) && agent.get_inside() != NOWHERE
				&& !agent.in_a_bed() && masks_worn_in(places.at((size_t)agent.get_inside()));
			agent.set_protection(wears ? 1 - masks.mask_protects_others : 1, wears ? 1 - masks.mask_protects_wearer : 1, 1);
		};
		if (new_day) for (auto& agent : agents) dress(*agent);
		else for (Agent* agent : moved) dress(*agent);
		m_masks_unasked = anyone;
	}
	moved.clear();
}

void Simulation::step()
{
	change_the_town();
	if (harm != nullptr) harm->end_what_is_over(m_minute_count, places, cars, behaviour, governance.get(), agents);
	if (prison != nullptr) prison->start_the_minute(m_minute_count,
		{ places, *world, cars, behaviour, agents, money.get(), approval.get(), governance.get() }, *police);
	//let go before the cars are run and anyone moves
	if (police != nullptr) police->end_what_is_over(m_minute_count, *crime, { places, *world, cars, behaviour, agents, money.get(), approval.get(), governance.get(), prison.get() });
	if (prison != nullptr) prison->see_to_beds({ places, *world, cars, behaviour, agents, money.get(), approval.get(), governance.get() },
		m_minute_count, minute_of_day(), day());
	if (harm != nullptr) cars.start_the_minute(m_minute_count, places);
	int minute = minute_of_day();
	CONSTANTS::DAY_OF_THE_WEEK today = day();
	m_weather = (world->get_weather_score() - world->min_weather_score) / (world->max_weather_score - world->min_weather_score);

	m_movement->set_minute(m_minute_count);
	transport.run_vehicles(places, *world);
	cars.run_cars(places, *world, behaviour, agents, minute);
	behaviour.clear_away_meet_ups(m_minute_count);
	//before anyone moves, and with the cars gone that are going
	if (police != nullptr) police->work({ m_minute_count, minute, today }, *crime, { places, *world, cars, behaviour, agents, money.get(), approval.get(), governance.get(), prison.get() });
	//after the police, so that whoever they have just handed over is not missed
	if (prison != nullptr)
	{
		prison->miss_shifts({ m_minute_count, minute, today },
			{ places, *world, cars, behaviour, agents, money.get(), approval.get(), governance.get() });
	}

	for (size_t i = 0; i < agents.size(); i++)
	{
		Agent& agent = *agents[i];
		if (agent.get_infection_state() == Agent::infection_state::DEAD)
		{
			transport.note_death(agent);
			places.leave(agent); //the dead are taken away, and go nowhere else
			continue;
		}
		//whoever is sentenced goes where the prison puts them, and nowhere of their own
		if (prison != nullptr && prison->holds(i))
		{
			behaviour.pass_a_minute(i, agent, m_minute_count, minute, places);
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
			if (inside != NOWHERE && cars.waiting(i) && (agent.working_here() || places.at((size_t)inside).shut()
				|| !places.within_hours((size_t)inside, minute, today)))
			{
				places.leave(agent);
			}
			behaviour.pass_a_minute(i, agent, m_minute_count, minute, places); //aboard something, and being carried
			continue;
		}
		wanted = heading_for;

		//A guard on duty who has reached their police station is moved into the prison, and works the shift there
		if (prison != nullptr && prison->guard(i) && wanted == (int)prison->gate(i) && behaviour.working_now(i, wanted, minute, today)
			&& !(agent.needs_care() && agent.ready_for_care()) && !agent.hurt())
		{
			const Places::building& gate = places.at((size_t)wanted);
			if (agent.get_inside() == (int)prison->place() || agent.get_location() == std::pair<unsigned int, unsigned int>(gate.x, gate.y))
			{
				if (agent.get_inside() != (int)prison->place()) places.enter(prison->place(), agent, true); //leaving wherever they were
				behaviour.pass_a_minute(i, agent, m_minute_count, minute, places);
				continue;
			}
		}

		if (wanted == NOWHERE)
		{
			//someone hurt with no home does not stay where they were when it happened
			//nor does a guard with no home stay in the prison after their shift
			if (agent.hurt() || agent.in_injury_bed() || (prison != nullptr && agent.get_inside() == (int)prison->place())) places.leave(agent);
			//nowhere to be: wander, as people did before there were buildings
			agent.set_task_state(Agent::task_state::IDLE);
			m_movement->update_agent(agents[i]);
			behaviour.pass_a_minute(i, agent, m_minute_count, minute, places);
			continue;
		}
		//A nurse too ill to be at work is a patient like any other, and one again on the staff once they are over it
		bool working_here = behaviour.working_now(i, wanted, minute, today) && !(agent.needs_care() && agent.ready_for_care())
			&& !agent.hurt();
		if (agent.get_inside() == wanted)
		{
			//A patient keeps the bed they have when their illness starts or stops needing one, and only what it is for changes
			bool ill_enough = agent.needs_care() && agent.ready_for_care();
			if (agent.in_injury_bed() && ill_enough)
			{
				agent.set_in_injury_bed(false);
				agent.set_in_hospital(true);
			}
			else if (agent.in_hospital() && !ill_enough && agent.hurt_needs_bed())
			{
				agent.set_in_hospital(false);
				agent.set_in_injury_bed(true);
			}
			const Places::building& here = places.at((size_t)wanted);
			bool can_change = here.type == building_type::HOSPITAL || m_leave_early_for_work;
			if (can_change && !here.station && !here.vehicle && agent.working_here() != working_here)
			{
				places.leave(agent);
				//There is room. Staff always fit where they already were, and nobody on the staff stays as a patient unless
				//Behaviour has just found them a bed.
				places.enter((size_t)wanted, agent, working_here);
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
			welcome = welcome && !destination.damaged; //nobody is let into a burnt place, to work or otherwise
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

	take_the_mood(today); //before the government speaks, so that what people think today is about yesterday
	//What benefits came to is what the government hears of them, and what it orders of them is paid from the next midnight
	bool paying = money != nullptr && money->benefits();
	if (governance != nullptr && paying) governance->set_benefit_cost(money->today().benefit);
	if (governance != nullptr) governance->pass_a_minute(m_minute_count, places, agents);
	else wear_masks_unasked();
	if (governance != nullptr && paying) money->set_orders(governance->in_force());
	//After the government has spoken, so that today's rules are the ones broken. It looks at the town and changes nothing.
	if (crime != nullptr)
	{
		crime->pass_a_minute({ m_minute_count, minute, today },
			{ places, *world, cars, behaviour, governance.get(), approval.get(), money.get(), agents });
		if (harm != nullptr)
		{
			harm->happen(*crime, m_minute_count, places, cars, behaviour, governance.get(), approval.get(), money.get(), agents);
		}
		if (police != nullptr)
		{
			police->catch_breaches({ m_minute_count, minute, today }, *crime,
				{ places, *world, cars, behaviour, agents, money.get(), approval.get(), governance.get() });
		}
		if (police != nullptr) police->take_on(m_minute_count, *crime); //so that each day has what was written down in it
	}
	infection->run_infection(Infection::infection_type::EVERYWHERE);
	transport.note_infections(infection->just_caught_it(), m_minute_count, places);
	for (const Agent* agent : infection->just_caught_it())
	{
		if (agent->outsider()) continue; //left out of the town's figures, so of this too
		auto [x, y] = agent->get_location();
		catchings.push_back({ m_minute_count, agent->number(), (uint8_t)kind_of(places, agent->get_inside()), agent->get_inside(), x, y });
	}
	if (harm != nullptr) harm->note_infections(m_minute_count, infection->just_caught_it(), governance.get(), agents);
	if (police != nullptr)
	{
		police->note_infections(infection->just_caught_it(), m_minute_count, { places, *world, cars, behaviour, agents });
	}
	if (prison != nullptr) prison->note_infections(m_minute_count, infection->just_caught_it());
	if (prison != nullptr) prison->count_the_minute(m_minute_count, agents, behaviour);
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
