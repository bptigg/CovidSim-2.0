#include "Crime.h"

#include <algorithm>
#include <cmath>

#include "Keyed.h"

namespace
{
	const uint32_t MINUTES_IN_DAY = 1440;
	const uint32_t ADULT = 18;

	double luck(uint32_t seed, uint32_t person, uint32_t day, keyed::purpose why) { return keyed::luck(seed, person, day, (uint32_t)why); }

	bool dead(const Agent& agent) { return agent.get_infection_state() == Agent::infection_state::DEAD; }

	bool a_school(building_type type)
	{
		using B = building_type;
		return type == B::NURSERY || type == B::PRIMARY_SCHOOL || type == B::SECONDARY_SCHOOL || type == B::COLLEGE || type == B::UNIVERSITY;
	}

	// Stations and vehicles have a type that means nothing, so it is not asked of them.
	bool a_shop(const Places::building& place)
	{
		using B = building_type;
		return !place.station && !place.vehicle && (place.type == B::SHOP || place.type == B::SUPERMARKET || place.type == B::SHOPPING_CENTRE);
	}
	bool no_gathering_there(const Places::building& place)
	{
		using B = building_type;
		if (place.station || place.vehicle) return false;
		return place.type == B::HOUSE || place.type == B::GENERIC_WORK || place.type == B::HOSPITAL || place.type == B::PRISON
			|| a_school(place.type);
	}
	bool parked_and_empty(const Cars::car& one, const Places& places) { return !one.gone && !one.moving && places.at(one.place).inside.empty(); }
}

std::optional<intention> crime_today(const double (&baseline)[crime_settings::DRAWN], const double (&pressed)[crime_settings::DRAWN],
	uint32_t seed, uint32_t person, uint32_t day)
{
	double left = luck(seed, person, day, keyed::purpose::CRIME);
	for (const auto* chances : { &baseline, &pressed })
	{
		for (size_t what = 0; what < crime_settings::DRAWN; what++)
		{
			double chance = (*chances)[what];
			if (left < chance)
			{
				uint32_t minute = (uint32_t)(luck(seed, person, day, keyed::purpose::CRIME_MINUTE) * 1440);
				return intention{ (offence)what, chances == &pressed, minute };
			}
			left -= chance;
		}
	}
	return std::nullopt;
}

std::optional<choice> rule_to_break(uint32_t seed, uint32_t person, uint32_t day, uint8_t in_force, uint8_t keeps, uint8_t afraid)
{
	uint8_t could = (uint8_t)(in_force & keeps & ~afraid);
	//whoever still stays at home mixes with nobody, so breaking the ban on mixing alone would be no breach at all
	if ((in_force & keeps) >> (int)choice::STAY_AT_HOME & 1) could &= (uint8_t)~(1 << (int)choice::NO_MIXING);
	std::vector<choice> left;
	for (choice what : { choice::MASKS, choice::NO_MIXING, choice::STAY_AT_HOME }) if (could >> (int)what & 1) left.push_back(what);
	if (left.empty()) return std::nullopt;
	return left[(size_t)(luck(seed, person, day, keyed::purpose::RULE_TO_BREAK) * left.size())];
}

std::optional<crime_target> choose_target(const std::vector<crime_target>& there, uint32_t mine, uint32_t day)
{
	const crime_target* best = nullptr;
	double soonest = 0;
	for (const crime_target& one : there)
	{
		if (one.pull <= 0) continue;
		double wait = -std::log(1 - luck(mine, one.id, day, keyed::purpose::CRIME_TARGET)) / one.pull;
		if (best == nullptr || wait < soonest || (wait == soonest && one.id < best->id)) { best = &one; soonest = wait; }
	}
	if (best == nullptr) return std::nullopt;
	return *best;
}

bool goes_ahead(uint32_t seed, uint32_t offender, uint32_t day, double go)
{
	return luck(seed, offender, day, keyed::purpose::CRIME_GO_AHEAD) < go;
}

double put_off_by(double many, double half) { return half <= 0 ? 1 : 1 / (1 + many / half); }

crime_stage how_far(bool discovered, uint32_t seed, uint32_t offender, uint32_t day, double reports, double writes_down, bool anyone_to_tell)
{
	if (!discovered) return crime_stage::HIDDEN;
	if (luck(seed, offender, day, keyed::purpose::CRIME_REPORT) >= reports) return crime_stage::DISCOVERED;
	if (!anyone_to_tell) return crime_stage::DISCOVERED;
	return luck(seed, offender, day, keyed::purpose::CRIME_RECORD) < writes_down ? crime_stage::RECORDED : crime_stage::REPORTED;
}

