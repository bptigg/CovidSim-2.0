#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>

#include "harness.h"

#include "Benefits.h"
#include "Simulation.h"
#include "Editor.h"
#include "EditorCommands.h"
#include "Scenario.h"

namespace
{
	bool near(double one, double other) { return std::abs(one - other) < 1e-9; }

	// Every benefit setting, each with a value unlike its usual one and unlike any other
	const std::vector<std::pair<std::string, std::string>> BENEFIT_CHANGES = {
		{ "benefits.on", "on" }, { "benefits.low_pay", "off" }, { "benefits.child", "off" }, { "benefits.lost_job", "off" },
		{ "benefits.pension_top_up", "off" }, { "benefits.single", "0.11" }, { "benefits.couple", "0.12" },
		{ "benefits.further_adult", "0.13" }, { "benefits.per_child", "0.14" }, { "benefits.rent_share", "0.15" },
		{ "benefits.work_allowance", "0.16" }, { "benefits.taper", "0.17" }, { "benefits.savings_to", "3000" },
		{ "benefits.savings_from", "2000" }, { "benefits.savings_count", "0.18" }, { "benefits.averaged_over", "31" },
		{ "benefits.claimed_by", "0.19" }, { "benefits.first_child", "0.21" }, { "benefits.next_child", "0.22" },
		{ "benefits.claw_to", "50" }, { "benefits.claw_from", "40" }, { "benefits.lost_job_pay", "0.23" },
		{ "benefits.lost_job_days", "183" }, { "benefits.old_single", "0.24" }, { "benefits.old_couple", "0.25" },
	};

	std::string bytes_of(const scenario& town)
	{
		std::string path = harness::temp_file("covidsim_benefits.cvsn");
		CHECK_EQUAL(save_scenario(town, path), "");
		std::ifstream file(path, std::ios::binary);
		std::string bytes{ std::istreambuf_iterator<char>(file), {} };
		file.close();
		std::filesystem::remove(path);
		return bytes;
	}

	// The settings changed one command at a time are saved, opened, written as a script and undone.
	void survives(const std::vector<std::pair<std::string, std::string>>& changes)
	{
		scenario_editor editor;
		editor.start(scenario());
		std::ostringstream out;
		for (auto& [name, value] : changes) CHECK_EQUAL(run_command(editor, "set " + name + " " + value, out), "");

		std::string path = harness::temp_file("covidsim_benefits_saved.cvsn");
		CHECK_EQUAL(save_scenario(editor.town(), path), "");
		scenario loaded;
		CHECK_EQUAL(load_scenario(loaded, path), "");
		CHECK(loaded == editor.town());
		std::filesystem::remove(path);
		//by name as well, so that no two settings share a place
		for (auto& [name, value] : changes)
		{
			if (describe_scenario(loaded).find(name + " = " + value + "\n") == std::string::npos) CHECK_EQUAL(name, value);
		}

		scenario_editor copy;
		copy.start(scenario());
		std::istringstream script(write_script(editor.town()));
		for (std::string line; std::getline(script, line);) CHECK_EQUAL(run_command(copy, line, out), "");
		CHECK(copy.town() == editor.town());

		for (size_t i = 0; i < changes.size(); i++) CHECK_EQUAL(run_command(editor, "undo", out), "");
		CHECK(editor.town() == scenario());
	}
}

TEST("benefits: every setting survives being saved, opened, scripted and undone")
{
	survives(BENEFIT_CHANGES);
}

TEST("benefits: a script can lower both ends of a range")
{
	//each upper end below the usual lower one, so a script must lower the lower one first
	survives({ { "benefits.claw_from", "0.1" }, { "benefits.claw_to", "0.2" }, { "benefits.savings_from", "1" }, { "benefits.savings_to", "2" } });
}

