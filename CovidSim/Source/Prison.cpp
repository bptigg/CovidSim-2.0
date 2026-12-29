#include "Prison.h"

#include <algorithm>
#include <cmath>

#include "Infection.h"
#include "Keyed.h"

namespace
{
	const uint32_t PEOPLE_TO_A_LOT = 600;
	const uint32_t PLACES_IN_A_LOT = 20, OUTSIDERS_IN_A_LOT = 16, STAFF_IN_A_LOT = 5;

	const uint32_t MINUTES_IN_DAY = 1440, SLOT = 8 * 60;
	const uint32_t SEATS = 5; // the fewest there are turns for, so that nobody works two running
	const uint32_t YOUNGEST_GUARD = 18, OLDEST_GUARD = 64;

	bool dead(const Agent& agent) { return agent.get_infection_state() == Agent::infection_state::DEAD; }
}

prison_size size_of_prison(const crime_settings& settings, uint32_t people, std::vector<std::string>* warnings)
{
	uint32_t lots = std::max(1u, people / PEOPLE_TO_A_LOT);
	auto said = [lots](double asked, uint32_t usual) { return asked < 0 ? usual * lots : (uint32_t)asked; };
	prison_size size{ said(settings.prison_places, PLACES_IN_A_LOT), said(settings.prison_outsiders, OUTSIDERS_IN_A_LOT),
		said(settings.prison_staff, STAFF_IN_A_LOT), (uint32_t)settings.prison_start_infected };
	if (size.outsiders > size.places)
	{
		if (warnings) warnings->push_back("The prison has " + std::to_string(size.places) + " places, so it holds that many outsiders, not "
			+ std::to_string(size.outsiders) + ".");
		size.outsiders = size.places;
	}
	size.start_infected = std::min(size.start_infected, size.outsiders);
	return size;
}

void hire_guards(population_plan& population, const Places& places, uint32_t many, uint32_t seed)
{
	std::vector<size_t> stations;
	for (size_t i = 0; i < places.count(); i++) if (places.at(i).is_a_police_station()) stations.push_back(i);
	if (stations.empty() || many == 0) return;

	std::vector<std::pair<double, uint32_t>> could;
	for (size_t i = 0; i < population.people.size(); i++)
	{
		const person_plan& person = population.people[i];
		if (!person.staff || person.daily_place == NOWHERE || person.age < YOUNGEST_GUARD || person.age > OLDEST_GUARD) continue;
		const Places::building& work = places.at((size_t)person.daily_place);
		if (work.station || work.type != building_type::GENERIC_WORK) continue;
		could.push_back({ keyed::luck(seed, (uint32_t)i, 0, (uint32_t)keyed::purpose::GUARD_CHOSEN), (uint32_t)i });
	}
	std::sort(could.begin(), could.end());
	could.resize(std::min(could.size(), (size_t)many));
	for (const auto& [luck, who] : could)
	{
		person_plan& person = population.people[who];
		size_t nearest = stations.front();
		if (person.house != NOWHERE)
		{
			const Places::building& home = places.at(population.houses[(size_t)person.house]);
			auto away = [&](size_t station) { return std::hypot((double)places.at(station).x - home.x, (double)places.at(station).y - home.y); };
			nearest = *std::min_element(stations.begin(), stations.end(), [&](size_t one, size_t other) { return away(one) < away(other); });
		}
		person.daily_place = (int)nearest;
		population.guards.push_back(who);
	}
	std::sort(population.guards.begin(), population.guards.end());
}

bool guard_on_duty(uint32_t which, uint32_t guards, uint64_t slot)
{
	if (which >= guards) return false;
	uint64_t seats = std::max(guards, SEATS);
	uint64_t at_once = std::max<uint64_t>(1, seats / SEATS);
	return (which + seats - (slot * at_once) % seats) % seats < at_once;
}

bool loses_job(uint32_t seed, uint32_t person, uint32_t count, double chance)
{
	return keyed::luck(seed, person, count, (uint32_t)keyed::purpose::JOB_LOST) < chance;
}