crime_traits traits_of(uint32_t seed, uint32_t person, double uneven)
{
	crime_traits traits;
	traits.baseline = (1 - uneven) * std::pow(1 - luck(seed, person, 0, keyed::purpose::CRIME_BASELINE), -uneven);
	double willing = luck(seed, person, 0, keyed::purpose::CRIME_WILLING);
	traits.willingness = willing * willing * willing;
	traits.minds_approval = luck(seed, person, 0, keyed::purpose::CRIME_MINDS_APPROVAL);
	traits.minds_hardship = luck(seed, person, 0, keyed::purpose::CRIME_MINDS_HARDSHIP);
	return traits;
}


void chances_today(const crime_settings& crime, const crime_traits& traits, double approval, double hardship,
	const std::array<bool, crime_settings::DRAWN>& seen_friend, double (&baseline)[crime_settings::DRAWN], double (&pressed)[crime_settings::DRAWN])
{
	double unhappy = crime.by_approval * traits.minds_approval * std::max(0.0, 0.5 - approval) / 0.5;
	double short_of_money = crime.by_hardship * traits.minds_hardship * std::min(1.0, hardship / crime.hardship_at);
	for (size_t i = 0; i < crime_settings::DRAWN; i++)
	{
		double push = 0;
		switch ((offence)i)
		{
		case offence::BURGLARY: case offence::SHOPLIFTING: case offence::THEFT: case offence::CAR_THEFT:
			push = short_of_money;
			break;
		case offence::RULE_BREAKING: case offence::DISORDER:
			push = unhappy + (seen_friend[i] ? crime.by_friends : 0);
			break;
		case offence::DAMAGE:
			push = unhappy;
			break;
		default:
			break; //nothing pushes anyone to assault
		}
		baseline[i] = crime.rates[i] * traits.baseline;
		pressed[i] = crime.rates[i] * traits.willingness * push;
	}
}

police_record record_of(const true_offence& offence, uint32_t number)
{
	police_record record;
	record.number = number;
	record.reported = (uint32_t)offence.reported;
	record.what = offence.what;
	record.arson = offence.arson;
	record.place = offence.place;
	record.x = offence.x;
	record.y = offence.y;
	record.victim = offence.victim;
	record.description = offence.victim_saw || offence.known || offence.stranger_saw;
	if (offence.known) record.suspect = (int)offence.offender;
	record.injury = offence.hurt > 0;
	return record;
}

Crime::Crime(const scenario& town, const Places& places, const population_plan& population, unsigned int seed)
	: m_settings(town.crime), m_seed(seed), m_metres_per_square(town.metres_per_square), m_people(population.people.size()),
	m_homes(population.houses), m_living_in(places.count()), m_burgled(places.count(), -1)
{
	for (size_t i = 0; i < m_people.size(); i++)
	{
		suspect_to_be& who = m_people[i];
		who.saw_a_friend.fill(-1);
		int house = population.people[i].house; //a place in the list of houses, not a place number
		if (house != NOWHERE)
		{
			who.house = (int)population.houses[(size_t)house];
			m_living_in[(size_t)who.house].push_back((uint32_t)i);
		}
		who.adult = population.people[i].age >= ADULT;
		if (who.adult) who.traits = traits_of(m_seed, (uint32_t)i, m_settings.uneven);
	}
	for (const scenario_building& building : town.buildings) m_has_station = m_has_station || building.type == building_type::POLICE;
}

double Crime::police_luck(const police_record& record, keyed::purpose why) const
{
	return luck(keyed::pair(m_seed, (uint32_t)(record.place + 1)), (uint32_t)(record.victim + 1), record.reported, why);
}

bool Crime::withdraws(size_t record) const
{
	const police_record& one = m_records[record];
	const true_offence& offence = m_all[m_listed_of[record]];
	if (one.arson || (offence.victim == NOWHERE && offence.household == NOWHERE)) return false; //there is nobody to drop it
	double chance = one.what == offence::ASSAULT ? m_settings.withdraw_assault : m_settings.withdraw;
	if (offence.known) chance = std::min(1.0, chance * m_settings.withdraw_known);
	return police_luck(one, keyed::purpose::CASE_WITHDRAWN) < chance;
}

std::optional<uint32_t> Crime::identify(size_t record) const
{
	const police_record& one = m_records[record];
	double chance = one.description ? m_settings.found_stranger : m_settings.found_unseen;
	if (police_luck(one, keyed::purpose::CRIME_IDENTIFIED) >= chance) return std::nullopt;
	return m_all[m_listed_of[record]].offender;
}

