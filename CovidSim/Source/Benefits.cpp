#include "Benefits.h"

#include <algorithm>

double benefit_sums::total() const
{
	double total = 0;
	for (double amount : paid) total += amount;
	return total;
}

benefit_sums benefits_for(const benefit_settings& benefits, const benefit_home& home, const orders& ordered)
{
	benefit_sums sums;
	auto pay = [&](benefit which, double amount) { sums.paid[(size_t)which] = std::max(0.0, amount); };

	//A full rate as the government has it
	auto full_of = [&](benefit which, double rate) { return std::max(0.0, ordered.benefits[(size_t)which].of(rate)); };

	if (benefits.is_on(benefit::LOST_JOB)) pay(benefit::LOST_JOB, home.lost_job * full_of(benefit::LOST_JOB, benefits.lost_job_pay));

	if (benefits.is_on(benefit::CHILD) && home.children > 0)
	{
		double full = full_of(benefit::CHILD, benefits.first_child + (home.children - 1) * benefits.next_child);
		double taken = std::clamp((home.top_pay - benefits.claw_from) / (benefits.claw_to - benefits.claw_from), 0.0, 1.0);
		pay(benefit::CHILD, full * (1 - taken));
		sums.clawed_back = full * taken;
	}

	//Low pay: what the home would get with nothing coming in, less a share of what does come in and what it has put by
	if (benefits.is_on(benefit::LOW_PAY) && home.working_age > 0 && home.savings <= benefits.savings_to)
	{
		double most = home.working_age == 1 ? benefits.single : benefits.couple + (home.working_age - 2) * benefits.further_adult;
		most += home.children * benefits.per_child;
		//those over 65 pay their own share of the rent from their pensions
		most += benefits.rent_share * home.rent * home.working_age / (home.working_age + home.old);
		most = full_of(benefit::LOW_PAY, most);
		double kept = home.children > 0 ? benefits.work_allowance : 0;
		pay(benefit::LOW_PAY, most - benefits.taper * std::max(0.0, home.average_pay - kept) - sums.of(benefit::LOST_JOB)
			- benefits.savings_count * std::max(0.0, home.savings - benefits.savings_from));
	}

	if (benefits.is_on(benefit::PENSION_TOP_UP) && home.old > 0 && home.working_age == 0 && home.children == 0)
	{
		double level = full_of(benefit::PENSION_TOP_UP, home.old == 1 ? benefits.old_single : benefits.old_couple);
		pay(benefit::PENSION_TOP_UP, level + home.rent - home.pension - home.average_pay);
	}
	return sums;
}