uint32_t days_inside(const crime_settings& settings, const std::vector<police_record>& offences)
{
	double longest = 0; // in days really served
	for (const police_record& one : offences)
	{
		double real = one.arson ? settings.prison_sentence_arson
			: one.what == offence::ASSAULT && one.injury ? settings.prison_sentence_injury
			: settings.prison_sentence[(size_t)one.what];
		longest = std::max(longest, real);
	}
	return std::max((uint32_t)settings.prison_shortest, (uint32_t)std::llround(longest / settings.prison_speed));
}

size_t Prison::waiting_at(size_t police_station) const
{
	return (size_t)std::count_if(m_sentences.begin(), m_sentences.end(), [&](const prisoner& one)
	{
		return one.how == sentence_end::SERVING && one.now == whereabouts::WAITING && one.gate == police_station; //not those in hospital
	});
}

bool Prison::can_make_room(size_t police_station) const
{
	return waiting_at(police_station) > 0 && std::any_of(m_sentences.begin(), m_sentences.end(), [](const prisoner& one)
	{
		return one.how == sentence_end::SERVING && one.bunk != NOWHERE; //with no places for townspeople, there is nobody
	});
}

void Prison::make_room(size_t police_station, uint32_t count, const police_view& view)
{
	prisoner* least = nullptr; //never an outsider, who is not in this list
	for (prisoner& one : m_sentences)
	{
		if (one.how != sentence_end::SERVING || one.bunk == NOWHERE) continue;
		if (least == nullptr || std::make_pair(one.until, one.person) < std::make_pair(least->until, least->person)) least = &one;
	}
	if (least == nullptr) return;
	end(*least, count, sentence_end::EARLY, view);
	for (prisoner& one : m_sentences)
	{
		if (one.how == sentence_end::SERVING && one.now == whereabouts::WAITING && one.gate == police_station)
		{
			admit(one, view);
			return;
		}
	}
}

//The outsiders' own are the first, and stay theirs even when one of them has died
int Prison::free_bunk() const
{
	for (uint32_t bunk = m_size.outsiders; bunk < m_size.places; bunk++)
	{
		if (std::none_of(m_sentences.begin(), m_sentences.end(), [&](const prisoner& one)
			{
				return one.how == sentence_end::SERVING && one.bunk == (int)bunk;
			})) return (int)bunk;
	}
	return NOWHERE;
}

void Prison::admit(prisoner& one, const police_view& view)
{
	int bunk = free_bunk();
	if (bunk == NOWHERE) return;
	one.bunk = bunk;
	Agent& agent = *view.agents[one.person];
	agent.set_cell((int)((uint32_t)bunk % m_cells));
	view.behaviour.hold(one.person, m_place);
	if (agent.in_a_bed()) return; //they will come from the hospital when they are better
	one.now = whereabouts::INSIDE;
	view.places.enter(m_place, agent, false); //their square stays the station's, where they will come out
}

void Prison::sentence(size_t person, size_t police_station, uint32_t count, uint32_t days, bool stranded, const police_view& view)
{
	prisoner one;
	one.person = (uint32_t)person;
	one.gate = police_station;
	one.since = count;
	one.until = count + days * MINUTES_IN_DAY;
	one.stranded = stranded;
	//drawn now, from nothing that depends on how long they got
	person_plan& plan = m_population->people[person];
	one.job = plan;
	one.lost_job = plan.staff && plan.daily_place != NOWHERE && loses_job(m_seed, (uint32_t)person, count, m_job_lost);
	if (one.lost_job)
	{
		//every copy of the plan that goes by where people work
		view.behaviour.lose_job(person);
		m_police->lose_job(person);
		if (view.money != nullptr) view.money->lose_job(person);
		for (person_plan* copy : { &plan, &(*m_located)[person] })
		{
			copy->staff = false;
			copy->daily_place = NOWHERE;
		}
	}
	prison_day& today = on(count);
	today.sentenced++;
	today.jobs_lost += one.lost_job;
	today.no_adult_at_home += stranded;
	m_holding[person] = (int)m_sentences.size();
	m_sentences.push_back(one);
	admit(m_sentences.back(), view);
}