crime_day& Crime::on(uint32_t minute_count)
{
	size_t day = minute_count / MINUTES_IN_DAY;
	if (day >= m_days.size()) m_days.resize(day + 1);
	return m_days[day];
}

uint32_t Crime::recorded_in_week_ending(int day, offence what) const
{
	uint32_t many = 0;
	for (int d = std::max(0, day - 6); d <= day && d < (int)m_days.size(); d++) many += m_days[(size_t)d].recorded[(size_t)what];
	return many;
}

bool Crime::awake(const Agent& agent, int of_day) const
{
	if (dead(agent)) return false;
	uint32_t number = agent.number();
	bool at_home = number < m_people.size() && agent.get_inside() != NOWHERE && agent.get_inside() == m_people[number].house;
	return !(at_home && between_times(of_day, (uint32_t)m_settings.sleeps_from, (uint32_t)m_settings.sleeps_until));
}

bool Crime::may_offend(size_t person, const crime_moment& moment, const crime_view& view) const
{
	//Those added later are numbered past the end of the people there were
	if (person >= m_people.size() || !m_people[person].adult) return false;
	const Agent& agent = *view.agents[person];
	if (view.behaviour.held((size_t)person)) return false;
	if (!awake(agent, moment.of_day) || agent.working_here() || agent.in_a_bed() || agent.hurt()) return false;
	if (agent.needs_care() && agent.ready_for_care()) return false;
	return agent.get_inside() == NOWHERE || !view.places.at((size_t)agent.get_inside()).car;
}

std::pair<uint32_t, uint32_t> Crime::where(const Agent& agent, const Places& places) const
{
	//Whoever is carried along keeps the square they got on at, so go by the place they are in
	if (agent.get_inside() == NOWHERE) return agent.get_location();
	const Places::building& place = places.at((size_t)agent.get_inside());
	return { place.x, place.y };
}

double Crime::metres(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2) const
{
	return std::hypot((double)x1 - x2, (double)y1 - y2) * m_metres_per_square;
}

//Living people of any age out of doors on a square
std::vector<uint32_t> Crime::outdoors_on(uint32_t x, uint32_t y, const crime_view& view) const
{
	std::vector<uint32_t> found;
	for (const agent_body* body = view.world.pass_grid(x, y).first; body != nullptr; body = body->next_on_square)
	{
		const Agent& agent = *body->agent;
		if (agent.number() < m_people.size() && agent.get_inside() == NOWHERE && !dead(agent)) found.push_back(agent.number());
	}
	return found;
}

//Whoever is with someone: in the same place, or near them out of doors. Living people of any age, asleep or not.
std::vector<uint32_t> Crime::company(uint32_t person, const crime_moment& moment, const crime_view& view) const
{
	const Agent& agent = *view.agents[person];
	std::vector<uint32_t> found;
	if (agent.get_inside() != NOWHERE)
	{
		for (const Agent* other : view.places.at((size_t)agent.get_inside()).inside)
		{
			if (other->number() < m_people.size() && other->number() != person && !dead(*other)) found.push_back(other->number());
		}
		return found;
	}
	double share = 3.14159265358979 * m_settings.near * m_settings.near / ((double)m_metres_per_square * m_metres_per_square);
	auto [x, y] = agent.get_location();
	for (uint32_t other : outdoors_on(x, y, view))
	{
		if (other != person && luck(keyed::pair(m_seed, person), other, moment.count, keyed::purpose::CRIME_NEAR) < std::min(1.0, share)) found.push_back(other);
	}
	return found;
}

//Grown-ups who might see what is done at a square: those out on it, and those awake at home there
std::vector<uint32_t> Crime::about(uint32_t x, uint32_t y, uint32_t offender, const crime_moment& moment, const crime_view& view) const
{
	std::vector<uint32_t> found;
	auto add = [&](uint32_t other) { if (other != offender && m_people[other].adult) found.push_back(other); };
	for (uint32_t other : outdoors_on(x, y, view)) add(other);
	for (size_t home : m_homes)
	{
		if (view.places.at(home).x != x || view.places.at(home).y != y) continue;
		for (const Agent* other : view.places.at(home).inside)
		{
			if (other->number() < m_people.size() && m_people[other->number()].house == (int)home && awake(*other, moment.of_day)) add(other->number());
		}
	}
	return found;
}