TEST("benefits: settings that make no sense are refused")
{
	scenario_editor editor;
	editor.start(scenario());
	std::ostringstream out;
	std::vector<std::string> nonsense = { "set benefits.on maybe", "set benefits.taper 1.1", "set benefits.rent_share 1.1",
		"set benefits.claimed_by 1.1", "set benefits.savings_count 1.1", "set benefits.claw_to 1.013", "set benefits.claw_from 1.351",
		"set benefits.savings_to 45", "set benefits.averaged_over 0", "set benefits.averaged_over 1001", "set benefits.lost_job_days 36501" };
	for (const char* name : { "single", "couple", "further_adult", "per_child", "work_allowance", "first_child", "next_child",
		"lost_job_pay", "old_single", "old_couple" })
	{
		for (const char* value : { "-0.1", "101", "nan" }) nonsense.push_back(std::string("set benefits.") + name + " " + value);
	}
	for (const char* name : { "rent_share", "taper", "claimed_by", "savings_count", "savings_from", "savings_to", "claw_from", "claw_to" })
	{
		for (const char* value : { "-0.1", "nan" }) nonsense.push_back(std::string("set benefits.") + name + " " + value);
	}
	for (const std::string& command : nonsense)
	{
		if (run_command(editor, command, out).empty()) CHECK_EQUAL(command, "refused");
	}
	CHECK(editor.town() == scenario());
}

TEST("benefits: a town that says nothing of them has the file it had, and such a file opens")
{
	scenario_editor editor;
	editor.start(scenario());
	std::ostringstream out;
	std::string without = bytes_of(editor.town());
	CHECK(without.find("BENE") == std::string::npos);
	CHECK_EQUAL(run_command(editor, "set benefits.on on", out), "");
	std::string with = bytes_of(editor.town());
	CHECK(with.find("BENE") != std::string::npos);
	CHECK(with.size() > without.size());

	std::string path = harness::temp_file("covidsim_benefits_old.cvsn");
	CHECK_EQUAL(save_scenario(scenario(), path), "");
	scenario loaded = editor.town();
	CHECK_EQUAL(load_scenario(loaded, path), "");
	CHECK(loaded == scenario());
	std::filesystem::remove(path);
}

namespace
{
	const benefit LOW = benefit::LOW_PAY, CHILD = benefit::CHILD, LOST = benefit::LOST_JOB, TOP_UP = benefit::PENSION_TOP_UP;

	benefit_settings usual()
	{
		benefit_settings benefits;
		benefits.on = true;
		return benefits;
	}

	// So many of working age, over 65 and under 18, in a house with a rent of 0.3
	benefit_home housed(uint32_t working_age, uint32_t old = 0, uint32_t children = 0)
	{
		benefit_home home;
		home.working_age = working_age;
		home.old = old;
		home.children = children;
		home.rent = 0.3;
		return home;
	}
}

TEST("benefits: the sums for low pay, worked by hand")
{
	benefit_sums jobless = benefits_for(usual(), housed(1));
	CHECK(near(jobless.of(LOW), 0.107 + 0.3));
	CHECK(near(jobless.total(), 0.407));
	CHECK(near(benefits_for(usual(), housed(2)).of(LOW), 0.168 + 0.3));
	CHECK(near(benefits_for(usual(), housed(3)).of(LOW), 0.168 + 0.107 + 0.3));
	benefit_home homeless = housed(1);
	homeless.rent = 0;
	CHECK(near(benefits_for(usual(), homeless).of(LOW), 0.107));

	//one wage, and no children, so none of it is kept in full
	benefit_home couple = housed(2);
	couple.average_pay = 0.786;
	CHECK(near(benefits_for(usual(), couple).of(LOW), 0.468 - 0.55 * 0.786));
	couple.average_pay = 2;
	CHECK_EQUAL(benefits_for(usual(), couple).of(LOW), 0.0);
	//with a child the first 0.108 is
	couple.children = 1;
	couple.average_pay = 0.786;
	CHECK(near(benefits_for(usual(), couple).of(LOW), 0.545 - 0.55 * (0.786 - 0.108)));
	couple.average_pay = 0.05; //less than the work allowance, which adds nothing
	CHECK(near(benefits_for(usual(), couple).of(LOW), 0.545));

	//only the grown-ups under 65 have their share of the rent paid
	CHECK(near(benefits_for(usual(), housed(1, 1)).of(LOW), 0.107 + 0.15));
	CHECK_EQUAL(benefits_for(usual(), housed(0, 1)).of(LOW), 0.0);
	CHECK_EQUAL(benefits_for(usual(), housed(0, 0, 2)).of(LOW), 0.0);
	benefit_settings less = usual();
	less.rent_share = 0.8;
	CHECK(near(benefits_for(less, housed(1)).of(LOW), 0.107 + 0.24));
}

