#include <cstdlib>
#include <fstream>
#include <random>
#include <sstream>

#include "harness.h"

#include "Editor.h"
#include "EditorCommands.h"
#include "Scenario.h"

using harness::temp_file;

namespace
{
	using B = building_type;
	using T = transport_type;

	// Three stations in a row with a bus line through them all, and a pub.
	scenario_editor small_town()
	{
		scenario_editor editor;
		editor.start(scenario());
		editor.place(B::PUB, 5, 6);
		editor.place_station(1, 1, { T::BUS });
		editor.place_station(10, 1, { T::BUS, T::TRAIN });
		editor.place_station(20, 1, { T::BUS });
		scenario_line line;
		line.name = "Number 7";
		editor.add_line(line);
		for (uint32_t x : { 1, 10, 20 }) editor.add_stop("Number 7", x, 1);
		return editor;
	}

	std::string all(scenario_editor& editor, const std::vector<std::string>& commands)
	{
		std::ostringstream out;
		for (auto& command : commands)
		{
			std::string problem = run_command(editor, command, out);
			if (!problem.empty()) return command + ": " + problem;
		}
		return out.str();
	}

	bool contains(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }
}

TEST("editor: a new building gets the usual capacity for its size")
{
	scenario_editor editor;
	editor.start(scenario());
	place_details large;
	large.size = building_size::LARGE;
	CHECK_EQUAL(editor.place(B::PUB, 3, 4, large), "");
	CHECK_EQUAL(editor.town().buildings.size(), 1u);
	if (editor.town().buildings.empty()) return;
	CHECK_EQUAL(editor.town().buildings[0].capacity, 120u);
	CHECK_EQUAL(editor.town().buildings[0].x, 3u);
	CHECK_EQUAL(editor.town().buildings[0].y, 4u);
}

TEST("editor: a square holds one thing")
{
	scenario_editor editor = small_town();
	CHECK_EQUAL(editor.place(B::CAFE, 5, 6), "");
	CHECK_EQUAL(editor.town().buildings.size(), 1u);
	CHECK(!editor.town().buildings.empty() && editor.town().buildings[0].type == B::CAFE);
	CHECK(!editor.place(B::CAFE, 1, 1).empty());           // a station is there
	CHECK(!editor.place_station(5, 6, { T::BUS }).empty()); // a building is there

	scenario town = editor.town();
	if (town.buildings.empty()) return;
	town.buildings.push_back(town.buildings[0]);
	CHECK(!check_scenario(town).empty());
}

TEST("editor: filling an area covers it but leaves stations alone")
{
	scenario_editor editor = small_town();
	CHECK_EQUAL(editor.fill(B::HOUSE, { 12, 3, 0, 0 }), ""); // corners in the awkward order
	CHECK_EQUAL(editor.town().buildings.size(), 13u * 4u - 2u + 1u);
	CHECK_EQUAL(editor.town().stations.size(), 3u);
	CHECK(!editor.fill(B::HOUSE, { 0, 0, 40, 0 }).empty()); // 40 is outside
}

TEST("editor: details change without touching anything else")
{
	scenario_editor editor = small_town();
	place_details hours;
	hours.opens = 660;
	hours.closes = 1380;
	hours.staff = 9;
	CHECK_EQUAL(editor.change(5, 6, hours), "");
	if (editor.town().buildings.empty()) { CHECK(false); return; }
	CHECK_EQUAL(editor.town().buildings[0].opens, 660u);
	CHECK_EQUAL(editor.town().buildings[0].staff, 9u);
	CHECK_EQUAL(editor.town().buildings[0].capacity, 60u);
	CHECK(!editor.change(30, 30, hours).empty()); // nothing there
	CHECK(!editor.change(1, 1, hours).empty());   // stations have no opening hours
	place_details staff;
	staff.staff = 4;
	CHECK_EQUAL(editor.change(1, 1, staff), "");
	CHECK_EQUAL(editor.town().stations[0].staff, 4u);
}

TEST("editor: clearing a station keeps every line's other stops right")
{
	scenario_editor editor = small_town();
	CHECK_EQUAL(editor.clear({ 1, 1, 1, 1 }), "");
	CHECK_EQUAL(editor.town().stations.size(), 2u);
	CHECK_EQUAL(editor.town().lines.size(), 1u);
	if (editor.town().lines.empty() || editor.town().lines[0].stops.size() != 2) { CHECK(false); return; }
	auto& town = editor.town();
	CHECK_EQUAL(town.stations[town.lines[0].stops[0]].x, 10u);
	CHECK_EQUAL(town.stations[town.lines[0].stops[1]].x, 20u);
	CHECK(!editor.clear({ 30, 30, 31, 31 }).empty()); // nothing to clear
}

