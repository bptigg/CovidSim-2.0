#include "Money.h"

#include <algorithm>
#include <bit>
#include <cmath>

#include "Governance.h"
#include "Keyed.h"

namespace
{
	// Pubs, shops and the like do not pay for a day not worked.
	bool stops_pay(const Places::building& work)
	{
		if (work.station || work.vehicle) return false;
		measure shuts = shut_by(work.type);
		return shuts == measure::SHUT_HOSPITALITY || shuts == measure::SHUT_SHOPS;
	}

	const uint32_t ADULT = 18, RETIRED = 65;

	double wage_at(const budget_settings& budget, const Places::building& work)
	{
		if (work.station) return budget.wage_transport; //a station's building type means nothing
		switch (work.type)
		{
		case building_type::GENERIC_WORK: return budget.wage_office;
		case building_type::HOSPITAL: return budget.wage_health;
		case building_type::NURSERY: case building_type::PRIMARY_SCHOOL: case building_type::SECONDARY_SCHOOL:
		case building_type::COLLEGE: case building_type::UNIVERSITY: return budget.wage_school;
		case building_type::POLICE: case building_type::PRISON: return budget.wage_police;
		case building_type::SHOP: case building_type::SUPERMARKET: case building_type::SHOPPING_CENTRE: return budget.wage_shop;
		case building_type::CAFE: case building_type::RESTAURANT: case building_type::PUB: case building_type::NIGHTCLUB:
		case building_type::CINEMA: case building_type::THEATRE: case building_type::ARENA: return budget.wage_venue;
		default: return budget.wage_other;
		}
	}

	// The share of wants that someone goes without who has this much for them, as a share of what they want.
	double short_of(double have, double wanted) { return wanted > 0 ? 1 - std::clamp(have / wanted, 0.0, 1.0) : 0; }
}

bool of_working_age(uint32_t age) { return age >= ADULT && age < RETIRED; }

bool lost_a_days_work(const person_plan& person, const Places& places, CONSTANTS::DAY_OF_THE_WEEK day)
{
	if (!person.staff || person.daily_place == NOWHERE || person.rests_on(day)) return false;
	const Places::building& work = places.at((size_t)person.daily_place);
	return work.ordered_shut && stops_pay(work);
}

double savings_at_start(const budget_settings& budget, uint32_t seed, uint32_t home, double needs)
{
	double luck = keyed::luck(seed, home, 0, (uint32_t)keyed::purpose::SAVINGS_AT_START);
	//some of it alike for all, and the rest spread as widely as an exponential is, so that the average stays put
	return budget.savings * needs * ((1 - budget.savings_spread) + budget.savings_spread * -std::log(1 - luck));
}

//What they go without beyond what they were used to, and never less than what they need and cannot have
static double disgruntled_of(const home_money& home)
{
	return std::max(home.short_needs, home.short_wants - home.used_to);
}