TEST("benefits: savings count against low pay, and end it")
{
	const std::pair<double, double> CASES[] = { { 45, 0.407 }, { 46, 0.407 }, { 60, 0.407 - 14 * 0.00057 }, { 123, 0.407 - 77 * 0.00057 }, { 124, 0 } };
	for (auto& [savings, paid] : CASES)
	{
		benefit_home home = housed(1);
		home.savings = savings;
		CHECK(near(benefits_for(usual(), home).of(LOW), paid));
	}
}

TEST("benefits: child benefit, and what the best paid's pay takes off it")
{
	benefit_home family = housed(1, 0, 3);
	benefit_sums sums = benefits_for(usual(), family);
	CHECK(near(sums.of(CHILD), 0.030 + 2 * 0.020));
	CHECK(near(sums.of(LOW), 0.107 + 3 * 0.077 + 0.3));
	CHECK_EQUAL(sums.clawed_back, 0.0);
	CHECK_EQUAL(benefits_for(usual(), housed(2)).of(CHILD), 0.0);
	CHECK(near(benefits_for(usual(), housed(0, 0, 1)).of(CHILD), 0.030));

	const std::pair<double, double> CASES[] = { { 1.0, 1 }, { 1.18, 1 - (1.18 - 1.013) / (1.351 - 1.013) }, { 1.4, 0 } };
	for (auto& [top, left] : CASES)
	{
		family.top_pay = family.average_pay = top;
		sums = benefits_for(usual(), family);
		CHECK(near(sums.of(CHILD), 0.07 * left));
		CHECK(near(sums.clawed_back, 0.07 * (1 - left)));
	}
}

TEST("benefits: lost job pay comes off low pay, and the pension top-up is for homes with nobody under 65")
{
	benefit_home home = housed(1);
	home.lost_job = 1;
	benefit_sums sums = benefits_for(usual(), home);
	CHECK(near(sums.of(LOST), 0.105));
	CHECK(near(sums.of(LOW), 0.407 - 0.105));
	benefit_settings without = usual();
	without.lost_job = false;
	CHECK_EQUAL(benefits_for(without, home).of(LOST), 0.0);
	CHECK(near(benefits_for(without, home).of(LOW), 0.407));

	benefit_home old = housed(0, 1);
	old.pension = 0.2;
	CHECK(near(benefits_for(usual(), old).of(TOP_UP), 0.261 + 0.3 - 0.2));
	old.average_pay = 0.1;
	CHECK(near(benefits_for(usual(), old).of(TOP_UP), 0.261 + 0.3 - 0.3));
	old.pension = 0.6;
	CHECK_EQUAL(benefits_for(usual(), old).of(TOP_UP), 0.0);
	benefit_home pair = housed(0, 2);
	pair.pension = 0.2;
	CHECK(near(benefits_for(usual(), pair).of(TOP_UP), 0.398 + 0.3 - 0.2));
	CHECK_EQUAL(benefits_for(usual(), housed(1, 1)).of(TOP_UP), 0.0);
	CHECK_EQUAL(benefits_for(usual(), housed(0, 1, 1)).of(TOP_UP), 0.0);
}

TEST("benefits: nothing is paid when they are off, and each can be switched off alone")
{
	benefit_home family = housed(1, 0, 2);
	family.lost_job = 1;
	for (const benefit_home& home : { family, housed(0, 2) })
	{
		benefit_sums off = benefits_for(benefit_settings(), home);
		CHECK_EQUAL(off.total(), 0.0);
		CHECK_EQUAL(off.clawed_back, 0.0);
	}
	for (benefit which : { LOW, CHILD, LOST, TOP_UP })
	{
		benefit_settings benefits = usual();
		bool benefit_settings::* const SWITCHES[] = { &benefit_settings::low_pay, &benefit_settings::child, &benefit_settings::lost_job,
			&benefit_settings::pension_top_up };
		benefits.*SWITCHES[(size_t)which] = false;
		const benefit_home& home = which == TOP_UP ? housed(0, 1) : family;
		CHECK(benefits_for(usual(), home).of(which) > 0);
		CHECK_EQUAL(benefits_for(benefits, home).of(which), 0.0);
	}
}