TEST("editor: lines only stop where they can")
{
	scenario_editor editor = small_town();
	scenario_line train;
	train.name = "Express";
	train.type = T::TRAIN;
	CHECK_EQUAL(editor.add_line(train), "");
	CHECK_EQUAL(editor.add_stop("Express", 10, 1), "");
	CHECK(!editor.add_stop("Express", 1, 1).empty());   // buses only
	CHECK(!editor.add_stop("Express", 5, 6).empty());   // a pub
	CHECK(!editor.add_stop("Expres", 10, 1).empty());   // no such line
	CHECK(!editor.add_line(train).empty());             // name taken
	train.name = "";
	CHECK(!editor.add_line(train).empty());
	CHECK(!editor.rename_line("Express", "Number 7").empty());
	CHECK_EQUAL(editor.rename_line("Express", "Fast"), "");
	CHECK_EQUAL(editor.town().lines.size(), 2u);
	CHECK(!editor.place_station(10, 1, { T::BUS }).empty()); // the train line still stops here
	CHECK_EQUAL(editor.remove_line("Fast"), "");
	CHECK_EQUAL(editor.place_station(10, 1, { T::BUS }), "");
}

TEST("editor: stops can be put in and taken out in the middle of a line")
{
	scenario_editor editor = small_town();
	CHECK_EQUAL(editor.remove_stop("Number 7", 2), "");
	CHECK_EQUAL(editor.add_stop("Number 7", 10, 1, 1), "");
	if (editor.town().lines.empty()) { CHECK(false); return; }
	CHECK(editor.town().lines[0].stops == (std::vector<uint32_t>{ 1, 0, 2 }));
	for (size_t position : { 0, 4 }) CHECK(!editor.remove_stop("Number 7", position).empty());
	CHECK(!editor.add_stop("Number 7", 10, 1, 5).empty());
}

TEST("editor: every change can be undone and redone")
{
	scenario_editor editor;
	editor.start(scenario());
	CHECK(!editor.undo().empty());
	std::vector<scenario> history = { editor.town() };
	scenario_line line;
	line.name = "A";
	std::vector<std::function<std::string()>> changes = {
		[&] { return editor.set("people", "900"); },
		[&] { return editor.place(B::PARK, 1, 2); },
		[&] { return editor.fill(B::HOUSE, { 5, 5, 9, 9 }); },
		[&] { return editor.place_station(2, 2, { T::BUS }); },
		[&] { return editor.add_line(line); },
		[&] { return editor.add_stop("A", 2, 2); },
		[&] { return editor.set_loop("A", true); },
		[&] { return editor.clear({ 0, 0, 39, 39 }); },
	};
	for (auto& change : changes)
	{
		CHECK_EQUAL(change(), "");
		CHECK(!(editor.town() == history.back()));
		history.push_back(editor.town());
	}
	CHECK(!editor.place(B::PARK, 99, 99).empty()); // a refused change is not a step
	for (size_t i = history.size() - 1; i-- > 0;) { CHECK_EQUAL(editor.undo(), ""); CHECK(editor.town() == history[i]); }
	for (size_t i = 1; i < history.size(); i++) { CHECK_EQUAL(editor.redo(), ""); CHECK(editor.town() == history[i]); }
	CHECK(!editor.redo().empty());
	editor.undo();
	editor.place(B::PUB, 30, 30);
	CHECK(!editor.redo().empty()); // a new change replaces what was undone
}

TEST("editor: the grid cannot shrink past what is on it")
{
	scenario_editor editor = small_town();
	CHECK(!editor.set("grid_size", "15").empty());
	CHECK_EQUAL(editor.set("grid_size", "21"), "");
}

TEST("editor: it knows when there is something to save")
{
	std::string path = temp_file("covidsim_editor.cvsn");
	scenario_editor editor;
	editor.start(scenario());
	CHECK(!editor.unsaved());
	editor.place(B::PUB, 1, 1);
	CHECK(editor.unsaved());
	CHECK_EQUAL(editor.save(path), "");
	CHECK(!editor.unsaved());
	CHECK_EQUAL(editor.filepath(), path);
	editor.undo();
	CHECK(editor.unsaved());

	scenario_editor other;
	CHECK_EQUAL(other.open(path), "");
	CHECK_EQUAL(other.town().buildings.size(), 1u);
	CHECK(!other.unsaved());
	CHECK(!other.open(temp_file("covidsim_missing.cvsn")).empty());
	CHECK_EQUAL(other.town().buildings.size(), 1u); // a failed open leaves the town alone
	std::filesystem::remove(path);
}

