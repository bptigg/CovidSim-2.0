#include "Police.h"

#include <algorithm>
#include <cmath>

#include "Keyed.h"
#include "Prison.h"

namespace
{
	const uint32_t MINUTES_IN_DAY = 1440;
	const double ROUNDING = 1e-9; // minutes are added up in shares

	bool dead(const Agent& agent) { return agent.get_infection_state() == Agent::infection_state::DEAD; }
}

police_plan plan_for(const crime_settings& settings, bool governed)
{
	police_plan plan;
	if (!governed)
	{
		plan.first[(size_t)offence::ASSAULT] = true;
		return plan;
	}
	plan.level = settings.police_level;
	for (size_t i = 0; i < crime_settings::DRAWN; i++) plan.first[i] = settings.police_first[i] != 0;
	plan.rule_fines = settings.rule_fines;
	return plan;
}

const char* name_of(case_stage stage)
{
	const char* const NAMES[] = { "new", "screened", "to arrest", "held", "closed" };
	return NAMES[(size_t)stage];
}

const char* name_of(case_end end)
{
	const char* const NAMES[] = { "open", "nothing to go on", "withdrawn", "not identified", "not caught", "suspect died",
		"out of time", "no action", "fine", "prison" };
	return NAMES[(size_t)end];
}

bool serious(const police_record& record)
{
	return record.what == offence::BURGLARY || record.arson || (record.what == offence::ASSAULT && record.injury);
}

case_end how_it_ends(double luck, double punished, double prison, bool serious, bool repeat)
{
	if (luck >= punished) return case_end::NO_ACTION;
	return (serious || repeat) && luck < prison ? case_end::PRISON : case_end::FINE; //settings check: prison <= punished
}

Police::Police(const scenario& town, const Places& places, const population_plan& population, bool governed, unsigned int seed)
	: m_settings(town.crime), m_plan(plan_for(town.crime, governed)), m_seed(seed), m_people(population.people),
	m_fined_before(population.people.size())
{
	for (person_plan& person : m_people) //homes as place numbers, rather than places in the list of houses
	{
		if (person.house != NOWHERE) person.house = (int)population.houses[(size_t)person.house];
	}
	for (size_t i = 0; i < places.count(); i++) if (places.at(i).is_a_police_station()) m_stations.push_back(i);
	for (size_t i = 0; i < population.people.size(); i++)
	{
		const person_plan& person = population.people[i];
		if (!person.staff || person.daily_place == NOWHERE || !places.at((size_t)person.daily_place).is_a_police_station()) continue;
		//the prison's guards go in and out by the station, and are no officers of it
		if (std::binary_search(population.guards.begin(), population.guards.end(), (uint32_t)i)) continue;
		m_officers.push_back({ (uint32_t)i, (size_t)person.daily_place });
		uint32_t shift = (person.shift_ends + MINUTES_IN_DAY - person.shift_starts) % MINUTES_IN_DAY;
		for (int day = 0; day < 7; day++)
		{
			if (!person.rests_on((CONSTANTS::DAY_OF_THE_WEEK)day)) m_hours_a_week += (shift == 0 ? MINUTES_IN_DAY : shift) / 60.0;
		}
	}
	if (!m_officers.empty()) m_strength = (m_plan.level * m_hours_a_week / (double)population.people.size()) / (0.5 * 80 / 600);
}

void Police::give_job(size_t person, const job& one, bool at_a_station)
{
	m_people[person].staff = true;
	m_people[person].daily_place = one.place;
	set_shift(person, one.shift_starts, one.shift_ends, one.rest_days);
	if (!at_a_station) return; //an officer who has left is never on duty, as they are never at work there again
	for (officer& who : m_officers)
	{
		if (who.person != (uint32_t)person) continue;
		who.police_station = (size_t)one.place;
		return;
	}
	m_officers.push_back({ (uint32_t)person, (size_t)one.place });
}

police_day& Police::on(uint32_t count)
{
	size_t day = count / MINUTES_IN_DAY;
	while (day >= m_days.size())
	{
		//whatever is open or held stays so until something is done about it
		police_day next;
		next.open = (uint32_t)m_open.size();
		next.held = (uint32_t)m_held.size();
		m_days.push_back(next);
	}
	return m_days[day];
}

