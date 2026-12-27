#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <sstream>

#include "harness.h"

#include "Editor.h"
#include "EditorCommands.h"
#include "Scenario.h"

using harness::temp_file;

TEST("approval: every setting survives being saved, opened, scripted and undone")
{
	const std::vector<std::pair<std::string, std::string>> changes = {
		{ "approval.trust", "off" }, { "approval.worry", "off" }, { "approval.patience", "off" }, { "approval.money", "off" }, { "approval.fairness", "off" },
		{ "approval.usual", "0.45" }, { "approval.spread", "0.11" }, { "approval.drift", "0.9" }, { "approval.lopsided", "0.62" },
		{ "approval.trust_reversal", "0.12" }, { "approval.trust_steady", "0.13" }, { "approval.trust_days", "15" },
		{ "approval.trust_no_bed_close", "0.16" }, { "approval.trust_no_bed_town", "0.17" }, { "approval.worry_seen", "0.18" },
		{ "approval.worry_cases", "0.19" }, { "approval.worry_at", "0.21" }, { "approval.worry_close", "0.22" },
		{ "approval.patience_restricted", "0.23" }, { "approval.money_lost", "0.24" }, { "approval.money_covered", "0.25" },
		{ "approval.fairness_hit", "0.26" }, { "approval.fairness_days", "27" }, { "approval.mix", "0.28" },
		{ "approval.by_approval", "0.1,0.2,0.3,0.4" }, { "approval.by_worry", "0.5,0.6,0.7,0.8" },
		{ "money.furlough", "0.29" }, { "money.hardship_fades", "0.31" }, { "approval", "on" },
	};
	scenario_editor editor;
	editor.start(scenario());
	std::ostringstream out;
	for (auto& [name, value] : changes) CHECK_EQUAL(run_command(editor, "set " + name + " " + value, out), "");

	std::string path = temp_file("covidsim_approval.cvsn");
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

TEST("approval: a town that says nothing about it has the file it always had")
{
	std::string path = temp_file("covidsim_approval_layout.cvsn");
	auto bytes = [&](const scenario& town)
	{
		CHECK_EQUAL(save_scenario(town, path), "");
		std::ifstream file(path, std::ios::binary);
		return std::string{ std::istreambuf_iterator<char>(file), {} };
	};
	scenario town;
	std::string without = bytes(town);
	CHECK(without.find("APRV") == std::string::npos);
	town.approval.on = true;
	std::string with = bytes(town);
	CHECK(with.find("APRV") != std::string::npos);
	//tag and length, on, five parts, four choices twice over, 17 reals and 2 whole numbers, two reals for money
	CHECK_EQUAL(with.size() - without.size(), 8u + 1u + 6u + 1u + 64u + 17u * 8u + 2u * 4u + 16u);
	std::filesystem::remove(path);
}

TEST("approval: settings that make no sense are refused")
{
	scenario_editor editor;
	editor.start(scenario());
	std::ostringstream out;
	for (const char* nonsense : { "set approval maybe", "set approval.usual 1.5", "set approval.drift -0.1", "set approval.worry_at 0", "set approval.mix nan",
		"set approval.by_worry 1,2,3", "set approval.by_approval 0,0,0,-1", "set approval.trust_days 0", "set money.furlough 2" })
	{
		if (run_command(editor, nonsense, out).empty()) CHECK_EQUAL(nonsense, "refused");
	}
	CHECK(editor.town() == scenario());

	//these depend on each other, so they matter only once it is on
	CHECK_EQUAL(run_command(editor, "set approval on", out), "");
	CHECK(!run_command(editor, "set approval.usual 0.9", out).empty());
	CHECK(!run_command(editor, "set approval.drift 0.04", out).empty()); //too weak for how hard everything pushes
	CHECK_EQUAL(run_command(editor, "set approval.lopsided 0.5", out), "");
	CHECK_EQUAL(run_command(editor, "set approval.drift 0.04", out), "");
}
