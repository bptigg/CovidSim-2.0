#include "Approval.h"

#include <algorithm>
#include <cmath>

#include "Behaviour.h"
#include "Governance.h"
#include "Keyed.h"

Approval::Approval(const scenario& town, const Behaviour& behaviour, unsigned int seed)
	: m_settings(town.approval), m_seed(seed), m_people(town.people)
{
	m_changed_on.fill(-1);
	for (size_t i = 0; i < m_people.size(); i++)
	{
		double luck = keyed::luck(seed, (uint32_t)i, 0, (uint32_t)keyed::purpose::USUAL_APPROVAL);
		m_people[i].usual = std::clamp(m_settings.usual + m_settings.spread * (2 * luck - 1), 0.0, 1.0);
		m_people[i].now.fill(m_people[i].usual);
	}

	//Everyone stands in one line, the most careful first, and mix shuffles it differently for each choice. Counting the
	//places again afterwards is what keeps exactly as many people doing each, whatever the mix.
	std::vector<uint32_t> line = most_willing_first(behaviour, m_people.size());
	for (size_t what = 0; what < CHOICES; what++)
	{
		bool vaccine = what == (size_t)choice::VACCINE;
		m_ordinarily[what] = (double)std::lround((vaccine ? town.government.vaccine_uptake : town.government.compliance) * (double)m_people.size());
		double mix = vaccine ? 0 : m_settings.mix;
		std::vector<double> score(m_people.size());
		for (size_t place = 0; place < line.size(); place++)
		{
			double luck = keyed::luck(seed, line[place], 0, (uint32_t)keyed::purpose::ORDER_FOR_CHOICE + (uint32_t)what);
			score[line[place]] = (1 - mix) * (double)place / (double)line.size() + mix * luck;
		}
		std::vector<uint32_t> own_line = line;
		std::stable_sort(own_line.begin(), own_line.end(), [&](uint32_t one, uint32_t other) { return score[one] < score[other]; });
		for (size_t place = 0; place < own_line.size(); place++) m_people[own_line[place]].place[what] = (uint32_t)place;
	}
	make_up_their_minds();
}

double Approval::of(size_t person) const
{
	double sum = 0;
	for (double part : m_people[person].now) sum += part;
	return sum / (double)PARTS;
}

void Approval::start_the_day(int day, const orders& yesterday, const town_news& town, const std::vector<person_news>& news)
{
	const size_t A_WEEK = 7;
	m_day = day;
	m_news = town;
	m_seen.push_back(town.visibly_ill);
	if (day == 0) return;

	//An order that comes in and goes again, or the other way about, soon after it last changed
	int ended = day - 1;
	bool reversed = false;
	for (size_t i = 0; i < m_changed_on.size(); i++)
	{
		if (yesterday.in_force[i] == m_orders.in_force[i]) continue;
		reversed = reversed || (m_changed_on[i] >= 0 && ended - m_changed_on[i] < (int)m_settings.trust_days);
		m_changed_on[i] = m_last_change = ended;
	}
	m_orders = yesterday;
	bool steady = ended - m_last_change >= (int)m_settings.trust_days;
	bool restricted = yesterday.has(measure::NO_MIXING) || yesterday.has(measure::STAY_AT_HOME);

	//It is a rise that frightens the whole town. Someone close being ill frightens for as long as they are.
	double rise = std::max(0.0, town.visibly_ill - m_seen[m_seen.size() > A_WEEK ? m_seen.size() - 1 - A_WEEK : 0]);
	double town_worry = m_settings.worry_seen * std::min(1.0, rise / m_settings.worry_at)
		+ m_settings.worry_cases * std::min(1.0, town.reported / m_settings.worry_at);

	double town_lost = 0;
	size_t living = 0;
	for (size_t i = 0; i < m_people.size(); i++)
	{
		opinion& who = m_people[i];
		who.dead = news[i].dead;
		if (who.dead) continue;
		who.days_lost += ((news[i].kept_away ? 1.0 : 0.0) - who.days_lost) / m_settings.fairness_days;
		town_lost += who.days_lost;
		living++;
	}
	if (living > 0) town_lost /= (double)living;

	for (size_t i = 0; i < m_people.size(); i++)
	{
		opinion& who = m_people[i];
		if (who.dead) continue;
		double worry = town_worry + (news[i].someone_close_ill ? m_settings.worry_close : 0);
		std::array<double, PARTS> push = who.pending;
		who.pending.fill(0);
		//one loss of trust a day at most, the worst of them; with no government there is nobody to blame
		double bad_day = std::max({ reversed ? m_settings.trust_reversal : 0, news[i].no_bed_close ? m_settings.trust_no_bed_close : 0,
			m_settings.trust_no_bed_town * town.no_bed });
		if (town.governed) push[(size_t)approval_part::TRUST] += bad_day > 0 ? -bad_day : steady ? m_settings.trust_steady : 0;
		push[(size_t)approval_part::WORRY] += worry;
		push[(size_t)approval_part::PATIENCE] -= restricted || news[i].kept_away ? m_settings.patience_restricted : 0;
		push[(size_t)approval_part::MONEY] += m_settings.money_covered * news[i].pay_covered - m_settings.money_lost * news[i].pay_lost;
		push[(size_t)approval_part::FAIRNESS] -= m_settings.fairness_hit * std::max(0.0, who.days_lost - town_lost);

		//As they woke up, so that it does not matter which part comes first. Those who disapprove mind more and are harder
		//to win over.
		double approval = of(i);
		double loss = 1 + m_settings.lopsided * (0.5 - approval);
		double gain = 1 + m_settings.lopsided * (approval - 0.5);
		for (size_t part = 0; part < PARTS; part++)
		{
			if (!m_settings.moves[part]) continue;
			double moved = push[part] * (push[part] < 0 ? loss : gain) + m_settings.drift * (who.usual - who.now[part]);
			who.now[part] = std::clamp(who.now[part] + moved, 0.0, 1.0);
		}
		//Fear is of the disease and not of the government, so what they think of that does not come into it
		who.fear = std::clamp(who.fear + worry - m_settings.drift * who.fear, 0.0, 1.0);
	}
	make_up_their_minds();
}

