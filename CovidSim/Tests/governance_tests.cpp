#include "harness.h"

#include "Editor.h"
#include "EditorCommands.h"
#include "Scenario.h"

#include <sstream>

// What a government can do about an epidemic: the levels it declares, what each closes or asks of people, and whether
// the disease takes any notice.

using harness::temp_file;

namespace
{
	std::string contents_of(const std::string& path)
	{
		std::ifstream in(path, std::ios::binary);
		return { std::istreambuf_iterator<char>(in), {} };
	}
}

TEST("governance: a town has no government unless it is given one")
{
	scenario town;
	CHECK(town.government.model == government_model::NONE);
	CHECK(describe_scenario(town).find("government = none\n") != std::string::npos);
}

TEST("governance: every setting survives being saved and opened")
{
	scenario town;
	const std::vector<std::pair<std::string, std::string>> changes = {
		{ "government", "rules" },
		{ "government.cases_for_level", "0.002,0.004,0.02" },
		{ "government.beds_for_level", "0.2,0.3,0.4" },
		{ "government.eases_after", "9" },
		{ "government.masks_at", "2" },
		{ "government.ppe_at", "3" },
		{ "government.shut_hospitality_at", "1" },
		{ "government.no_mixing_at", "0" },
		{ "government.shut_shops_at", "2" },
		{ "government.shut_schools_at", "1" },
		{ "government.work_from_home_at", "2" },
		{ "government.stay_at_home_at", "0" },
		{ "government.compliance", "0.71" },
		{ "government.testing_finds", "0.72" },
		{ "government.key_workers", "0.73" },
		{ "government.mask_protects_others", "0.74" },
		{ "government.mask_protects_wearer", "0.75" },
		{ "government.ppe_protects", "0.76" },
		{ "government.ppe_stock", "11.5" },
		{ "government.ppe_a_day", "1.25" },
		{ "government.ppe_arrives_after", "12" },
		{ "government.vaccine_ready", "13" },
		{ "government.vaccine_a_day", "0.077" },
		{ "government.vaccine_uptake", "0.78" },
		{ "government.vaccine_against_catching", "0.79" },
		{ "government.vaccine_against_illness", "0.81" },
		{ "government.vaccine_takes", "14" },
	};
	for (auto& [name, value] : changes) CHECK_EQUAL(change_scenario(town, name, value), "");

	std::string path = temp_file("covidsim_government.cvsn");
	CHECK_EQUAL(save_scenario(town, path), "");
	scenario loaded;
	CHECK_EQUAL(load_scenario(loaded, path), "");
	CHECK(loaded == town);
	//by name as well, so that no two settings share a place
	for (auto& [name, value] : changes)
	{
		if (describe_scenario(loaded).find(name + " = " + value + "\n") == std::string::npos) CHECK_EQUAL(name, value);
	}
	std::filesystem::remove(path);
}

TEST("governance: the government's part of a file does not change by accident")
{
	// Settings may be added at the end of the section, as long as files without them still load. Nothing already
	// there may move without a higher format version.
	std::string path = temp_file("covidsim_government_layout.cvsn");
	scenario town;
	save_scenario(town, path);
	std::string without = contents_of(path);
	CHECK(without.find("GOVT") == std::string::npos); // a town with nothing to say about it says nothing, as before

	town.government.model = government_model::RULES;
	save_scenario(town, path);
	std::string with = contents_of(path);
	CHECK(with.find("GOVT") != std::string::npos);
	unsigned int hash = 2166136261u;
	for (size_t i = with.find("GOVT"); i < with.size(); i++) hash = (hash ^ (unsigned char)with[i]) * 16777619u;
	CHECK_EQUAL(with.size() - without.size(), 179u);
	CHECK_EQUAL(hash, 2037289535u);
	std::filesystem::remove(path);
}

TEST("governance: the editor sets it, undoes it and writes it into a script")
{
	scenario_editor editor;
	editor.start(scenario());
	std::ostringstream out;
	CHECK_EQUAL(run_command(editor, "set government rules", out), "");
	CHECK_EQUAL(run_command(editor, "set government.shut_schools_at 1", out), "");
	CHECK_EQUAL(run_command(editor, "set government.cases_for_level 0.01,0.02,0.03", out), "");
	CHECK(editor.town().government.model == government_model::RULES);
	CHECK_EQUAL(editor.town().government.measure_at[(size_t)measure::SHUT_SCHOOLS], 1u);

	scenario_editor copy;
	copy.start(scenario());
	std::istringstream script(write_script(editor.town()));
	for (std::string line; std::getline(script, line);) CHECK_EQUAL(run_command(copy, line, out), "");
	CHECK(copy.town() == editor.town());

	CHECK_EQUAL(run_command(editor, "undo", out), "");
	CHECK_EQUAL(run_command(editor, "undo", out), "");
	CHECK_EQUAL(run_command(editor, "undo", out), "");
	CHECK(editor.town().government == government_settings());
}

TEST("governance: settings that make no sense are refused")
{
	scenario_editor editor;
	editor.start(scenario());
	std::ostringstream out;
	for (const char* nonsense : {
		"set government anarchy",
		"set government.shut_schools_at 4",               // there are only three levels
		"set government.cases_for_level 0.1,0.05,0.2",    // a stricter level cannot need fewer cases
		"set government.cases_for_level 0.1,0.2",         // and every level needs its figure
		"set government.beds_for_level -1,0.2,0.3",
		"set government.compliance 1.5",
		"set government.testing_finds -0.1",
		"set government.ppe_protects 2",
		"set government.ppe_stock -5",
		"set government.vaccine_a_day nan",
		"set government.vaccine_uptake 7" })
	{
		if (run_command(editor, nonsense, out).empty()) CHECK_EQUAL(nonsense, "refused");
	}
	CHECK(editor.town().government == government_settings());
}
