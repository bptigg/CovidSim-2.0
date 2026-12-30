#include "BenefitSettings.h"

bool benefit_settings::is_on(benefit which) const
{
	const bool each[COUNT] = { low_pay, child, lost_job, pension_top_up };
	return on && each[(size_t)which];
}

std::string check_benefits(const benefit_settings& b)
{
	auto between = [](double value, double low, double high) { return value >= low && value <= high; }; // false for NaN
	for (double amount : { b.single, b.couple, b.further_adult, b.per_child, b.work_allowance, b.first_child, b.next_child,
		b.lost_job_pay, b.old_single, b.old_couple })
	{
		if (!between(amount, 0, 100)) return "Each amount of a benefit needs to be between 0 and 100 days' pay.";
	}
	for (double share : { b.rent_share, b.taper, b.savings_count, b.claimed_by })
	{
		if (!between(share, 0, 1)) return "Each share or rate for benefits needs to be between 0 and 1.";
	}
	for (double mark : { b.savings_from, b.savings_to, b.claw_from, b.claw_to })
	{
		if (!between(mark, 0, 10000)) return "Where a benefit starts or stops shrinking needs to be between 0 and 10,000 days' pay.";
	}
	if (b.savings_to < b.savings_from) return "Savings cannot end a benefit before they begin to count against it.";
	if (b.claw_to <= b.claw_from) return "The pay at which child benefit is gone needs to be above the pay at which it starts to shrink.";
	if (b.averaged_over < 1 || b.averaged_over > 1000) return "Pay needs to be averaged over between 1 and 1,000 days.";
	if (b.lost_job_days > 36'500) return "The days of help after a job is lost need to be 100 years or less.";
	return "";
}