void Police::take_on(uint32_t count, const Crime& crime)
{
	const std::vector<police_record>& records = crime.records();
	police_day& today = on(count);
	while (m_taken < records.size() && records[m_taken].reported <= count)
	{
		const police_record& record = records[m_taken++];
		if (record.what == offence::RULE_BREAKING) continue; //which is never an arrest
		police_case one;
		one.record = record;
		one.touched = record.reported;
		m_open.push_back(m_cases.size());
		m_cases.push_back(one);
		today.taken_on++;
		today.open = (uint32_t)m_open.size();
	}
}

bool Police::on_duty(const officer& one, const crime_moment& moment, const police_view& view) const
{
	const Agent& agent = *view.agents[one.person];
	return !dead(agent) && agent.get_inside() == (int)one.police_station && agent.working_here()
		&& view.behaviour.working_now(one.person, (int)one.police_station, moment.of_day, moment.today);
}

bool Police::can_be_arrested(size_t person, const police_view& view) const
{
	const Agent& agent = *view.agents[person];
	if (dead(agent) || view.behaviour.held(person) || agent.get_inside() == NOWHERE || agent.working_here()
		|| view.cars.waiting(person)) return false;
	const Places::building& place = view.places.at((size_t)agent.get_inside());
	if (place.car || place.vehicle || place.station || place.type == building_type::HOSPITAL) return false;
	return !agent.in_a_bed() && !(agent.needs_care() && agent.ready_for_care()) && !agent.hurt_needs_bed();
}

//Cells are counted from who is held, never from who is inside, as officers take up none
std::optional<size_t> Police::station_for(size_t person, const police_view& view) const
{
	//the place they are in says where they are: their own square may be where they got on a bus
	const Places::building& from = view.places.at((size_t)view.agents[person]->get_inside());
	uint32_t x = from.x, y = from.y;
	std::optional<size_t> nearest;
	double best = 0;
	for (size_t station : m_stations)
	{
		const Places::building& place = view.places.at(station);
		size_t used = (size_t)std::count_if(m_held.begin(), m_held.end(), [&](const detainee& one) { return one.police_station == station; });
		if (view.prison != nullptr) used += view.prison->waiting_at(station);
		double away = std::hypot((double)place.x - x, (double)place.y - y);
		if (used < place.capacity && (!nearest || away < best))
		{
			nearest = station;
			best = away;
		}
	}
	if (nearest || view.prison == nullptr) return nearest;
	//with every cell taken, one in which someone waits for the prison can be had
	for (size_t station : m_stations)
	{
		const Places::building& place = view.places.at(station);
		double away = std::hypot((double)place.x - x, (double)place.y - y);
		if (view.prison->can_make_room(station) && (!nearest || away < best))
		{
			nearest = station;
			best = away;
		}
	}
	return nearest;
}

void Police::arrest(size_t person, uint32_t count, const police_view& view)
{
	size_t station = *station_for(person, view);
	Agent& agent = *view.agents[person];
	const Places::building& place = view.places.at(station);
	view.behaviour.give_up(person);
	view.places.leave(agent);
	view.world.edit_agent_location({ place.x, place.y }, agent); //never set_location, which leaves them on the old square's list
	if (view.prison != nullptr)
	{
		size_t used = view.prison->waiting_at(station)
			+ (size_t)std::count_if(m_held.begin(), m_held.end(), [&](const detainee& one) { return one.police_station == station; });
		if (used >= place.capacity) view.prison->make_room(station, count, view);
	}
	view.places.enter(station, agent, false);
	view.behaviour.hold(person, station);
	double luck = keyed::luck(m_seed, (uint32_t)person, count, (uint32_t)keyed::purpose::HOURS_HELD);
	double hours = m_settings.held_from + luck * (m_settings.held_to - m_settings.held_from);
	m_held.push_back({ (uint32_t)person, station, count, count + (uint32_t)std::llround(hours * 60) });
	on(count).held = (uint32_t)m_held.size();
	if (leaves_no_adult(person, view)) on(count).no_adult_at_home++;
}

