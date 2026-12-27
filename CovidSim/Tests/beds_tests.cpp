#include <fstream>
#include <iterator>
#include <sstream>

#include "harness.h"

#include "Editor.h"
#include "EditorCommands.h"
#include "Simulation.h"

using harness::temp_file;

namespace
{
	using B = building_type;

	scenario town_from(const std::vector<std::string>& commands, uint32_t people)
	{
		scenario_editor editor;
		editor.start(scenario());
		std::ostringstream out;
		for (auto& command : commands)
		{
			std::string problem = run_command(editor, command, out);
			if (!problem.empty()) std::cout << "    the test's own town is wrong: " << command << ": " << problem << "\n";
		}
		scenario town = editor.town();
		town.people = people;
		return town;
	}

	std::string saved(const scenario& town)
	{
		std::string path = temp_file("covidsim_beds.cvsn");
		CHECK_EQUAL(save_scenario(town, path), "");
		std::ifstream file(path, std::ios::binary);
		std::string bytes{ std::istreambuf_iterator<char>(file), {} };
		scenario loaded;
		CHECK_EQUAL(load_scenario(loaded, path), "");
		CHECK(loaded == town);
		file.close();
		std::filesystem::remove(path);
		return bytes;
	}
}

TEST("beds: a hospital's beds survive being saved, and a town that sets none has the file it always had")
{
	scenario town = town_from({ "fill house 0 0 3 3", "place hospital 9 9 beds=0", "place shop 6 6", "place hospital 12 9 beds=7" }, 40);
	std::string with = saved(town);
	CHECK(with.find("BEDS") != std::string::npos);
	town.buildings.back().beds = 0;
	std::string without = saved(town);
	CHECK(without.find("BEDS") == std::string::npos);
	CHECK_EQUAL(with.size() - without.size(), 20u); //tag, length, count, position, beds
}

TEST("beds: the editor sets them, undoes them, shows them and writes them into a script")
{
	scenario_editor editor;
	editor.start(scenario());
	std::ostringstream out;
	CHECK_EQUAL(run_command(editor, "place hospital 9 9 capacity=30 beds=12", out), "");
	CHECK_EQUAL(editor.town().buildings[0].beds, 12u);
	CHECK_EQUAL(run_command(editor, "look 9 9", out), "");
	CHECK(out.str().find(", beds 12") != std::string::npos);

	scenario_editor copy;
	copy.start(scenario());
	std::istringstream script(write_script(editor.town()));
	for (std::string line; std::getline(script, line);) CHECK_EQUAL(run_command(copy, line, out), "");
	CHECK(copy.town() == editor.town());

	CHECK_EQUAL(run_command(editor, "change 9 9 beds=5", out), "");
	CHECK_EQUAL(editor.town().buildings[0].beds, 5u);
	CHECK_EQUAL(editor.town().buildings[0].capacity, 30u);
	CHECK_EQUAL(run_command(editor, "undo", out), "");
	CHECK_EQUAL(editor.town().buildings[0].beds, 12u);
	CHECK_EQUAL(run_command(editor, "change 9 9 capacity=40", out), "");
	CHECK_EQUAL(editor.town().buildings[0].beds, 12u); //somebody chose twelve
	CHECK_EQUAL(run_command(editor, "change 9 9 beds=40", out), "");
	CHECK_EQUAL(run_command(editor, "change 9 9 capacity=50", out), "");
	CHECK_EQUAL(editor.town().buildings[0].beds, 50u); //as many as it holds, and still so
}

TEST("beds: only a hospital has any")
{
	scenario_editor editor;
	editor.start(scenario());
	std::ostringstream out;
	CHECK_EQUAL(run_command(editor, "place shop 5 5 beds=3", out), "Only a hospital has beds.");
	CHECK_EQUAL(run_command(editor, "station 6 6 bus beds=3", out), "Only a hospital has beds.");
	CHECK_EQUAL(run_command(editor, "place shop 5 5", out), "");
	CHECK_EQUAL(run_command(editor, "station 6 6 bus", out), "");
	CHECK_EQUAL(run_command(editor, "change 5 5 beds=3", out), "Only a hospital has beds.");
	CHECK_EQUAL(run_command(editor, "change 6 6 beds=3", out), "Only a hospital has beds.");
}
