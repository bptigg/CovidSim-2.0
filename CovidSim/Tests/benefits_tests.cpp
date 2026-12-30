#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>

#include "harness.h"

#include "Benefits.h"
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