//Who is hurt by what has just been done. Only grown-ups who are alive ever are.
std::vector<uint32_t> Crime::whom_it_hurts(const true_offence& offence, const crime_moment& moment, const crime_view& view) const
{
	uint32_t day = moment.count / MINUTES_IN_DAY, me = keyed::pair(m_seed, offence.offender);
	auto grown_up = [&](const Agent& agent)
	{
		return agent.number() < m_people.size() && agent.number() != offence.offender && m_people[agent.number()].adult && !dead(agent);
	};
	std::vector<uint32_t> hurt;
	if (offence.what == offence::ASSAULT)
	{
		if (luck(me, (uint32_t)offence.victim, day, keyed::purpose::CRIME_HARM) < m_settings.injury) hurt.push_back((uint32_t)offence.victim);
	}
	else if (offence.what == offence::BURGLARY)
	{
		std::vector<uint32_t> up;
		for (const Agent* other : view.places.at((size_t)offence.place).inside)
		{
			if (grown_up(*other) && awake(*other, moment.of_day)) up.push_back(other->number());
		}
		uint32_t home = (uint32_t)offence.place;
		if (!up.empty() && luck(me, home, day, keyed::purpose::CRIME_VIOLENCE) < m_settings.violence)
		{
			std::sort(up.begin(), up.end()); //so that the order they came in does not matter
			hurt.push_back(up[(size_t)(luck(me, home, day, keyed::purpose::CRIME_STRUCK) * up.size())]);
		}
	}
	else if (offence.what == offence::DAMAGE && offence.arson)
	{
		for (const Agent* other : view.places.at((size_t)offence.place).inside)
		{
			if (grown_up(*other) && luck(me, other->number(), day, keyed::purpose::CRIME_HARM) < m_settings.hurt_by_fire) hurt.push_back(other->number());
		}
		std::sort(hurt.begin(), hurt.end());
	}
	return hurt;
}

//Which of those present see it, and whether any of them know who did it
void Crime::see(true_offence& offence, const std::vector<uint32_t>& present, bool in_the_home, const crime_moment& moment, const crime_view& view)
{
	uint32_t day = moment.count / MINUTES_IN_DAY;
	for (uint32_t witness : present)
	{
		suspect_to_be& who = m_people[witness];
		if (!who.adult || !awake(*view.agents[witness], moment.of_day)) continue;
		offence.about++;
		bool victim = offence.victim == (int)witness;
		bool resident = in_the_home && view.agents[witness]->get_inside() == offence.household;
		bool always = resident || (victim && offence.what == offence::ASSAULT);
		double chance = victim ? m_settings.victim_sees : m_settings.other_sees;
		if (!always && luck(keyed::pair(m_seed, offence.offender), witness, day, keyed::purpose::CRIME_SEEN) >= chance) continue;

		if (victim || (resident && who.house == offence.household)) offence.victim_saw = true;
		const std::vector<uint32_t>& friends = view.behaviour.friends_of(witness);
		bool a_friend = std::find(friends.begin(), friends.end(), offence.offender) != friends.end()
			&& !view.behaviour.fallen_out(witness, offence.offender);
		int house = m_people[offence.offender].house;
		if (a_friend || (house != NOWHERE && who.house == house)) offence.known = true;
		else offence.stranger_saw = true;
		if (a_friend && !m_pretending) who.saw_a_friend[(size_t)offence.what] = (int)day;
	}
}

//Whether someone who would know has now come to see it
bool Crime::found_out(const unfound& one, const crime_moment& moment, const crime_view& view) const
{
	const true_offence& offence = one.what;
	auto adult_and_awake = [&](uint32_t person) { return m_people[person].adult && awake(*view.agents[person], moment.of_day); };
	auto at_home = [&](size_t home)
	{
		for (uint32_t person : m_living_in[home])
		{
			if (adult_and_awake(person) && view.agents[person]->get_inside() == (int)home) return true;
		}
		return false;
	};
	bool of_a_car = offence.what == offence::CAR_THEFT || (offence.what == offence::DAMAGE && view.places.at((size_t)offence.place).car);
	if (offence.what == offence::THEFT || offence.what == offence::ASSAULT) return awake(*view.agents[(size_t)offence.victim], moment.of_day);
	if (offence.household == NOWHERE)
	{
		//a burnt place has no staff in to come upon it, but it is seen when it would have opened
		const Places::building& place = view.places.at((size_t)offence.place);
		return place.staff_inside > 0 || (place.damaged && view.places.within_hours((size_t)offence.place, moment.of_day, moment.today));
	}
	if (of_a_car)
	{
		for (uint32_t person : m_living_in[(size_t)offence.household])
		{
			if (!adult_and_awake(person)) continue;
			auto [x, y] = where(*view.agents[person], view.places);
			if (x == offence.x && y == offence.y) return true;
			if (one.in_own_space && view.agents[person]->get_inside() == offence.household) return true;
		}
		return false;
	}
	return at_home((size_t)offence.household);
}