Money::Money(const money_settings& settings, const population_plan& population, const budget_settings& budget, const Places* places,
	uint32_t seed, const benefit_settings& benefits)
	: m_settings(settings), m_budget(budget), m_benefits(benefits), m_seed(seed), m_people(population.people),
	m_households(population.houses.size())
{
	for (const person_plan& person : m_people)
	{
		//person.house is a place in the list of houses here, not a place number
		m_lives_in.push_back(person.house != NOWHERE ? (size_t)person.house : m_households.size());
		if (person.house == NOWHERE) m_households.emplace_back();
		if (person.staff && person.daily_place != NOWHERE) m_households[m_lives_in.back()].earners++;
	}
	if (!budget.on || places == nullptr) return;

	m_homes.resize(m_households.size());
	m_wages.resize(m_people.size());
	m_lost_job.resize(m_people.size());
	for (auto& missed : m_missed) missed.resize(m_people.size());
	std::vector<double> usual_pay(m_homes.size());
	std::vector<bool> has_a_house(m_homes.size());
	std::vector<uint32_t> grown_ups(m_homes.size());
	for (size_t i = 0; i < m_people.size(); i++)
	{
		const person_plan& person = m_people[i];
		grown_ups[m_lives_in[i]] += person.age >= ADULT;
		home_money& home = m_homes[m_lives_in[i]];
		bool adult = person.age >= ADULT;
		home.needs += adult ? budget.needs_adult : budget.needs_child;
		home.wants += adult ? budget.wants_adult : 0;
		has_a_house[m_lives_in[i]] = person.house != NOWHERE;
		if (!person.staff || person.daily_place == NOWHERE) continue;
		m_wages[i] = wage_at(budget, places->at((size_t)person.daily_place));
		usual_pay[m_lives_in[i]] += m_wages[i] * (7 - std::popcount(person.rest_days)) / 7;
	}
	//averages start where they would settle, so that nobody looks jobless on the first morning
	m_average_pay = usual_pay;
	m_average_own.resize(m_people.size());
	m_lost_job_days.resize(m_people.size());
	for (size_t i = 0; i < m_people.size(); i++) m_average_own[i] = m_wages[i] * (7 - std::popcount(m_people[i].rest_days)) / 7;
	//a pension is paid every day, so it is part of what a home is used to
	std::vector<double> pensions(m_homes.size());
	std::vector<benefit_home> claimant = this->benefits() ? claimants(nullptr, {}) : std::vector<benefit_home>();
	for (size_t i = 0; i < m_people.size(); i++)
	{
		size_t at = m_lives_in[i];
		if (draws_pension(m_people[i])) pensions[at] += budget.pension * share_of_needs(at, has_a_house[at], grown_ups[at]);
	}
	for (size_t i = 0; i < m_homes.size(); i++) usual_pay[i] += pensions[i];
	for (size_t i = 0; i < m_homes.size(); i++)
	{
		home_money& home = m_homes[i];
		if (has_a_house[i]) home.needs += budget.rent;
		home.savings = home.at_start = savings_at_start(budget, seed, (uint32_t)i, home.needs);
		//and so are benefits, as they come to on the first day
		if (this->benefits() && claims(i))
		{
			claimant[i].rent = has_a_house[i] ? budget.rent : 0;
			claimant[i].savings = home.savings;
			claimant[i].pension = pensions[i];
			usual_pay[i] += benefits_for(m_benefits, claimant[i]).total();
		}
		//Nobody minds what they were going without already: from the savings they have, or the pay they usually get
		if (home.wants > 0)
		{
			home.used_to = std::max(short_of(home.savings, budget.cushion * home.needs), short_of(usual_pay[i] - home.needs, home.wants));
			if (home.needs == 0) home.used_to = short_of(usual_pay[i], home.wants);
		}
		home.short_wants = home.used_to;
		//with nobody in work there is no pay to wait for
		if (m_households[i].earners == 0) home.days_unpaid = budget.benefit_after;
	}
}

// Of 65 and over, and without work.
bool Money::draws_pension(const person_plan& person) const
{
	return person.age >= RETIRED && !(person.staff && person.daily_place != NOWHERE);
}

// A grown-up's own share of what their home needs: what they need themselves, and the rent split between the grown-ups.
double Money::share_of_needs(size_t home, bool has_a_house, uint32_t grown_ups) const
{
	return m_budget.needs_adult + (has_a_house ? m_budget.rent / std::max(1u, grown_ups) : 0);
}

std::vector<benefit_home> Money::claimants(const std::vector<std::shared_ptr<Agent>>* agents, const std::vector<bool>& away) const
{
	std::vector<benefit_home> homes(m_homes.size());
	for (size_t i = 0; i < m_people.size(); i++)
	{
		if (agents != nullptr && (*agents)[i]->get_infection_state() == Agent::infection_state::DEAD) continue;
		if (i < away.size() && away[i]) continue;
		const person_plan& person = m_people[i];
		benefit_home& home = homes[m_lives_in[i]];
		if (person.age < ADULT) home.children++;
		else if (person.age < RETIRED) home.working_age++;
		else home.old++;
		home.lost_job += due_lost_job_pay(i);
		home.top_pay = std::max(home.top_pay, m_average_own[i]);
	}
	for (size_t i = 0; i < m_homes.size(); i++) homes[i].average_pay = m_average_pay[i];
	return homes;
}