TEST("benefits: what a government orders changes the full rate, before anything is taken off")
{
	orders ordered;
	ordered.benefits[(size_t)LOW].extra = 0.022;
	CHECK(near(benefits_for(usual(), housed(1), ordered).of(LOW), 0.429));
	benefit_home earning = housed(1);
	earning.average_pay = 0.76; //0.418 comes off, which the rise brings back within reach
	CHECK_EQUAL(benefits_for(usual(), earning).of(LOW), 0.0);
	CHECK(near(benefits_for(usual(), earning, ordered).of(LOW), 0.429 - 0.418));
	CHECK_EQUAL(benefits_for(usual(), housed(0, 1), ordered).of(LOW), 0.0); //nothing for a home that could not claim

	ordered = orders();
	benefit_home family = housed(1, 0, 1);
	family.lost_job = 1;
	for (benefit which : { LOW, CHILD, LOST, TOP_UP }) ordered.benefits[(size_t)which] = { 2, 0.01 };
	benefit_sums sums = benefits_for(usual(), family, ordered);
	CHECK(near(sums.of(CHILD), 0.07));
	CHECK(near(sums.of(LOST), 0.22));
	CHECK(near(sums.of(LOW), (0.107 + 0.077 + 0.3) * 2 + 0.01 - 0.22));
	CHECK(near(benefits_for(usual(), housed(0, 1), ordered).of(TOP_UP), 0.261 * 2 + 0.01 + 0.3));
	CHECK_EQUAL(benefits_for(usual(), housed(2), ordered).of(LOST), 0.0); //nobody there lost a job
	for (benefit which : { LOW, CHILD, LOST, TOP_UP }) ordered.benefits[(size_t)which] = { 0, -1 };
	CHECK_EQUAL(benefits_for(usual(), family, ordered).total(), 0.0); //never below nothing
	ordered.benefits[(size_t)LOW] = { 1, 5 };
	CHECK_EQUAL(benefits_for(benefit_settings(), family, ordered).total(), 0.0); //off is off
}

namespace
{
	const std::vector<std::pair<std::string, std::string>> ORDER_CHANGES = {
		{ "government.low_pay_at", "1" }, { "government.low_pay_extra", "0.031" }, { "government.child_at", "2" },
		{ "government.child_extra", "0.032" }, { "government.lost_job_at", "3" }, { "government.lost_job_extra", "-0.033" },
		{ "government.pension_top_up_at", "1" }, { "government.pension_top_up_extra", "0.034" },
	};
}

TEST("benefits: what a government is to do with them is saved with them, and not with the government")
{
	survives(ORDER_CHANGES);
	scenario_editor editor;
	editor.start(scenario());
	std::ostringstream out;
	for (const char* command : { "set government.low_pay_at 4", "set government.child_extra nan", "set government.lost_job_extra 101" })
	{
		if (run_command(editor, command, out).empty()) CHECK_EQUAL(command, "refused");
	}
	CHECK_EQUAL(run_command(editor, "set government.low_pay_at 2", out), "");
	std::string bytes = bytes_of(editor.town());
	CHECK(bytes.find("BENE") != std::string::npos);
	CHECK(bytes.find("GOVT") == std::string::npos);
}