TEST("editor: every type has a name that finds it again")
{
	for (int i = 0; i < (int)B::COUNT; i++) { B type{}; CHECK(find_type(type_name((B)i), type) && (int)type == i); }
	for (int i = 0; i < (int)T::COUNT; i++) { T type{}; CHECK(find_type(type_name((T)i), type) && (int)type == i); }
	for (int i = 0; i < (int)building_size::COUNT; i++) { building_size size{}; CHECK(find_type(type_name((building_size)i), size) && (int)size == i); }
}

TEST("commands: a town can be built by typing")
{
	scenario_editor editor;
	editor.start(scenario());
	std::string answer = all(editor, {
		"set name \"Little Whinging\"",
		"  place pub 10 12 large staff=8 hours=11:00-23:30   # the local",
		"",
		"fill house 0 0 4 4 small",
		"station 20 20 bus,train capacity=300",
		"station 30 20 bus",
		"line \"Night bus\" bus colour=ff8000 loop",
		"stop \"Night bus\" 20 20",
		"stop \"Night bus\" 30 20 1",
	});
	CHECK_EQUAL(editor.town().name, "Little Whinging");
	CHECK_EQUAL(editor.town().buildings.size(), 26u);
	CHECK_EQUAL(editor.town().stations.size(), 2u);
	if (editor.town().buildings.empty() || editor.town().lines.empty()) { std::cout << "    " << answer << "\n"; CHECK(false); return; }
	CHECK(editor.town().buildings[0] == (scenario_building{ B::PUB, building_size::LARGE, 10, 12, 8, 120, 660, 1410 }));
	CHECK(editor.town().lines[0] == (scenario_line{ "Night bus", T::BUS, 255, 128, 0, true, { 1, 0 } }));
}

TEST("commands: mistakes are explained and change nothing")
{
	scenario_editor editor = small_town();
	scenario before = editor.town();
	std::ostringstream out;
	for (std::string mistake : { "plcae pub 1 2", "place", "place pbu 1 2", "place pub one 2", "place pub 1", "place pub 1 2 3", "place pub 2 2 huge",
		"place pub 2 2 staff=-1", "place pub 2 2 hours=25:00-26:00", "place pub 2 2 hours=9-5", "place pub 2 2 size", "place pub 4294967297 1", "station 3 3 tram",
		"station 3 3 bus,", "line X bus colour=red", "stop \"Number 7\" 1 1 0", "stop \"Number 7", "loop \"Number 7\" maybe", "set people", "set people many", "map 50 50 5 5", "undo now" })
	{
		std::string problem = run_command(editor, mistake, out);
		if (problem.empty()) CHECK_EQUAL(mistake, "refused");
	}
	CHECK(editor.town() == before);
	CHECK(contains(run_command(editor, "plcae pub 1 2", out), "plcae"));
}

TEST("commands: a script rebuilds exactly the same town")
{
	scenario_editor editor = small_town();
	all(editor, { "set name \"The \\\"Old\\\" \\\\ # town\"", "set data.adult_medical \"\"", "disease flu", "set disease.infection_chance 0.00012345678901",
		"fill house 0 10 3 12", "change 0 10 hours=00:00-24:00 capacity=1", "line \"\\\"L\\\"\" train colour=010203", "stop \"\\\"L\\\"\" 10 1", "set grid_size 60", "place arena 59 59" });
	CHECK_EQUAL(editor.town().grid_size, 60u);
	scenario_editor copy;
	copy.start(scenario());
	std::istringstream script(write_script(editor.town()));
	std::ostringstream out;
	for (std::string line; std::getline(script, line);) CHECK_EQUAL(run_command(copy, line, out), "");
	CHECK(copy.town() == editor.town());
}

TEST("commands: a script works for diseases slower or faster than the usual one")
{
	for (auto [shortest, longest] : { std::pair{ 9000u, 9500u }, std::pair{ 10u, 20u } })
	{
		scenario town;
		town.disease.latent_min = shortest;
		town.disease.latent_max = longest;
		scenario_editor copy;
		copy.start(scenario());
		std::istringstream script(write_script(town));
		std::ostringstream out;
		for (std::string line; std::getline(script, line);) CHECK_EQUAL(run_command(copy, line, out), "");
		CHECK(copy.town() == town);
	}
}

TEST("editor: names cannot contain line breaks")
{
	scenario_editor editor = small_town();
	CHECK(!editor.set("name", "two\nlines").empty());
	CHECK(!editor.rename_line("Number 7", "two\nlines").empty());
}

