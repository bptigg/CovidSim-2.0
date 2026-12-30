#include "Governance.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <sstream>

#include "Approval.h"
#include "Behaviour.h"

namespace
{
	using B = building_type;

	const uint32_t MINUTES_IN_DAY = 1440;

	//Assumptions, like every other figure to do with the government. The youngest were not asked to wear masks in
	//England, and the first vaccines were not licensed for children under twelve.
	const uint32_t MASK_AGE = 11;
	const uint32_t VACCINE_AGE = 12;

	const int DAYS_BETWEEN_POLLS = 7; //and as long again before the government has the answer
}

measure shut_by(building_type type)
{
	switch (type)
	{
	case B::PUB: case B::NIGHTCLUB: case B::CAFE: case B::RESTAURANT: case B::CINEMA: case B::THEATRE: case B::ARENA:
		return measure::SHUT_HOSPITALITY;
	case B::SHOP: case B::SHOPPING_CENTRE: case B::PLACE_OF_WORSHIP:
		return measure::SHUT_SHOPS;
	case B::NURSERY: case B::PRIMARY_SCHOOL: case B::SECONDARY_SCHOOL: case B::COLLEGE: case B::UNIVERSITY:
		return measure::SHUT_SCHOOLS;
	case B::GENERIC_WORK:
		return measure::WORK_FROM_HOME;
	default:
		return measure::COUNT;
	}
}

bool masks_worn_in(const Places::building& place)
{
	//these two have no type of their own, and say they are houses
	if (place.car) return false; //it was advice, not law, and people who share one mostly live together
	if (place.vehicle) return true;
	if (place.station) return true;
	switch (place.type)
	{
	case B::SHOP: case B::SUPERMARKET: case B::SHOPPING_CENTRE: case B::PLACE_OF_WORSHIP: case B::CINEMA: case B::THEATRE:
	case B::HOSPITAL: case B::SECONDARY_SCHOOL: case B::COLLEGE: case B::UNIVERSITY:
		return true;
	default:
		return false;
	}
}

bool allowed_while_staying_in(building_type type, bool been_out_today)
{
	if (been_out_today) return false; //once a day
	return type == B::SUPERMARKET || type == B::SHOP || type == B::PARK || type == B::NATURE_RESERVE;
}

bool old_enough_for_a_mask(uint32_t age) { return age >= MASK_AGE; }

std::vector<uint32_t> most_willing_first(const Behaviour& behaviour, size_t people)
{
	std::vector<uint32_t> line(people);
	std::iota(line.begin(), line.end(), 0);
	auto willing = [&behaviour](uint32_t person)
	{
		const person_traits& traits = behaviour.traits(person);
		return traits.caution + traits.conscientiousness;
	};
	std::stable_sort(line.begin(), line.end(), [&](uint32_t one, uint32_t other) { return willing(one) > willing(other); });
	return line;
}

Governance::Governance(const scenario& town, const Places& places, const population_plan& population, const Behaviour& behaviour,
	std::unique_ptr<Government> government, unsigned int seed)
	: m_settings(town.government), m_luck(seed ^ 0x60F0u), m_government(std::move(government)), m_people(population.people.size())
{
	//Those who do as they are told are the readiest to, down to the share of people the scenario says. The same people are
	//the first to accept a vaccine, unless what they think or fear counts (Approval).
	std::vector<uint32_t> by_willingness = most_willing_first(behaviour, m_people.size());
	size_t comply = (size_t)std::lround(m_settings.compliance * m_people.size());
	size_t accept = (size_t)std::lround(m_settings.vaccine_uptake * m_people.size());

	for (size_t rank = 0; rank < by_willingness.size(); rank++)
	{
		uint32_t i = by_willingness[rank];
		const person_plan& plan = population.people[i];
		subject& who = m_people[i];
		who.complies = rank < comply;
		who.old_enough_for_a_mask = ::old_enough_for_a_mask(plan.age);
		who.key_worker = m_luck.Chance(m_settings.key_workers);
		if (plan.staff && plan.daily_place != NOWHERE && places.at((size_t)plan.daily_place).type == B::HOSPITAL) m_hospital_staff++;
		//With approval everyone old enough is in line, and says yes or no when their turn comes
		if ((rank < accept || town.approval.on) && plan.age >= VACCINE_AGE) m_queue.push_back(i);
	}

	//Whoever nurses the sick is vaccinated first, and then everyone else from the oldest down
	auto on_the_wards = [&](uint32_t i)
	{
		const person_plan& plan = population.people[i];
		return plan.staff && plan.daily_place != NOWHERE && places.at((size_t)plan.daily_place).type == B::HOSPITAL;
	};
	std::stable_sort(m_queue.begin(), m_queue.end(), [&](uint32_t one, uint32_t other)
	{
		if (on_the_wards(one) != on_the_wards(other)) return on_the_wards(one);
		return population.people[one].age > population.people[other].age;
	});
	m_ppe_sets = m_settings.ppe_stock * m_hospital_staff;
	for (size_t i = 0; i < benefit_settings::COUNT; i++) m_benefit_paid[i] = town.budget.on && town.benefits.is_on((benefit)i);

	m_today.people = (uint32_t)m_people.size();
	for (const Places::building& place : places.all())
	{
		if (place.type == B::HOSPITAL && !place.station && !place.vehicle) m_today.hospital_beds += place.beds > 0 ? place.beds : place.capacity;
	}
}