void Approval::make_up_their_minds()
{
	const double ROUNDING = 1e-6; //of a person: the average of five equal numbers is not always quite that number
	double count = (double)m_people.size();
	m_anyone_masks_unasked = false;
	for (size_t i = 0; i < m_people.size(); i++)
	{
		opinion& who = m_people[i];
		double above_usual = of(i) - who.usual;
		who.follows = who.unasked = 0;
		who.masks_unasked = keyed::luck(m_seed, (uint32_t)i, (uint32_t)m_day, (uint32_t)keyed::purpose::FEAR_MASK) < m_settings.fear_mask * who.fear;
		m_anyone_masks_unasked = m_anyone_masks_unasked || (who.masks_unasked && !who.dead);
		for (size_t what = 0; what < CHOICES; what++)
		{
			double place = (double)who.place[what] + ROUNDING;
			double frightened = count * m_settings.by_worry[what] * who.fear;
			if (place < m_ordinarily[what] + count * m_settings.by_approval[what] * above_usual + frightened) who.follows |= (uint8_t)(1 << what);
			if (place < frightened) who.unasked |= (uint8_t)(1 << what);
		}
	}
}

bool Approval::stays_off(size_t person, int day) const
{
	double chance = m_settings.fear_absent * m_people[person].fear;
	return keyed::luck(m_seed, (uint32_t)person, (uint32_t)day, (uint32_t)keyed::purpose::FEAR_ABSENT) < chance;
}

approval_summary Approval::summary() const
{
	approval_summary all;
	all.news = m_news;
	double living = 0;
	for (size_t i = 0; i < m_people.size(); i++)
	{
		const opinion& who = m_people[i];
		if (who.dead) continue;
		living++;
		all.approval += of(i);
		all.fear += who.fear;
		all.most_afraid += who.fear >= 1 ? 1 : 0;
		for (size_t part = 0; part < PARTS; part++)
		{
			all.parts[part] += who.now[part];
			all.at_an_end += who.now[part] <= 0 || who.now[part] >= 1 ? 1.0 / (double)PARTS : 0;
		}
		for (size_t what = 0; what < CHOICES; what++)
		{
			all.follow[what] += follows(i, (choice)what) ? 1 : 0;
			all.unasked[what] += unasked(i, (choice)what) ? 1 : 0;
		}
	}
	if (living == 0) return all;
	for (double* sum : { &all.approval, &all.fear, &all.most_afraid, &all.at_an_end }) *sum /= living;
	for (double& sum : all.parts) sum /= living;
	for (double& sum : all.follow) sum /= living;
	for (double& sum : all.unasked) sum /= living;
	return all;
}