//If nobody saw it, whether there is anyone who could come upon it later
bool Crime::can_ever_be_found(const unfound& one, const crime_view& view) const
{
	const true_offence& offence = one.what;
	switch (offence.what)
	{
	case offence::THEFT: case offence::ASSAULT: case offence::BURGLARY: case offence::CAR_THEFT:
		return true;
	case offence::DAMAGE:
	{
		if (offence.household != NOWHERE) return !m_living_in[(size_t)offence.household].empty();
		const Places::building& place = view.places.at((size_t)offence.place);
		if (!place.station && open_to_the_sky(place.type)) return false;
		return place.staff_needed > 0;
	}
	default:
		return false;
	}
}

//With police on, less is reported by those who think little of the government: by the victim, or else the grown-ups of
//the household that lost by it, or else the town's. The same draw decides it, so this only ever takes reports away.
double Crime::how_ready_to_report(const true_offence& offence, const crime_moment& moment, const crime_view& view)
{
	if (!m_settings.police || m_settings.reports_by_approval <= 0 || view.approval == nullptr) return 1;
	double sum = 0;
	size_t many = 0;
	auto add = [&](uint32_t person)
	{
		if (!m_people[person].adult || dead(*view.agents[person])) return;
		sum += view.approval->of(person);
		many++;
	};
	if (offence.victim != NOWHERE) add((uint32_t)offence.victim);
	if (many == 0 && offence.household != NOWHERE) for (uint32_t person : m_living_in[(size_t)offence.household]) add(person);
	double mood = 0;
	if (many > 0) mood = sum / (double)many;
	else
	{
		int day = (int)(moment.count / MINUTES_IN_DAY);
		if (day != m_town_mood_day)
		{
			for (uint32_t person = 0; person < (uint32_t)m_people.size(); person++) add(person);
			m_town_mood = many > 0 ? sum / (double)many : 0.5;
			m_town_mood_day = day;
		}
		mood = m_town_mood;
	}
	return 1 - m_settings.reports_by_approval * std::max(0.0, 0.5 - mood) / 0.5;
}

//Reporting and recording are settled the moment it is found out, on the luck of the day it was done
void Crime::discovered(unfound& one, const crime_moment& moment, const crime_view& view)
{
	true_offence& offence = one.what;
	offence.discovered = (int)moment.count;
	if (!m_pretending) m_news.push_back({ one.where_listed, false, true, {} });
	double reports = offence.arson ? m_settings.reports_arson : m_settings.reports[(size_t)offence.what];
	double writes_down = m_settings.writes_down[(size_t)offence.what];
	reports *= how_ready_to_report(offence, moment, view);
	size_t o = (size_t)offence.what;
	if (m_pretending)
	{
		m_expected.discovered[o] += one.weight;
		if (!anyone_to_tell(view.governance)) return;
		m_expected.reported[o] += one.weight * reports;
		m_expected.recorded[o] += one.weight * reports * writes_down;
		return;
	}
	crime_day& today = on(moment.count);
	today.discovered[o]++;
	crime_stage got_to = how_far(true, m_seed, offence.offender, offence.minute / MINUTES_IN_DAY, reports, writes_down, anyone_to_tell(view.governance));
	if (got_to >= crime_stage::REPORTED)
	{
		offence.reported = (int)moment.count;
		today.reported[o]++;
	}
	if (got_to >= crime_stage::RECORDED)
	{
		offence.recorded = (int)moment.count;
		today.recorded[o]++;
		m_records.push_back(record_of(offence, (uint32_t)m_records.size() + 1));
		m_listed_of.push_back(one.where_listed);
	}
	m_all[one.where_listed] = offence;
}

//Something has been done: whether it is found out now, may be later, or never will be
void Crime::follow_up(unfound one, const crime_moment& moment, const crime_view& view, bool seen)
{
	true_offence& offence = one.what;
	bool for_someone = offence.what == offence::THEFT || offence.what == offence::ASSAULT || offence.what == offence::BURGLARY
		|| offence.what == offence::CAR_THEFT || offence.what == offence::DAMAGE;
	if (seen || (for_someone && can_ever_be_found(one, view) && found_out(one, moment, view)))
	{
		discovered(one, moment, view);
	}
	else if (can_ever_be_found(one, view))
	{
		m_unfound.push_back(one);
	}
	else
	{
		offence.never_found = true;
		if (!m_pretending) m_all[one.where_listed] = offence;
	}
}