void Governance::pass_a_minute(uint32_t minute_count, Places& places, const std::vector<std::shared_ptr<Agent>>& agents)
{
	bool new_day = minute_count % MINUTES_IN_DAY == 0;
	if (new_day)
	{
		orders before = m_orders;
		start_the_day((int)(minute_count / MINUTES_IN_DAY), places, agents);
		note_changes(minute_count, before);
	}

	//Orders, deliveries and vaccines all come at the start of a day. For the rest of it only those who have gone in or
	//out of somewhere can have anything to put on or take off, which in a big town is few of them.
	std::vector<Agent*>& moved = places.moved();
	bool anything_to_wear = m_orders.has(measure::MASKS) || m_orders.has(measure::HOSPITAL_PPE) || m_doses_given > 0
		|| (m_approval != nullptr && m_approval->anyone_masks_unasked());
	if (anything_to_wear || m_something_worn)
	{
		places.note_who_moves();
		if (new_day)
		{
			for (auto& agent : agents) dress(*agent, places);
		}
		else
		{
			//in the same order as everyone, for when there is not enough equipment to go round
			std::sort(moved.begin(), moved.end(), [](const Agent* one, const Agent* other) { return one->number() < other->number(); });
			moved.erase(std::unique(moved.begin(), moved.end()), moved.end());
			for (Agent* agent : moved) dress(*agent, places);
		}
		m_something_worn = anything_to_wear;
	}
	moved.clear();
}

void Governance::note_changes(uint32_t minute, const orders& before)
{
	const char* const MEASURES[] = { "masks", "hospital protective equipment", "hospitality shut", "no mixing", "shops shut", "schools shut",
		"work from home", "stay at home" };
	static_assert(std::size(MEASURES) == government_settings::MEASURES);
	auto state = [](bool on) { return on ? "on" : "off"; };
	if (before.level != m_orders.level) m_changes.push_back({ minute, "level", std::to_string(before.level), std::to_string(m_orders.level) });
	for (size_t i = 0; i < government_settings::MEASURES; i++)
	{
		if (before.in_force[i] != m_orders.in_force[i])
		{
			m_changes.push_back({ minute, MEASURES[i], state(before.in_force[i]), state(m_orders.in_force[i]) });
		}
	}
	bool vaccinating = m_orders.vaccinate && m_today.vaccine_ready;
	if (vaccinating != m_vaccinating) m_changes.push_back({ minute, "vaccination", state(m_vaccinating), state(vaccinating) });
	m_vaccinating = vaccinating;

	const char* const BENEFITS[] = { "low pay", "child", "lost job", "pension top-up" };
	static_assert(std::size(BENEFITS) == benefit_settings::COUNT);
	auto figure = [](double value) { std::ostringstream text; text << value; return text.str(); };
	for (size_t i = 0; i < benefit_settings::COUNT; i++)
	{
		if (!m_benefit_paid[i]) continue;
		const benefit_order &was = before.benefits[i], &now = m_orders.benefits[i];
		std::string name = std::string(BENEFITS[i]) + " benefit ";
		if (was.times != now.times) m_changes.push_back({ minute, name + "multiplier", figure(was.times), figure(now.times) });
		if (was.extra != now.extra) m_changes.push_back({ minute, name + "extra a day", figure(was.extra), figure(now.extra) });
	}
}

