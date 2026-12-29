#include "ApprovalSettings.h"

#include <algorithm>

std::string check_approval(const approval_settings& approval, const money_settings& money)
{
	auto between = [](double value, double low, double high) { return value >= low && value <= high; }; // false for NaN
	for (double share : { approval.usual, approval.spread, approval.drift, approval.lopsided, approval.trust_reversal, approval.trust_steady,
		approval.trust_no_bed_close, approval.trust_no_bed_town, approval.worry_seen, approval.worry_cases, approval.worry_close,
		approval.patience_restricted, approval.money_lost, approval.money_covered, approval.fairness_hit, approval.mix, approval.fear_absent, approval.fear_mask, money.furlough, money.hardship_fades })
	{
		if (!between(share, 0, 1)) return "Each setting for approval and money needs to be between 0 and 1.";
	}
	if (!between(approval.worry_at, 0.000001, 1)) return "The share of the town that worries people needs to be above 0, and 1 at most.";
	for (const double* strengths : { approval.by_approval, approval.by_worry })
	{
		for (size_t i = 0; i < approval_settings::CHOICES; i++) if (!between(strengths[i], 0, 10)) return "How much approval or fear matters needs to be between 0 and 10.";
	}
	for (uint32_t days : { approval.trust_days, approval.fairness_days }) if (days < 1 || days > 36'500) return "The days that approval looks back over need to be between 1 and 36,500.";

	//The rest depends on several settings at once, so it is only for when they are used: otherwise they could not be
	//changed one at a time.
	if (!approval.on) return "";
	const double ROUNDING = 1e-9;
	if (approval.usual - approval.spread < -ROUNDING || approval.usual + approval.spread > 1 + ROUNDING) return "Nobody's usual approval can be below 0 or above 1. Lower the spread.";

	//Whoever disapproves minds more, and so disapproves more. When every part moves together, that widens the gap between
	//two people by this much of it each day, and drift has to close it faster, or everyone ends up at 0 or 1.
	auto most = [&](approval_part part, double push) { return approval.moves[(size_t)part] ? push : 0; };
	double pushes = most(approval_part::TRUST, std::max({ approval.trust_reversal, approval.trust_steady, approval.trust_no_bed_close, approval.trust_no_bed_town }))
		+ most(approval_part::WORRY, approval.worry_seen + approval.worry_cases + approval.worry_close)
		+ most(approval_part::PATIENCE, approval.patience_restricted)
		+ most(approval_part::MONEY, std::max(approval.money_lost, approval.money_covered))
		+ most(approval_part::FAIRNESS, approval.fairness_hit);
	if (approval.lopsided * pushes / (double)approval_settings::PARTS >= approval.drift && pushes > 0 && approval.lopsided > 0)
	{
		return "Approval would run away to one end or the other. Raise approval.drift, or lower approval.lopsided or what moves it.";
	}
	return "";
}

std::string check_budget(const budget_settings& budget)
{
	auto between = [](double value, double low, double high) { return value >= low && value <= high; }; // false for NaN
	for (double amount : { budget.wage_office, budget.wage_health, budget.wage_school, budget.wage_police, budget.wage_transport, budget.wage_other,
		budget.wage_shop, budget.wage_venue, budget.rent, budget.needs_adult, budget.needs_child, budget.wants_adult, budget.pension })
	{
		if (!between(amount, 0, 100)) return "Each wage, the rent, each home's needs and wants, and the pension as a share of needs, need to be between 0 and 100.";
	}
	for (double share : { budget.savings_spread, budget.benefit, budget.sick_pay, budget.job_found, budget.cut_back })
	{
		if (!between(share, 0, 1)) return "The spread of savings, the benefit, sick pay, finding work and cutting back need to be between 0 and 1.";
	}
	if (!between(budget.savings, 0, 10'000)) return "The savings that homes start with need to be between 0 and 10,000 days of needs.";
	if (!(budget.cushion > 0 && budget.cushion <= 1000)) return "The cushion of savings needs to be above 0 days, and 1,000 at most.";
	if (!between(budget.sinks_in, 1, 1000)) return "The days it takes money troubles to sink in need to be between 1 and 1,000.";
	if (budget.benefit_after > 1000) return "The days without pay before the benefit need to be 1,000 at most.";
	return "";
}