void Prison::end(prisoner& one, uint32_t count, sentence_end how, const police_view& view)
{
	Agent& agent = *view.agents[one.person];
	one.infectious_when_freed = how != sentence_end::DIED && agent.get_infection_state() == Agent::infection_state::INFECTED;
	if (!agent.in_a_bed()) view.places.leave(agent); //in a hospital bed they stay, as any other patient
	view.behaviour.let_go(one.person);
	agent.set_cell(-1);
	one.freed = (int)count;
	one.how = how;
	m_holding[one.person] = NOWHERE;
	prison_day& today = on(count);
	if (how == sentence_end::DIED) today.townspeople_dead++;
	else today.released++;
	today.released_early += how == sentence_end::EARLY;
	today.released_infectious += one.infectious_when_freed;
}

void Prison::give_shift(uint32_t which, uint64_t after, Behaviour& behaviour, Police& police)
{
	officer_inside& one = m_guards[which];
	for (one.slot = after; !guard_on_duty(which, (uint32_t)m_guards.size(), one.slot); one.slot++) {}
	uint32_t starts = (uint32_t)(one.slot * SLOT % MINUTES_IN_DAY), ends = (starts + SLOT) % MINUTES_IN_DAY;
	//a run begins on a Monday, and the shift's day is the only one they do not rest on
	uint8_t rests = (uint8_t)(0x7F & ~(1u << (one.slot * SLOT / MINUTES_IN_DAY % 7)));
	behaviour.set_shift(one.person, starts, ends, rests);
	police.set_shift(one.person, starts, ends, rests);
	for (prisoner& sentenced : m_sentences) //a guard who is inside goes on missing the shifts that the rota gives them
	{
		if (sentenced.person != one.person) continue;
		sentenced.job.shift_starts = starts;
		sentenced.job.shift_ends = ends;
		sentenced.job.rest_days = rests;
	}
}

void Prison::miss_shifts(const crime_moment& moment, const police_view& view)
{
	if (view.money == nullptr) return;
	uint32_t day = moment.count / MINUTES_IN_DAY + 1;
	for (const prisoner& one : m_sentences)
	{
		bool inside = one.how == sentence_end::SERVING;
		bool after = !inside && one.how != sentence_end::DIED && one.lost_job && !one.hired_again && m_pay_after;
		if ((!inside && !after) || m_paid_to[one.person] == day || dead(*view.agents[one.person])
			|| !misses_a_shift(one.job, one.person, moment, view)) continue;
		view.money->miss_a_day(one.person, moment.count / MINUTES_IN_DAY);
		m_paid_to[one.person] = day;
		on(moment.count).pay_lost += 1;
	}
}