//One holding ends everything that the police have against them, however far along, in one way
void Police::release(size_t which, uint32_t count, const police_view& view)
{
	detainee one = m_held[which];
	m_held.erase(m_held.begin() + (long)which);
	std::vector<size_t> theirs;
	bool grave = false;
	for (size_t i : m_open)
	{
		if (m_cases[i].record.suspect != (int)one.person) continue;
		theirs.push_back(i);
		grave = grave || serious(m_cases[i].record);
	}
	case_end end = case_end::SUSPECT_DIED;
	if (!theirs.empty() && !dead(*view.agents[one.person]))
	{
		double luck = keyed::luck(m_seed, one.person, one.since, (uint32_t)keyed::purpose::CRIME_OUTCOME);
		end = how_it_ends(luck, m_settings.punished, m_settings.prison, grave, m_fined_before[one.person]);
		if (end == case_end::FINE && view.money != nullptr) view.money->take(one.person, m_settings.fine);
		if (end != case_end::NO_ACTION) m_fined_before[one.person] = true;
		//where there is no prison, a prison result is written down as that and they are let go
	}
	for (size_t i : theirs)
	{
		m_cases[i].arrested = (int)one.since;
		m_cases[i].let_go = (int)count;
		close(i, end, count);
	}
	if (end == case_end::PRISON && view.prison != nullptr)
	{
		std::vector<police_record> settled;
		for (size_t i : theirs) settled.push_back(m_cases[i].record);
		view.prison->sentence(one.person, one.police_station, count, days_inside(m_settings, settled),
			leaves_no_adult(one.person, view), view); //who stay held until the prison lets them out
	}
	else
	{
		Agent& agent = *view.agents[one.person];
		if (agent.get_inside() == (int)one.police_station) view.places.leave(agent);
		view.behaviour.let_go(one.person);
	}
	on(count).held = (uint32_t)m_held.size();
}

void Police::note_infections(const std::vector<Agent*>& caught, uint32_t count, const police_view& view)
{
	for (const Agent* agent : caught)
	{
		int inside = agent->get_inside();
		if (inside != NOWHERE && view.places.at((size_t)inside).is_a_police_station()) on(count).caught_in_station++;
	}
}

void Police::count_those_held(const crime_moment& moment, const police_view& view)
{
	for (detainee& one : m_held)
	{
		if (!one.infectious && view.agents[one.person]->get_infection_state() == Agent::infection_state::INFECTED)
		{
			one.infectious = true;
			on(moment.count).held_infectious++;
		}
		bool attended = std::any_of(m_officers.begin(), m_officers.end(), [&](const officer& who)
		{
			return who.police_station == one.police_station && on_duty(who, moment, view);
		});
		if (!attended) on(moment.count).hours_with_no_officer += 1.0 / 60;
	}
}

//A home with a child in it, where every other grown-up alive is held or in a bed
bool Police::leaves_no_adult(size_t person, const police_view& view) const
{
	const uint32_t ADULT = 18;
	int house = m_people[person].house;
	if (house == NOWHERE) return false;
	bool child = false;
	for (size_t other = 0; other < m_people.size(); other++)
	{
		if (other == person || m_people[other].house != house || dead(*view.agents[other])) continue;
		if (m_people[other].age < ADULT) child = true;
		else if (!view.behaviour.held(other) && !view.agents[other]->in_a_bed()) return false;
	}
	return child;
}

void Police::end_what_is_over(uint32_t count, const Crime&, const police_view& view)
{
	for (size_t i = 0; i < m_held.size();)
	{
		const Agent& agent = *view.agents[m_held[i].person];
		if (dead(agent) || count >= m_held[i].until || (agent.needs_care() && agent.ready_for_care()) || agent.hurt_needs_bed())
		{
			release(i, count, view);
		}
		else i++;
	}
}

bool misses_a_shift(const person_plan& plan, size_t person, const crime_moment& moment, const police_view& view)
{
	if (!plan.staff || plan.daily_place == NOWHERE || moment.of_day != (int)plan.shift_starts || plan.rests_on(moment.today)) return false;
	//with budgets, someone locked up cannot work from home either, and would have been paid for staying away while hurt or
	//while the place was damaged
	if (view.money != nullptr && view.money->budgets()) return true;
	return !view.agents[person]->hurt() && !view.behaviour.shut_out(person, view.places.at((size_t)plan.daily_place));
}

//Whoever is held as their shift begins loses that day's pay
void Police::miss_shifts(const crime_moment& moment, const police_view& view)
{
	if (view.money == nullptr) return;
	for (const detainee& one : m_held)
	{
		if (!misses_a_shift(m_people[one.person], one.person, moment, view)) continue;
		view.money->miss_a_day(one.person, moment.count / MINUTES_IN_DAY);
		on(moment.count).pay_lost += 1;
	}
}

