#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>

#include "harness.h"

#include "Editor.h"
#include "EditorCommands.h"
#include "Scenario.h"

namespace
{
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