Prison::Prison(const scenario& town, size_t place, Places& places, population_plan& population, std::vector<person_plan>& located,
	Behaviour& behaviour, Police& police, uint32_t seed) : m_holding(population.people.size(), NOWHERE), m_population(&population),
	m_located(&located), m_police(&police), m_paid_to(population.people.size()), m_pay_after(town.crime.prison_pay_after > 0),
	m_seed(seed),
	m_job_lost(town.crime.prison_job_lost), m_guard_of(population.people.size(), NOWHERE), m_place(place)
{
	uint32_t people = town.people;
	m_size = size_of_prison(town.crime, people, &m_warnings);
	uint32_t youngest = (uint32_t)town.crime.prison_age_from, oldest = (uint32_t)town.crime.prison_age_to;
	//Outsider k has bunk k, and the bunks are dealt round the cells, so the spare ones are beside outsiders too.
	uint32_t cell = (uint32_t)town.crime.prison_cell;
	m_cells = (m_size.places + cell - 1) / cell;
	for (uint32_t k = 0; k < m_size.outsiders; k++)
	{
		double luck = keyed::luck(seed, k, 0, (uint32_t)keyed::purpose::OUTSIDER_AGE);
		int age = (int)(youngest + (uint32_t)(luck * (oldest - youngest + 1)));
		auto outsider = std::make_shared<Agent>(Agent::outsider_tag(), people + k, age);
		set_by_age(*outsider, (uint32_t)age);
		outsider->set_cell((int)(k % m_cells));
		places.enter(m_place, *outsider, false);
		m_outsiders.push_back(std::move(outsider));
	}
	m_refused.resize(m_outsiders.size());
	m_counted_dead.resize(m_outsiders.size());
	for (uint32_t person : population.guards)
	{
		m_guard_of[person] = (int)m_guards.size();
		m_guards.push_back({ person, (size_t)population.people[person].daily_place, 0 });
	}
	for (uint32_t which = 0; which < m_guards.size(); which++) give_shift(which, 0, behaviour, police);
	if (std::none_of(places.all().begin(), places.all().end(), [](const Places::building& one) { return one.is_a_police_station(); }))
	{
		m_warnings.push_back("There is no police station, so nobody can be sent to the prison, and nobody guards it.");
	}
	else if (m_guards.size() < m_size.staff)
	{
		m_warnings.push_back("Only " + std::to_string(m_guards.size()) + " of the " + std::to_string(m_size.staff)
			+ " guards for the prison could be taken from the town's offices.");
	}
}

prison_day& Prison::on(uint32_t count)
{
	size_t day = count / MINUTES_IN_DAY;
	if (m_days.size() <= day) m_days.resize(day + 1);
	return m_days[day];
}

void Prison::count_the_minute(uint32_t count, const std::vector<std::shared_ptr<Agent>>& agents, const Behaviour& behaviour)
{
	prison_day& today = on(count);
	uint32_t in = 0;
	for (const officer_inside& one : m_guards)
	{
		const Agent& agent = *agents[one.person];
		in += agent.get_inside() == (int)m_place && agent.working_here();
	}
	today.guard_minutes += in;
	today.minutes_unguarded += in == 0;

	today.outsiders_inside = today.outsider_beds = today.townspeople_inside = today.waiting = 0;
	for (const auto& outsider : m_outsiders)
	{
		today.outsiders_inside += !dead(*outsider) && outsider->get_inside() == (int)m_place;
		today.outsider_beds += !dead(*outsider) && outsider->in_a_bed();
	}
	for (const prisoner& one : m_sentences)
	{
		if (one.how != sentence_end::SERVING) continue;
		today.townspeople_inside += one.now == whereabouts::INSIDE;
		today.waiting += one.bunk == NOWHERE;
	}
	size_t without = behaviour.no_bed().size();
	if (today.outsider_beds > 0) today.turned_away_outsider_in_bed += (uint32_t)(without - m_no_bed_seen);
	m_no_bed_seen = without;
}

void Prison::start_the_minute(uint32_t minute_count, const police_view& view, Police& police)
{
	Places& places = view.places;
	Behaviour& behaviour = view.behaviour;
	for (prisoner& one : m_sentences)
	{
		if (one.how != sentence_end::SERVING) continue;
		if (dead(*view.agents[one.person])) end(one, minute_count, sentence_end::DIED, view);
		else if (minute_count >= one.until) end(one, minute_count, sentence_end::SERVED, view);
	}
	for (uint32_t which = 0; which < m_guards.size(); which++)
	{
		if (minute_count >= (m_guards[which].slot + 1) * SLOT) give_shift(which, m_guards[which].slot + 1, behaviour, police);
	}
	for (size_t k = 0; k < m_outsiders.size(); k++)
	{
		if (!dead(*m_outsiders[k]) || m_counted_dead[k]) continue;
		places.leave(*m_outsiders[k]); //from a hospital bed too, which nothing else would see to
		m_counted_dead[k] = true;
		on(minute_count).outsiders_dead++;
	}
	for (prisoner& one : m_sentences) //in the order they were sentenced, so whoever has waited longest goes first
	{
		if (one.how == sentence_end::SERVING && one.bunk == NOWHERE) admit(one, view);
	}
}