void Governance::start_the_day(int day, Places& places, const std::vector<std::shared_ptr<Agent>>& agents)
{
	take_stock(day, places, agents);
	m_orders = m_government->decide(m_today);

	for (size_t i = 0; i < places.count(); i++)
	{
		const Places::building& place = places.at(i);
		if (place.station || place.vehicle) continue;
		measure shuts = shut_by(place.type);
		places.order_shut(i, shuts != measure::COUNT && m_orders.has(shuts));
	}

	//Equipment is ordered when it is first declared to be needed. After that it keeps coming, needed or not, which is
	//how a government lays in a store between one wave and the next.
	if (m_orders.has(measure::HOSPITAL_PPE) && m_ppe_ordered_on < 0) m_ppe_ordered_on = day;
	if (m_ppe_ordered_on >= 0 && day >= m_ppe_ordered_on + (int)m_settings.ppe_arrives_after)
	{
		m_ppe_sets += m_settings.ppe_a_day * m_hospital_staff;
	}

	if (m_orders.vaccinate && m_today.vaccine_ready) vaccinate(day, agents);
	for (subject& who : m_people) who.immunised = who.dosed_on >= 0 && day >= who.dosed_on + (int)m_settings.vaccine_takes;
}

void Governance::vaccinate(int day, const std::vector<std::shared_ptr<Agent>>& agents)
{
	if (m_queue.empty()) return;
	m_doses += m_settings.vaccine_a_day * (double)m_people.size();
	const double NEARLY = 1e-9; //a day's doses may not add up to quite a whole number
	std::erase_if(m_queue, [&](uint32_t person)
	{
		Agent::infection_state health = agents[person]->get_infection_state();
		if (health == Agent::infection_state::DEAD) return true;
		if (health == Agent::infection_state::INFECTED) return false; //they keep their place until they are over it
		if (m_doses + NEARLY < 1) return false;
		if (m_approval != nullptr && !m_approval->follows(person, choice::VACCINE)) return true; //asked once, and that is their answer
		m_doses -= 1;
		m_doses_given++;
		m_people[person].dosed_on = day;
		return true;
	});
	m_doses = std::max(0.0, std::min(m_doses, 1.0)); //what is not used today is not saved up, beyond part of a dose
}

//Works out what stands between someone and the air where they are now: a mask, a set of equipment, a vaccine or nothing.
void Governance::dress(Agent& agent, const Places& places)
{
	bool masks = m_orders.has(measure::MASKS), equipment = m_orders.has(measure::HOSPITAL_PPE);
	if (agent.outsider()) return; //past the end of the town's people, and nothing here is asked of them
	subject& who = m_people[agent.number()];
	double out = 1, in = 1;
	bool on_the_ward = false;
	if (agent.get_inside() != NOWHERE)
	{
		const Places::building& place = places.at((size_t)agent.get_inside());
		on_the_ward = place.type == B::HOSPITAL && agent.working_here();
		//one set does one person for one shift, and is gone when they leave
		if (on_the_ward && equipment && !who.has_ppe && m_ppe_sets >= 1)
		{
			m_ppe_sets -= 1;
			who.has_ppe = true;
		}
		if (on_the_ward && equipment && who.has_ppe) out = in = 1 - m_settings.ppe_protects;
		else if (((masks && keeps_to(agent.number(), measure::MASKS)) || (m_approval != nullptr && m_approval->masks_unasked(agent.number())))
			&& who.old_enough_for_a_mask && !agent.in_a_bed() && masks_worn_in(place))
		{
			out = 1 - m_settings.mask_protects_others;
			in = 1 - m_settings.mask_protects_wearer;
		}
	}
	if (!on_the_ward) who.has_ppe = false;
	if (who.immunised) in *= 1 - m_settings.vaccine_against_catching;
	agent.set_protection(out, in, who.immunised ? 1 - m_settings.vaccine_against_illness : 1);
}