//Whether an officer with nothing to do could take it up now
bool Police::can_be_worked(const police_case& one, const police_view& view) const
{
	if (one.officer != NOWHERE) return false;
	if (one.stage == case_stage::TO_ARREST)
	{
		size_t suspect = (size_t)one.record.suspect;
		return can_be_arrested(suspect, view) && station_for(suspect, view);
	}
	return one.stage == case_stage::NEW || one.stage == case_stage::SCREENED;
}

//Screening is the oldest case that nobody has looked at. Casework, arrests among it, is the offences that come first, then
//those with a name, then the oldest. Screening goes first unless casework is kept time and is owed some of it. Only a job
//chosen while both kinds wait counts towards that, so time that one kind could not use is not owed back to it.
int Police::choose(officer& who, const police_view& view) const
{
	int screening = NOWHERE, casework = NOWHERE;
	auto rank = [&](const police_case& one)
	{
		return (m_plan.first[(size_t)one.record.what] ? 2 : 0) + (one.record.suspect >= 0 ? 1 : 0);
	};
	for (size_t i : m_open) //which is in the order they were reported
	{
		const police_case& one = m_cases[i];
		if (!can_be_worked(one, view)) continue;
		if (one.stage == case_stage::NEW)
		{
			if (screening == NOWHERE) screening = (int)i;
		}
		else if (casework == NOWHERE || rank(one) > rank(m_cases[(size_t)casework])) casework = (int)i;
	}
	who.counted = screening != NOWHERE && casework != NOWHERE;
	if (screening == NOWHERE) return casework;
	if (casework == NOWHERE) return screening;
	return m_settings.casework_time > 0 && who.owed >= -ROUNDING ? casework : screening;
}

void Police::free_the_officer(police_case& one)
{
	for (officer& who : m_officers)
	{
		if (one.officer == (int)who.person) who.on_case = NOWHERE;
	}
	one.officer = NOWHERE;
}

void Police::close(size_t which, case_end end, uint32_t count)
{
	police_case& one = m_cases[which];
	free_the_officer(one);
	one.stage = case_stage::CLOSED;
	one.end = end;
	one.ended = count;
	std::erase(m_open, which);
	police_day& today = on(count);
	today.open = (uint32_t)m_open.size();
	uint32_t* const tallies[] = { nullptr, &today.nothing_to_go_on, &today.withdrawn, &today.not_identified, &today.not_caught,
		&today.suspect_died, &today.out_of_time, &today.no_action, &today.fined, &today.prison };
	(*tallies[(size_t)end])++;
}

void Police::a_minute_of(officer& who, uint32_t count, const Crime& crime)
{
	size_t which = (size_t)who.on_case;
	police_case& one = m_cases[which];
	size_t record = one.record.number - 1;
	//the victim is asked as the casework begins
	if (one.stage == case_stage::SCREENED && one.done == 0 && crime.withdraws(record))
	{
		close(which, case_end::WITHDRAWN, count);
		return;
	}
	if (who.counted) who.owed += m_settings.casework_time - (one.stage == case_stage::NEW ? 0 : 1);
	one.done += m_plan.level;
	one.touched = count;
	one.minutes += 1;
	//seeing to an arrest, which changes nothing about the case
	if (one.stage == case_stage::HELD)
	{
		if (one.done >= m_settings.arrest_minutes - ROUNDING) free_the_officer(one);
		return;
	}
	auto found = [&]()
	{
		std::optional<uint32_t> suspect = crime.identify(record);
		if (suspect) one.record.suspect = (int)*suspect;
		return suspect.has_value();
	};
	auto next = [&](case_stage stage)
	{
		free_the_officer(one);
		one.stage = stage;
		one.done = 0;
	};
	if (one.stage == case_stage::NEW && one.done >= m_settings.screen_minutes - ROUNDING)
	{
		if (one.record.description || one.record.suspect >= 0 || found()) next(case_stage::SCREENED);
		else close(which, case_end::NOTHING_TO_GO_ON, count);
	}
	else if (one.stage == case_stage::SCREENED && one.done >= m_settings.case_minutes - ROUNDING)
	{
		if (one.record.suspect >= 0 || found()) next(case_stage::TO_ARREST);
		else close(which, case_end::NOT_IDENTIFIED, count);
	}
}