TEST("benefits: the rules raise each at its level, and drop it when the level eases")
{
	government_settings settings;
	settings.model = government_model::RULES;
	settings.eases_after = 2;
	settings.benefit_at[(size_t)LOW] = 1;
	settings.benefit_at[(size_t)CHILD] = 2;
	settings.benefit_extra[(size_t)CHILD] = 0.01;
	RuleGovernment government(settings);
	situation today;
	today.people = 1000;
	auto extra = [&](benefit which) { return government.decide(today).benefits[(size_t)which].extra; };
	CHECK_EQUAL(extra(LOW), 0.0);
	today.cases_this_week = 3; //level 2 needs 6
	CHECK_EQUAL(extra(LOW), 0.022);
	CHECK_EQUAL(extra(CHILD), 0.0);
	today.cases_this_week = 6;
	CHECK_EQUAL(extra(CHILD), 0.01);
	today.cases_this_week = 0;
	CHECK_EQUAL(extra(CHILD), 0.01); //one quiet day of two
	CHECK_EQUAL(extra(CHILD), 0.0);
	CHECK_EQUAL(extra(LOW), 0.022); //still level 1
	CHECK_EQUAL(extra(LOW), 0.0);
	CHECK(government.decide(today).benefits[(size_t)LOST] == benefit_order());
}

namespace
{
	// Orders a rise in low pay help on days 1 and 2 of the run only, and notes what it is told benefits cost.
	struct Raises : Government
	{
		double by;
		std::vector<double>* told;
		Raises(double extra, std::vector<double>* costs) : by(extra), told(costs) {}
		orders decide(const situation& today) override
		{
			if (told != nullptr) told->push_back(today.benefit_cost);
			orders now;
			if (today.day == 1 || today.day == 2) now.benefits[(size_t)benefit::LOW_PAY].extra = by;
			return now;
		}
	};

	struct run
	{
		std::vector<double> paid, told, trust; // at each midnight
	};

	run four_days(double extra, bool benefits)
	{
		scenario_editor editor;
		editor.start(scenario());
		std::ostringstream out;
		for (const char* command : { "fill house 0 0 5 9", "place work 9 5 staff=40 capacity=40", "place hospital 15 5 staff=9 capacity=2",
			"set government rules", "set money.budgets on", "set approval on", "set approval.money off", "set approval.trust_reversal 0.05", "set approval.trust_steady 0.01",
			"set approval.trust_days 2" }) //money off, so that only what trust goes by could move these
		{
			CHECK_EQUAL(run_command(editor, command, out), "");
		}
		run result;
		simulation_options options;
		options.seed = 17;
		options.town = editor.town();
		options.town.people = 200;
		options.town.disease.infection_chance = 0;
		options.town.benefits.on = benefits;
		options.government = [&](const government_settings&) { return std::make_unique<Raises>(extra, &result.told); };
		Simulation simulation(options);
		simulation.infection->start_them_off({});
		simulation.agents[0]->set_infection_state(Agent::infection_state::SUCEPTIBLE);
		for (uint32_t minute = 0; minute <= 4 * 1440; minute++)
		{
			simulation.step();
			if (minute == 0 || minute % 1440 != 0) continue;
			result.paid.push_back(simulation.money->today().benefit);
			result.trust.push_back(simulation.approval->summary().parts[(size_t)approval_part::TRUST]);
		}
		return result;
	}
}

TEST("benefits: a government's change is first paid the next midnight, and costs it no trust")
{
	run same = four_days(0, true), raised = four_days(0.05, true);
	CHECK_EQUAL(raised.paid.size(), 4u);
	CHECK(same.paid[0] > 0);
	//ordered at the start of days 1 and 2, so paid at the midnights that end them
	CHECK_EQUAL(raised.paid[0], same.paid[0]);
	CHECK(raised.paid[1] > same.paid[1] + 1);
	CHECK(raised.paid[2] > same.paid[2] + 1);
	CHECK(raised.paid[3] < same.paid[3] + 0.5);
	CHECK(raised.trust == same.trust);
	CHECK(same.trust.back() > same.trust.front()); //which was moving all the while

	//and it is told what the day that ended cost
	CHECK_EQUAL(raised.told.size(), 5u);
	CHECK_EQUAL(raised.told[0], 0.0);
	for (size_t day = 1; day < raised.told.size(); day++) CHECK_EQUAL(raised.told[day], raised.paid[day - 1]);
	for (double cost : four_days(0.05, false).told) CHECK_EQUAL(cost, 0.0);
}