bool Money::claims(size_t home) const
{
	return keyed::luck(m_seed, (uint32_t)home, 0, (uint32_t)keyed::purpose::BENEFIT_CLAIMED) < m_benefits.claimed_by;
}

// Lost a job in the run, of an age to work and still without one, and not yet had all the days of it.
bool Money::due_lost_job_pay(size_t person) const
{
	const person_plan& plan = m_people[person];
	return m_lost_job[person] && !(plan.staff && plan.daily_place != NOWHERE) && of_working_age(plan.age)
		&& m_lost_job_days[person] < m_benefits.lost_job_days;
}

double Money::disgruntled(size_t person) const
{
	return disgruntled_of(this->home(person));
}

double Money::average_wage() const
{
	double total = 0;
	uint32_t jobs = 0;
	for (size_t i = 0; i < m_wages.size(); i++)
	{
		if (!m_people[i].staff || m_people[i].daily_place == NOWHERE) continue;
		total += m_wages[i];
		jobs++;
	}
	return jobs == 0 ? 0 : total / jobs;
}

void Money::lose_job(size_t person)
{
	if (budgets() && m_people[person].staff)
	{
		m_jobs_lost++;
		m_lost_job[person] = true;
		m_lost_job_days[person] = 0;
	}
	m_people[person].staff = false;
	m_people[person].daily_place = NOWHERE;
}

void Money::give_job(size_t person, const Places& places, const job& one)
{
	if (!budgets()) return;
	person_plan& plan = m_people[person];
	//whoever lost a job was counted among their household's earners then, and still is
	if (!m_lost_job[person]) m_households[m_lives_in[person]].earners++;
	plan.staff = true;
	plan.daily_place = one.place;
	plan.shift_starts = one.shift_starts;
	plan.shift_ends = one.shift_ends;
	plan.rest_days = one.rest_days;
	m_wages[person] = wage_at(m_budget, places.at((size_t)one.place));
	m_today.jobs_found++;
}