std::optional<true_offence> Crime::attempt(size_t person, offence what, const crime_moment& moment, const crime_view& view)
{
	if (!may_offend(person, moment, view)) return std::nullopt;
	const Agent& agent = *view.agents[person];
	const suspect_to_be& who = m_people[person];
	int inside = agent.get_inside();
	auto [x, y] = where(agent, view.places);
	uint32_t day = moment.count / MINUTES_IN_DAY;
	uint32_t me = (uint32_t)person;

	unfound one;
	true_offence& offence = one.what;
	offence.what = what;
	offence.minute = moment.count;
	offence.offender = me;
	offence.x = x;
	offence.y = y;
	offence.place = inside;

	std::vector<uint32_t> present; //who might see it
	std::vector<crime_target> there;
	auto within_reach = [&](uint32_t to_x, uint32_t to_y) { return metres(x, y, to_x, to_y) <= m_settings.reach; };
	auto put_off = [&](uint32_t at_x, uint32_t at_y) { return put_off_by((double)about(at_x, at_y, me, moment, view).size(), m_settings.about_halves); };
	//Chosen first, and only then whether to go ahead
	auto choose = [&]() -> std::optional<crime_target>
	{
		std::optional<crime_target> chosen = choose_target(there, keyed::pair(m_seed, me), day);
		if (!chosen) offence.result = came_to::NO_TARGET;
		return chosen;
	};
	auto go_ahead = [&](double go)
	{
		if (m_pretending) m_weight *= go; //counted by the chance, not drawn
		else if (!goes_ahead(m_seed, me, day, go)) offence.result = came_to::PUT_OFF;
	};
	auto at_place = [&](size_t place)
	{
		const Places::building& building = view.places.at(place);
		offence.place = (int)place;
		offence.x = building.x;
		offence.y = building.y;
	};
	const std::vector<Cars::car>& cars = view.cars.all();
	auto in_own_space = [&](const Cars::car& car) { return !car.left && offence.x == car.own_x && offence.y == car.own_y; };

	switch (what)
	{
	case offence::RULE_BREAKING:
	{
		if (view.governance == nullptr) return std::nullopt;
		const std::pair<choice, measure> rules[] = { { choice::MASKS, measure::MASKS }, { choice::NO_MIXING, measure::NO_MIXING },
			{ choice::STAY_AT_HOME, measure::STAY_AT_HOME } };
		uint8_t in_force = 0, keeps = 0, afraid = 0;
		for (auto [kept, ordered] : rules)
		{
			uint8_t bit = (uint8_t)(1 << (int)kept);
			if (view.governance->in_force().has(ordered)) in_force |= bit;
			if (view.governance->keeps_to(person, ordered)) keeps |= bit;
			if (view.approval != nullptr && (kept == choice::MASKS ? view.approval->masks_unasked(person) : view.approval->unasked(person, kept))) afraid |= bit;
		}
		if (in_force == 0) return std::nullopt;
		std::optional<choice> rule = rule_to_break(m_seed, me, day, in_force, keeps, afraid);
		if (rule) offence.rule = (int)*rule;
		else offence.result = came_to::NOT_FOLLOWING;
		present = company(me, moment, view);
		break;
	}
	case offence::BURGLARY:
	{
		if (inside != NOWHERE && inside == who.house) return std::nullopt;
		std::vector<int> friendly = { who.house, inside };
		for (uint32_t other : view.behaviour.friends_of(person))
		{
			if (other < m_people.size() && !view.behaviour.fallen_out(person, other)) friendly.push_back(m_people[other].house);
		}
		for (size_t home : m_homes)
		{
			const Places::building& house = view.places.at(home);
			if (!within_reach(house.x, house.y) || std::find(friendly.begin(), friendly.end(), (int)home) != friendly.end()) continue;
			bool lived_in = false;
			for (uint32_t other : m_living_in[home]) lived_in = lived_in || !dead(*view.agents[other]);
			if (!lived_in) continue;
			bool someone = false;
			for (const Agent* other : house.inside) someone = someone || !dead(*other);
			bool lately = m_settings.effects && m_burgled[home] >= 0 && (double)((int)day - m_burgled[home]) <= m_settings.again_for;
			there.push_back({ (uint32_t)home, lately ? 1 + m_settings.again : 1, someone ? m_settings.someone_in : 1 });
		}
		if (std::optional<crime_target> chosen = choose())
		{
			at_place(chosen->id);
			offence.household = (int)chosen->id;
			go_ahead(chosen->go);
			//whoever is in the home, and whoever is about outside it
			present = about(offence.x, offence.y, me, moment, view);
			for (const Agent* other : view.places.at(chosen->id).inside)
			{
				uint32_t number = other->number();
				if (number < m_people.size() && !dead(*other) && std::find(present.begin(), present.end(), number) == present.end()) present.push_back(number);
			}
		}
		break;
	}
	case offence::SHOPLIFTING:
	{
		if (inside == NOWHERE || !a_shop(view.places.at((size_t)inside))
			|| !view.places.serving((size_t)inside, moment.of_day, moment.today)) return std::nullopt;
		const Places::building& shop = view.places.at((size_t)inside);
		double customers = (double)(shop.inside.size() - shop.staff_inside);
		at_place((size_t)inside);
		go_ahead(put_off_by(shop.staff_inside / std::max(1.0, customers), m_settings.staff_halve));
		present = company(me, moment, view);
		break;
	}
	case offence::THEFT: case offence::ASSAULT:
	{
		present = company(me, moment, view);
		for (uint32_t other : present)
		{
			bool own_household = who.house != NOWHERE && m_people[other].house == who.house;
			if (m_people[other].adult && !(what == offence::THEFT && own_household)) there.push_back({ other });
		}
		if (there.empty()) return std::nullopt; //they wait for someone to be there
		if (std::optional<crime_target> chosen = choose())
		{
			offence.victim = (int)chosen->id;
			if (what == offence::THEFT) offence.household = m_people[chosen->id].house;
		}
		break;
	}
	case offence::CAR_THEFT:
	{
		if (inside != NOWHERE) return std::nullopt;
		for (const Cars::car& car : cars)
		{
			const Places::building& parked = view.places.at(car.place);
			if ((int)car.house == who.house || !parked_and_empty(car, view.places) || !within_reach(parked.x, parked.y)) continue;
			there.push_back({ (uint32_t)car.place, 1, put_off(parked.x, parked.y) });
		}
		if (std::optional<crime_target> chosen = choose())
		{
			at_place(chosen->id);
			for (const Cars::car& car : cars)
			{
				if (car.place != chosen->id) continue;
				offence.household = (int)car.house;
				one.in_own_space = in_own_space(car);
			}
			go_ahead(chosen->go);
			present = about(offence.x, offence.y, me, moment, view);
		}
		break;
	}
	case offence::DAMAGE:
	{
		if (inside != NOWHERE && inside == who.house) return std::nullopt;
		//the chance of going ahead is worked out for the chosen one only, being the same for all on a square
		for (size_t place = 0; place < view.places.count(); place++)
		{
			const Places::building& building = view.places.at(place);
			if (building.vehicle || building.is_a_prison() || (int)place == who.house || !within_reach(building.x, building.y)) continue;
			there.push_back({ (uint32_t)place });
		}
		for (const Cars::car& car : cars)
		{
			const Places::building& parked = view.places.at(car.place);
			if ((int)car.house == who.house || !parked_and_empty(car, view.places) || !within_reach(parked.x, parked.y)) continue;
			there.push_back({ (uint32_t)car.place });
		}
		if (std::optional<crime_target> chosen = choose())
		{
			at_place(chosen->id);
			const Places::building& target = view.places.at(chosen->id);
			if (target.is_a_home()) offence.household = (int)chosen->id;
			for (const Cars::car& car : cars)
			{
				if (car.place != chosen->id) continue;
				offence.household = (int)car.house;
				one.in_own_space = in_own_space(car);
			}
			offence.arson = luck(m_seed, me, day, keyed::purpose::CRIME_ARSON) < m_settings.arson;
			go_ahead(put_off(offence.x, offence.y));
			present = about(offence.x, offence.y, me, moment, view);
		}
		break;
	}
	case offence::DISORDER:
	{
		if (inside != NOWHERE && no_gathering_there(view.places.at((size_t)inside))) return std::nullopt;
		//out of doors, everyone on the square is together
		std::vector<uint32_t> others = inside != NOWHERE ? company(me, moment, view) : outdoors_on(x, y, view);
		size_t grown_ups = 1;
		for (uint32_t other : others)
		{
			if (other == me || !m_people[other].adult || view.agents[other]->working_here()) continue;
			grown_ups++;
		}
		if ((double)grown_ups < m_settings.gathering) return std::nullopt;
		for (uint32_t other : others) if (other != me) present.push_back(other);
		break;
	}
	default:
		return std::nullopt;
	}

	if (offence.result == came_to::DONE) see(offence, present, what == offence::BURGLARY, moment, view);

	if (m_pretending)
	{
		if (offence.result != came_to::DONE) return offence;
		one.weight = m_weight;
		m_expected.committed[(size_t)what] += one.weight;
	}
	else
	{
		crime_day& today = on(moment.count);
		today.tried[(size_t)what]++;
		one.where_listed = m_all.size();
		std::vector<uint32_t> hurt;
		if (offence.result == came_to::DONE && m_settings.effects) hurt = whom_it_hurts(offence, moment, view);
		offence.hurt = (uint32_t)hurt.size();
		m_all.push_back(offence);
		if (offence.result != came_to::DONE) return offence;
		today.committed[(size_t)what]++;
		if (what == offence::BURGLARY) m_burgled[(size_t)offence.place] = (int)day;
		m_news.push_back({ one.where_listed, true, false, std::move(hurt) });
	}

	bool seen = offence.victim_saw || offence.known || offence.stranger_saw;
	//staff may notice goods going, whether or not anyone saw them go
	if (what == offence::SHOPLIFTING && view.places.at((size_t)offence.place).staff_inside > 0
		&& luck(m_seed, me, day, keyed::purpose::CRIME_NOTICED) < m_settings.staff_notice) seen = true;
	size_t listed = one.where_listed;
	follow_up(one, moment, view, seen);
	return m_pretending ? offence : m_all[listed];
}