void Prison::note_infections(uint32_t count, const std::vector<Agent*>& caught)
{
	for (const Agent* agent : caught)
	{
		if (agent->get_inside() != (int)m_place) continue;
		if (agent->outsider()) on(count).caught_by_outsiders++;
		else if (holds(agent->number()) || !guard(agent->number())) on(count).caught_by_prisoners++;
		else on(count).caught_by_guards++;
	}
}

//The nearest one, rather than looking about as townspeople do, which would draw from their dice
int Prison::nearest_hospital(const Places& places, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day) const
{
	const Places::building& here = places.at(m_place);
	int nearest = NOWHERE;
	double best = 0;
	for (size_t i = 0; i < places.count(); i++)
	{
		const Places::building& there = places.at(i);
		if (there.type != building_type::HOSPITAL || there.station || there.vehicle || !there.has_room(false)
			|| !places.serving(i, minute_of_day, day)) continue;
		double away = std::hypot((double)there.x - here.x, (double)there.y - here.y);
		if (nearest == NOWHERE || away < best)
		{
			nearest = (int)i;
			best = away;
		}
	}
	return nearest;
}

void Prison::see_to_beds(const police_view& view, uint32_t count, int minute_of_day, CONSTANTS::DAY_OF_THE_WEEK day)
{
	Places& places = view.places;
	for (size_t k = 0; k < m_outsiders.size(); k++)
	{
		Agent& outsider = *m_outsiders[k];
		if (dead(outsider)) continue;
		if (!(outsider.needs_care() && outsider.ready_for_care()))
		{
			m_refused[k] = false;
			if (outsider.in_a_bed()) places.enter(m_place, outsider, false);
			continue;
		}
		if (outsider.in_a_bed()) continue;
		int nearest = nearest_hospital(places, minute_of_day, day);
		if (nearest != NOWHERE) places.enter((size_t)nearest, outsider, false);
		else if (!m_refused[k])
		{
			m_refused[k] = true;
			on(count).turned_away++;
		}
	}

	//Townspeople are on the map, so their squares go with them
	for (prisoner& one : m_sentences)
	{
		if (one.how != sentence_end::SERVING) continue;
		Agent& agent = *view.agents[one.person];
		if (dead(agent)) continue;
		if (!agent.needs_care()) view.behaviour.over_illness(one.person);
		if (!agent.hurt()) view.behaviour.over_injury(one.person);
		bool ill = agent.needs_care() && agent.ready_for_care();
		auto go_to = [&](size_t square_of, size_t place)
		{
			const Places::building& there = places.at(square_of);
			view.world.edit_agent_location({ there.x, there.y }, agent); //never set_location
			places.enter(place, agent, false);
		};
		auto go_back = [&]()
		{
			size_t back = one.bunk == NOWHERE ? one.gate : m_place;
			one.now = one.bunk == NOWHERE ? whereabouts::WAITING : whereabouts::INSIDE;
			if (agent.get_inside() != (int)back) go_to(one.gate, back);
		};
		if (!ill && !agent.hurt_needs_bed())
		{
			one.refused = false;
			go_back();
		}
		else if (agent.in_a_bed())
		{
			//the bed is kept, and only what it is for changes
			agent.set_in_hospital(ill);
			agent.set_in_injury_bed(!ill);
		}
		else if (int nearest = nearest_hospital(places, minute_of_day, day); nearest != NOWHERE)
		{
			go_to((size_t)nearest, (size_t)nearest);
			one.now = whereabouts::HOSPITAL;
		}
		else
		{
			go_back(); //they stay where they are held, and hope
			view.behaviour.note_no_bed(one.person, count, !ill);
			if (!one.refused) on(count).turned_away++;
			one.refused = true;
		}
	}
}