void Money::budget_the_day(const Places& places, CONSTANTS::DAY_OF_THE_WEEK ended, const std::vector<std::shared_ptr<Agent>>& agents,
	const std::vector<bool>& stayed_off, const std::vector<bool>& kept_from_work, const std::vector<bool>& off_sick,
	const std::vector<bool>& away)
{
	auto is = [](const std::vector<bool>& who, size_t i) { return i < who.size() && who[i]; };
	auto dead = [&](size_t i) { return agents[i]->get_infection_state() == Agent::infection_state::DEAD; };
	uint32_t day = m_days_ended;
	money_day today;

	//Pay
	std::vector<double> in(m_homes.size()), own_pay(m_people.size());
	std::vector<uint32_t> living(m_homes.size()), grown_ups(m_homes.size());
	std::vector<bool> has_a_house(m_homes.size());
	std::vector<size_t> pensioners;
	for (home_money& home : m_homes) home.needs = home.wants = home.benefit = home.paid_needs = home.paid_wants = 0;
	for (size_t i = 0; i < m_people.size(); i++)
	{
		if (dead(i)) continue;
		const person_plan& person = m_people[i];
		size_t at = m_lives_in[i];
		bool adult = person.age >= ADULT;
		living[at]++;
		grown_ups[at] += adult;
		if (m_budget.pension > 0 && draws_pension(person) && !is(away, i)) pensioners.push_back(i);
		has_a_house[at] = person.house != NOWHERE;
		m_homes[at].needs += adult ? m_budget.needs_adult : m_budget.needs_child;
		m_homes[at].wants += adult ? m_budget.wants_adult : 0;
		bool works = person.staff && person.daily_place != NOWHERE;
		if (!works && (m_lost_job[i] || (person.daily_place == NOWHERE && person.in_workforce && adult && person.age < RETIRED))) today.without_work++;
		if (!works || person.rests_on(ended)) continue;

		//one reason for going unpaid, the first that applies
		const Places::building& work = places.at((size_t)person.daily_place);
		double paid = 0;
		if (lost_a_days_work(person, places, ended))
		{
			paid = m_settings.furlough * m_wages[i];
			today.furlough += paid;
		}
		else if ((is(stayed_off, i) || is(kept_from_work, i)) && stops_pay(work)) {}
		else if (m_missed[day & 1][i] == day + 1) {}
		else if (is(off_sick, i))
		{
			paid = m_budget.sick_pay * m_wages[i];
			today.sick_pay += paid;
		}
		else
		{
			paid = m_wages[i];
			today.pay += paid;
		}
		in[at] += paid;
		own_pay[i] = paid;
	}
	std::vector<double> pensions(m_homes.size());
	for (size_t i : pensioners)
	{
		size_t at = m_lives_in[i];
		double paid = m_budget.pension * share_of_needs(at, has_a_house[at], grown_ups[at]);
		pensions[at] += paid;
		today.pension += paid;
	}

	//Benefits go by pay averaged over the days lately, so that a day off does not look like a lost job
	std::vector<benefit_home> claimant;
	if (benefits())
	{
		for (size_t i = 0; i < m_homes.size(); i++) m_average_pay[i] += (in[i] - m_average_pay[i]) / m_benefits.averaged_over;
		for (size_t i = 0; i < m_people.size(); i++) m_average_own[i] += (own_pay[i] - m_average_own[i]) / m_benefits.averaged_over;
		claimant = claimants(&agents, away);
	}

	//Then each home's bills, what it would like besides, and how it feels about it
	uint32_t homes = 0, people = 0;
	for (size_t i = 0; i < m_homes.size(); i++)
	{
		home_money& home = m_homes[i];
		if (living[i] > 0 && has_a_house[i]) home.needs += m_budget.rent;
		home.days_unpaid = in[i] > 0 ? 0 : home.days_unpaid + 1;
		//the benefit is for a home with no pay, and makes up only what its pensions fall short of
		if (benefits())
		{
			if (living[i] > 0 && claims(i))
			{
				claimant[i].rent = has_a_house[i] ? m_budget.rent : 0;
				claimant[i].savings = home.savings;
				claimant[i].pension = pensions[i];
				benefit_sums sums = benefits_for(m_benefits, claimant[i], m_orders);
				home.benefit = sums.total();
				today.benefit += home.benefit;
				today.clawed_back += sums.clawed_back;
				for (size_t which = 0; which < benefit_settings::COUNT; which++)
				{
					today.benefits_paid[which] += sums.paid[which];
					today.benefit_homes[which] += sums.paid[which] > 0;
				}
			}
		}
		else if (home.days_unpaid > m_budget.benefit_after)
		{
			home.benefit = std::max(0.0, m_budget.benefit * home.needs - pensions[i]);
			today.benefit += home.benefit;
		}
		in[i] += pensions[i] + home.benefit;
		double have = home.savings + in[i];
		home.paid_needs = std::min(have, home.needs);
		double left = have - home.paid_needs;
		double share = home.needs > 0 ? std::min(1.0, left / (m_budget.cushion * home.needs)) : 1;
		home.paid_wants = std::min(left, home.wants * share);
		home.savings = left - home.paid_wants;
		home.came_in += in[i];
		home.spent += home.paid_needs + home.paid_wants;
		home.short_needs += (short_of(home.paid_needs, home.needs) - home.short_needs) / m_budget.sinks_in;
		home.short_wants += (short_of(home.paid_wants, home.wants) - home.short_wants) / m_budget.sinks_in;

		if (living[i] == 0) continue;
		homes++;
		people += living[i];
		double disgruntled = disgruntled_of(home);
		today.average_savings += home.savings;
		today.with_none += home.savings <= 1e-9;
		today.homes_disgruntled += disgruntled > 0.1;
		today.homes_desperate += home.short_needs > 0.1;
		today.disgruntled += disgruntled * living[i];
		today.desperate += home.short_needs * living[i];
	}
	//a day of lost job pay is used up for whoever's home had it
	if (benefits())
	{
		for (size_t i = 0; i < m_people.size(); i++)
		{
			if (!dead(i) && !is(away, i) && m_benefits.is_on(benefit::LOST_JOB) && due_lost_job_pay(i) && claims(m_lives_in[i])) m_lost_job_days[i]++;
		}
	}
	if (homes > 0) today.average_savings /= homes;
	if (people > 0)
	{
		today.disgruntled /= people;
		today.desperate /= people;
	}
	today.not_paid = m_not_paid;
	today.jobs_lost = m_jobs_lost;
	m_not_paid = 0;
	m_jobs_lost = 0;
	m_today = today;
}