//At midnight whatever was not tried goes down as that, and each grown-up's mind is made up for the day
void Crime::start_the_day(const crime_moment& moment, const crime_view& view)
{
	uint32_t day = moment.count / MINUTES_IN_DAY;
	crime_day& today = on(moment.count);
	for (size_t i = 0; i < m_people.size(); i++)
	{
		suspect_to_be& who = m_people[i];
		if (who.means_to)
		{
			true_offence missed;
			missed.what = who.means_to->what;
			missed.result = came_to::NO_SETTING;
			missed.minute = moment.count - 1;
			missed.offender = (uint32_t)i;
			missed.pressed = who.means_to->pressed;
			m_all.push_back(missed);
			who.means_to.reset();
		}
		who.still_to_try = 0;
		if (!who.adult || dead(*view.agents[i])) continue;

		std::array<bool, DRAWN> seen_friend{};
		for (size_t o = 0; o < DRAWN; o++) seen_friend[o] = who.saw_a_friend[o] >= 0 && (int)day - who.saw_a_friend[o] <= m_settings.friends_for;
		double baseline[DRAWN], pressed[DRAWN];
		chances_today(m_settings, who.traits, view.approval != nullptr ? view.approval->of(i) : 0.5,
			view.money != nullptr ? view.money->hardship(i) : 0, seen_friend, baseline, pressed);

		for (double& push : pressed) push *= m_deterrence;

		if (m_pretending)
		{
			for (size_t o = 0; o < DRAWN; o++)
			{
				who.chance[o] = baseline[o] + pressed[o];
				if (who.chance[o] > 0) who.still_to_try |= (uint8_t)(1 << o);
			}
			who.tries_from = (uint32_t)(luck(m_seed, (uint32_t)i, day, keyed::purpose::CRIME_MINUTE) * MINUTES_IN_DAY);
			continue;
		}
		for (size_t o = 0; o < DRAWN; o++)
		{
			today.usual[o] += baseline[o];
			today.pushed[o] += pressed[o];
		}
		who.means_to = crime_today(baseline, pressed, m_seed, (uint32_t)i, day);
	}
}