TEST("commands: random editing never breaks a town, its undo, its map or its script")
{
	std::mt19937 random(1);
	auto pick = [&](int limit) { return (uint32_t)(random() % limit); };
	scenario_editor editor;
	editor.start(scenario());
	editor.set("grid_size", "12"); // small, so that things often collide
	std::ostringstream out;
	int worked = 0;
	for (int i = 0; i < 4000; i++)
	{
		std::string a = std::to_string(pick(13)), b = std::to_string(pick(13)), c = std::to_string(pick(13)), d = std::to_string(pick(13));
		std::string type = type_name((B)pick((int)B::COUNT)), transport = type_name((T)pick(4)), name = std::to_string(pick(4));
		std::vector<std::string> commands = {
			"place " + type + " " + a + " " + b, "fill " + type + " " + a + " " + b + " " + c + " " + d + " small", "clear " + a + " " + b,
			"clear " + a + " " + b + " " + c + " " + d, "station " + a + " " + b + " " + transport, "station " + a + " " + b + " bus,train",
			"line " + name + " " + transport, "stop " + name + " " + a + " " + b, "stop " + name + " " + a + " " + b + " " + c,
			"remove-stop " + name + " " + a, "remove-line " + name, "loop " + name + " on", "change " + a + " " + b + " staff=" + c, "undo", "redo" };
		scenario before = editor.town();
		if (run_command(editor, commands[pick((int)commands.size())], out).empty()) worked++;
		else CHECK(editor.town() == before);
		CHECK_EQUAL(check_scenario(editor.town()), "");
		run_command(editor, "map", out);
		if (i % 100 == 0)
		{
			scenario_editor copy;
			copy.start(scenario());
			std::istringstream script(write_script(editor.town()));
			for (std::string line; std::getline(script, line);) CHECK_EQUAL(run_command(copy, line, out), "");
			CHECK(copy.town() == editor.town());
		}
	}
	CHECK(worked > 1000);
}

TEST("map: it is drawn with north up and lines between the stations")
{
	scenario_editor editor;
	editor.start(scenario());
	all(editor, { "place house 0 0", "place pub 2 1", "station 1 3 bus", "station 6 3 bus,train", "station 6 0 bus",
		"line A bus", "stop A 1 3", "stop A 6 3", "stop A 6 0" });
	CHECK_EQUAL(draw_map(editor.town(), { 0, 0, 7, 3 }),
		"3 .B----X.\n"
		"2 ......|.\n"
		"1 ..b...|.\n"
		"0 h.....B.\n"
		"  0    5\n");
}

TEST("map: big towns are shrunk to fit and nothing important disappears")
{
	scenario_editor editor;
	editor.start(scenario());
	all(editor, { "set grid_size 1000", "station 777 333 train", "place hospital 5 990", "fill house 100 100 109 109" });
	std::string map = draw_map(editor.town(), { 0, 0, 999, 999 }, 100);
	CHECK(contains(map, "T") && contains(map, "+") && contains(map, "h"));
	std::istringstream lines(map);
	size_t widest = 0;
	for (std::string line; std::getline(lines, line);) widest = std::max(widest, line.size());
	CHECK(widest > 60);
	CHECK(widest <= 110);
}

TEST("cvsn: a script makes a file, and mistakes stop it before saving")
{
	std::string script = temp_file("covidsim_script.txt"), town_file = temp_file("covidsim_scripted.cvsn"), out = temp_file("covidsim_out.txt");
	auto run = [&](const std::string& commands)
	{
		std::ofstream(script) << commands;
		std::string command = std::string("\"") + CVSN_EXE + "\" edit \"" + town_file + "\" < \"" + script + "\" > \"" + out + "\" 2>&1";
#ifdef _WIN32
		command = "\"" + command + "\"";
#endif
		int code = std::system(command.c_str());
		std::ifstream file(out);
		return std::make_pair(code == 0, std::string{ std::istreambuf_iterator<char>(file), {} });
	};
	std::filesystem::remove(town_file);
	auto [worked, text] = run("place pub 1 1\nsave\n");
	CHECK(worked);
	scenario town;
	CHECK_EQUAL(load_scenario(town, town_file), "");
	CHECK_EQUAL(town.buildings.size(), 1u);

	auto [mistake_worked, mistake] = run("place cafe 2 2\nplace pbu 3 3\nsave\n");
	CHECK(!mistake_worked);
	CHECK(contains(mistake, "line 2"));
	auto [forgot_worked, forgot] = run("place cafe 2 2\n");
	CHECK(!forgot_worked);
	CHECK(contains(forgot, "not saved"));
	CHECK_EQUAL(load_scenario(town, town_file), "");
	CHECK_EQUAL(town.buildings.size(), 1u);
	for (auto& path : { script, town_file, out }) std::filesystem::remove(path);
}