void Money::end_the_day(const Places& places, CONSTANTS::DAY_OF_THE_WEEK ended, const std::vector<std::shared_ptr<Agent>>& agents,
	const std::vector<bool>& stayed_off, const std::vector<bool>& kept_from_work, const std::vector<bool>& off_sick,
	const std::vector<bool>& away)
{
	if (budgets()) budget_the_day(places, ended, agents, stayed_off, kept_from_work, off_sick, away);
	m_days_ended++;
	//what crime costs adds to hardship alone, so that it does not reach approval both as money and as trust
	std::vector<double> to_crime(m_households.size());
	m_kept_pay = 0;
	for (household& home : m_households) home.lost = home.covered = 0;
	for (size_t i = 0; i < m_people.size(); i++)
	{
		const person_plan& person = m_people[i];
		if (agents[i]->get_infection_state() == Agent::infection_state::DEAD) continue;
		bool shut = lost_a_days_work(person, places, ended);
		bool kept_off = !shut && i < stayed_off.size() && stayed_off[i] && person.staff && person.daily_place != NOWHERE
			&& stops_pay(places.at((size_t)person.daily_place));
		if (!shut && !kept_off)
		{
			if (i < kept_from_work.size() && kept_from_work[i] && person.staff && person.daily_place != NOWHERE && !person.rests_on(ended)
				&& stops_pay(places.at((size_t)person.daily_place)))
			{
				to_crime[m_lives_in[i]] += 1.0 / m_households[m_lives_in[i]].earners;
				m_kept_pay++;
			}
			continue;
		}
		household& home = m_households[m_lives_in[i]];
		double furlough = shut ? m_settings.furlough : 0; //which is for work shut by order, and nothing else
		home.covered += furlough / home.earners;
		home.lost += (1 - furlough) / home.earners;
	}
	for (size_t i = 0; i < m_households.size(); i++)
	{
		household& home = m_households[i];
		home.hardship = home.hardship * (1 - m_settings.hardship_fades) + home.lost + to_crime[i];
	}
}

void Money::take(size_t person, double days)
{
	tally(person, days);
	if (!budgets()) return;
	home_money& home = m_homes[m_lives_in[person]];
	double paid = std::min(home.savings, days);
	home.savings -= paid;
	home.taken += paid;
	m_not_paid += days - paid;
}

void Money::miss_a_day(size_t person, uint32_t day)
{
	tally(person, 1);
	if (budgets()) m_missed[day & 1][person] = day + 1;
}

void Money::tally(size_t person, double days)
{
	household& home = m_households[m_lives_in[person]];
	home.hardship += days / std::max(1u, home.earners);
}