void Crime::pass_a_minute(const crime_moment& moment, const crime_view& view)
{
	m_news.clear();
	if (moment.count % MINUTES_IN_DAY == 0) start_the_day(moment, view);

	//what is already waiting to be found out, before anything new
	std::vector<unfound> waiting;
	waiting.swap(m_unfound);
	for (unfound& one : waiting)
	{
		if (found_out(one, moment, view)) discovered(one, moment, view);
		else m_unfound.push_back(one);
	}

	for (size_t i = 0; i < m_people.size(); i++)
	{
		suspect_to_be& who = m_people[i];
		if (who.means_to && (uint32_t)moment.of_day >= who.means_to->minute_of_day)
		{
			bool pressed = who.means_to->pressed;
			if (attempt(i, who.means_to->what, moment, view))
			{
				who.means_to.reset();
				m_all.back().pressed = pressed; //which attempt put there
			}
		}
		if (who.still_to_try != 0 && (uint32_t)moment.of_day >= who.tries_from)
		{
			for (size_t o = 0; o < DRAWN; o++)
			{
				if ((who.still_to_try >> o & 1) == 0) continue;
				m_weight = who.chance[o];
				if (attempt(i, (offence)o, moment, view)) who.still_to_try &= (uint8_t)~(1 << o);
			}
		}
	}
}