//What the government is told, before it has done anything about it. The beds and the deaths are plain to see; the cases are only the ones that testing
//finds, and are heard of some days after they began.
void Governance::take_stock(int day, const Places& places, const std::vector<std::shared_ptr<Agent>>& agents)
{
	m_reports.resize((size_t)day + m_settings.reports_take + 1);
	m_today.day = day;
	m_today.ppe_in_store = m_hospital_staff == 0 ? 0 : m_ppe_sets / m_hospital_staff;
	m_today.vaccinated = m_people.empty() ? 0 : (double)m_doses_given / (double)m_people.size();
	m_today.vaccine_ready = day >= (int)m_settings.vaccine_ready;
	//The poll taken a week ago comes in, and the next one is taken
	if (m_approval != nullptr && day % DAYS_BETWEEN_POLLS == 0)
	{
		m_today.public_anger = m_poll;
		m_poll = 1 - m_approval->summary().approval;
	}
	m_today.in_hospital = 0;
	m_today.deaths = 0;
	for (size_t i = 0; i < agents.size(); i++)
	{
		const Agent& agent = *agents[i];
		bool ill = agent.get_infection_state() == Agent::infection_state::INFECTED;
		if (ill && !m_people[i].counted && m_luck.Chance(m_settings.testing_finds)) m_reports.back()++;
		m_people[i].counted = ill;
		m_today.in_hospital += agent.in_hospital() ? 1 : 0;
		m_today.deaths += agent.get_infection_state() == Agent::infection_state::DEAD ? 1 : 0;
	}

	auto week_ending = [this](int last)
	{
		uint32_t cases = 0;
		for (int when = std::max(0, last - 6); when <= last; when++) cases += m_reports[(size_t)when];
		return cases;
	};
	m_today.cases_this_week = week_ending(day);
	m_today.cases_last_week = week_ending(day - 7);
}

void Governance::break_rule(Agent& agent, const Places& places, choice rule)
{
	subject& who = m_people[agent.number()];
	who.broken |= (uint8_t)(1 << (int)rule);
	if (rule == choice::STAY_AT_HOME && m_orders.has(measure::STAY_AT_HOME) && m_orders.has(measure::NO_MIXING))
	{
		who.broken |= (uint8_t)(1 << (int)choice::NO_MIXING);
	}
	if (rule == choice::MASKS) dress(agent, places); //people are otherwise dressed only as they go in and out
}

bool Governance::keeps_to(size_t person, measure rule) const
{
	uint8_t broken = m_people[person].broken;
	if (broken != 0)
	{
		if (rule == measure::MASKS && (broken >> (int)choice::MASKS & 1)) return false;
		if (rule == measure::NO_MIXING && (broken >> (int)choice::NO_MIXING & 1)) return false;
		if (rule == measure::STAY_AT_HOME && (broken >> (int)choice::STAY_AT_HOME & 1)) return false;
	}
	if (m_approval != nullptr) switch (rule)
	{
	case measure::MASKS: return m_approval->follows(person, choice::MASKS);
	case measure::NO_MIXING: return m_approval->follows(person, choice::NO_MIXING);
	case measure::STAY_AT_HOME: return m_approval->follows(person, choice::STAY_AT_HOME);
	default: break; //the rest are not up to them
	}
	return m_people[person].complies;
}

bool Governance::sent_home(size_t person, const Places::building& daily_place) const
{
	if (!daily_place.ordered_shut) return false;
	return daily_place.type != B::GENERIC_WORK || !m_people[person].key_worker;
}

bool Governance::may_go_to(size_t person, building_type type, bool been_out_today) const
{
	if (!m_orders.has(measure::STAY_AT_HOME) || !keeps_to(person, measure::STAY_AT_HOME)) return true;
	return allowed_while_staying_in(type, been_out_today);
}

bool Governance::may_mix(size_t person) const
{
	for (measure rule : { measure::NO_MIXING, measure::STAY_AT_HOME })
	{
		if (m_orders.has(rule) && keeps_to(person, rule)) return false; //keeping to either is enough
	}
	return true;
}