//Never queued: if nobody is free this minute, it goes unseen
void Police::catch_breaches(const crime_moment& moment, const Crime& crime, const police_view& view)
{
	if (!m_plan.rule_fines || !m_settings.breaches || view.governance == nullptr) return;
	uint32_t day = moment.count / MINUTES_IN_DAY;
	for (const crime_news& news : crime.news())
	{
		if (!news.committed) continue;
		const true_offence& offence = crime.all()[news.listed];
		if (offence.what != offence::RULE_BREAKING || offence.rule < 0) continue;
		Agent& agent = *view.agents[offence.offender];
		int house = m_people[offence.offender].house; //a place number, as Police has it
		if (house != NOWHERE && agent.get_inside() == house) continue;
		auto free = std::find_if(m_officers.begin(), m_officers.end(), [&](const officer& one)
		{
			return one.on_case == NOWHERE && moment.count >= one.busy_until && on_duty(one, moment, view);
		});
		if (free == m_officers.end()) continue;
		if (keyed::luck(m_seed, offence.offender, day, (uint32_t)keyed::purpose::BREACH_NOTICED) >= m_settings.rule_noticed) continue;
		free->busy_until = moment.count + (uint32_t)std::llround(m_settings.rule_minutes); //by the clock, whatever the level
		on(moment.count).rules_noticed++;
		if (keyed::luck(m_seed, offence.offender, day, (uint32_t)keyed::purpose::BREACH_FINED) >= m_settings.rule_fined) continue; //a warning
		on(moment.count).rules_fined++;
		if (view.money != nullptr) view.money->take(offence.offender, m_settings.rule_fine);
		if (view.approval != nullptr) view.approval->nudge(offence.offender, approval_part::FAIRNESS, -m_settings.rule_fairness);
		view.governance->made_to_keep(agent, view.places);
	}
}

void Police::work(const crime_moment& moment, const Crime& crime, const police_view& view)
{
	take_on(moment.count, crime);
	miss_shifts(moment, view);
	police_day& today = on(moment.count);

	//once an hour, whatever has been left too long, or can come to nothing
	if (moment.count % 60 == 0)
	{
		std::vector<size_t> open = m_open;
		for (size_t i : open)
		{
			const police_case& one = m_cases[i];
			if (one.stage == case_stage::HELD) continue;
			if (one.record.suspect >= 0 && dead(*view.agents[(size_t)one.record.suspect]))
			{
				close(i, case_end::SUSPECT_DIED, moment.count);
			}
			else if (one.officer == NOWHERE && (double)moment.count - one.touched >= m_settings.case_days * MINUTES_IN_DAY)
			{
				close(i, one.stage == case_stage::TO_ARREST ? case_end::NOT_CAUGHT : case_end::OUT_OF_TIME, moment.count);
			}
		}
	}

	//officers choose in turn, and each works the minute out before the next chooses
	bool anyone_on = false, anyone_free = false;
	std::vector<officer*> working;
	for (officer& who : m_officers)
	{
		if (!on_duty(who, moment, view))
		{
			//the case keeps what has been done on it, for whoever takes it next
			if (who.on_case != NOWHERE) free_the_officer(m_cases[(size_t)who.on_case]);
			continue;
		}
		anyone_on = true;
		today.officer_hours += 1.0 / 60;
		if (who.on_case == NOWHERE && moment.count >= who.busy_until)
		{
			int which = m_plan.level > 0 ? choose(who, view) : NOWHERE; //with no duty time for crime, none is taken up
			if (which != NOWHERE)
			{
				who.on_case = which;
				police_case& taken = m_cases[(size_t)which];
				taken.officer = (int)who.person;
				if (taken.stage == case_stage::TO_ARREST)
				{
					arrest((size_t)taken.record.suspect, moment.count, view);
					taken.stage = case_stage::HELD;
					taken.done = 0;
					taken.arrested = (int)moment.count;
					today.arrests++;
				}
			}
			else anyone_free = true;
		}
		if (who.on_case != NOWHERE || moment.count < who.busy_until)
		{
			today.hours_working += 1.0 / 60;
			if (who.on_case != NOWHERE) working.push_back(&who);
		}
	}
	bool waiting = std::any_of(m_open.begin(), m_open.end(), [&](size_t i) { return can_be_worked(m_cases[i], view); });
	if (waiting)
	{
		today.days_waiting = 1;
		if (anyone_on && !anyone_free)
		{
			today.minutes_bound++;
			m_ever_bound = true;
		}
	}
	for (officer* who : working) a_minute_of(*who, moment.count, crime);
	count_those_held(moment, view); //with this minute's arrests among them
}
