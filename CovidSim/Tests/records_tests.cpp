// What a run writes down about itself, for the dashboard: run.csv, places.csv, infections.csv and events.csv.

#include <algorithm>
#include <cstdlib>
#include <sstream>

#include "harness.h"

#include "Editor.h"
#include "EditorCommands.h"
#include "Output.h"
#include "Simulation.h"

namespace
{
	namespace fs = std::filesystem;
	using lines = std::vector<std::string>;
	using files = std::map<std::string, lines>;

	files read_output(const fs::path& folder)
	{
		files found;
		if (!fs::exists(folder / "Output")) return found;
		for (auto& entry : fs::recursive_directory_iterator(folder / "Output"))
		{
			if (!entry.is_regular_file()) continue;
			std::ifstream file(entry.path());
			lines& all = found[entry.path().filename().string()];
			for (std::string line; std::getline(file, line);) all.push_back(line);
		}
		return found;
	}

	// Runs a town as the program does, with all that it writes down, and reads the files back.
	files run_of(const simulation_options& options, int minutes)
	{
		fs::path start = fs::current_path();
		fs::path folder = fs::temp_directory_path() / "covidsim_test_records";
		fs::remove_all(folder);
		fs::create_directories(folder);
		fs::current_path(folder);
		{
			Simulation simulation(options);
			output written(output::DATA::ON, output::DATA::ON, output::DATA::ON, output::DATA::ON, output::DATA::ON, output::DATA::ON,
				simulation.infection);
			if (simulation.governance != nullptr) written.add_governance(simulation.governance.get());
			written.add_run(simulation, options.town, options.seed);
			for (int minute = 0; minute < minutes; minute++)
			{
				simulation.step();
				written.record();
			}
			written.write_transport(simulation.transport.record(), options.town);
		}
		fs::current_path(start);
		files found = read_output(folder);
		fs::remove_all(folder);
		return found;
	}

	std::vector<std::string> cells(const std::string& line)
	{
		std::vector<std::string> all;
		std::istringstream in(line);
		for (std::string cell; std::getline(in, cell, ',');) all.push_back(cell);
		return all;
	}

	scenario from_commands(scenario_editor& editor, std::istream& commands)
	{
		std::ostringstream out;
		for (std::string line; std::getline(commands, line);)
		{
			if (!line.empty() && line.back() == '\r') line.pop_back();
			if (line == "save") continue; //the town is wanted here, not a file of it
			std::string problem = run_command(editor, line, out);
			if (!problem.empty()) CHECK_EQUAL(line + (": " + problem), "");
		}
		return editor.town();
	}

	// The market town with its police and prison, and a disease that gets about in days.
	scenario busy_town()
	{
		std::ifstream script(std::string(COVIDSIM_SCENARIOS) + "/market-town-prison.txt");
		CHECK(script.good());
		scenario_editor editor;
		editor.start(scenario());
		scenario town = from_commands(editor, script);
		town.disease.infection_chance = 6e-4;
		town.disease.latent_min = 360;
		town.disease.latent_max = 720;
		return town;
	}

	scenario small_place()
	{
		std::istringstream commands("fill house 0 0 4 4\nplace shop 8 8 staff=6\nplace hospital 12 12 staff=8 beds=5\n");
		scenario_editor editor;
		editor.start(scenario());
		scenario town = from_commands(editor, commands);
		town.people = 80;
		return town;
	}

	class masks_for_two_days : public Government
	{
	public:
		orders decide(const situation& today) override
		{
			orders now;
			now.level = today.day >= 1 ? 2 : 0;
			now.vaccinate = today.day >= 1; //but there is no vaccine before day 3
			now.in_force[(size_t)measure::MASKS] = today.day >= 2 && today.day < 4;
			return now;
		}
	};

	// Changes what is ordered of three benefits, and nothing else.
	class raises_benefits : public Government
	{
	public:
		orders decide(const situation& today) override
		{
			orders now;
			if (today.day >= 1)
			{
				now.benefits[(size_t)benefit::CHILD].extra = 0.1;
				if (today.day < 3) now.benefits[(size_t)benefit::LOW_PAY].extra = 0.022;
			}
			if (today.day >= 2) now.benefits[(size_t)benefit::LOST_JOB].times = 1.5;
			return now;
		}
	};
}

TEST("records: infections.csv has a line for every fall in suceptible, none of them an outsider")
{
	simulation_options options;
	options.town = busy_town();

	//an outbreak can die out, and Windows draws other numbers, so seeds are tried until one has got about
	bool got_about = false, on_a_ride = false;
	for (unsigned seed = 1; seed <= 12 && !(got_about && on_a_ride); seed++)
	{
		options.seed = seed;
		files found = run_of(options, 8 * 1440);

		const lines& caught = found["infections.csv"];
		CHECK(!caught.empty());
		if (caught.empty()) return;
		CHECK_EQUAL(caught[0], "minute,person,caught in,place,x,y");

		//everyone but the first case starts out able to catch it, and nobody is so again within a week
		long long before = (long long)options.town.people - 1, fallen = 0;
		for (const std::string& line : found["suceptible.CVO"])
		{
			long long now = std::stoll(line);
			if (now < before) fallen += before - now;
			before = now;
		}
		got_about = got_about || fallen > 20;
		CHECK_EQUAL((long long)caught.size() - 1, fallen);

		const std::vector<std::string> kinds = { "home", "school", "work", "hosp", "venue", "trans", "car", "out" };
		lines on_the_way;
		for (size_t i = 1; i < caught.size(); i++)
		{
			std::vector<std::string> one = cells(caught[i]);
			CHECK_EQUAL(one.size(), 6u);
			if (one.size() != 6) return;
			CHECK(std::stoul(one[1]) < options.town.people);
			CHECK(std::find(kinds.begin(), kinds.end(), one[2]) != kinds.end());
			if (one[3] == "-1") CHECK_EQUAL(one[2], "out");
			CHECK(std::stoul(one[4]) < options.town.grid_size && std::stoul(one[5]) < options.town.grid_size);
			if (one[2] == "trans") on_the_way.push_back(one[0] + "," + one[1]);
		}

		lines on_transport;
		const lines& transport = found["transport infections.csv"];
		for (size_t i = 1; i < transport.size(); i++)
		{
			std::vector<std::string> one = cells(transport[i]);
			on_transport.push_back(one[0] + "," + one[1]);
		}
		on_a_ride = on_a_ride || !on_transport.empty();
		CHECK_EQUAL(on_the_way.size(), on_transport.size());
		CHECK(on_the_way == on_transport);
	}
	CHECK(got_about);
	CHECK(on_a_ride);
}

TEST("records: events.csv has each change of the government's orders, and no other line")
{
	simulation_options options;
	options.seed = 5;
	options.town = small_place();
	options.town.government.vaccine_ready = 3;
	options.government = [](const government_settings&) { return std::make_unique<masks_for_two_days>(); };
	lines events = run_of(options, 5 * 1440)["events.csv"];

	const lines expected = { "minute,what,from,to", "1440,level,0,2", "2880,masks,off,on", "4320,vaccination,off,on", "5760,masks,on,off" };
	CHECK_EQUAL(events.size(), expected.size());
	for (size_t i = 0; i < events.size() && i < expected.size(); i++) CHECK_EQUAL(events[i], expected[i]);
}

TEST("records: events.csv has each change of the benefits the government orders, and only of those that are paid")
{
	simulation_options options;
	options.seed = 5;
	options.town = small_place();
	options.town.budget.on = true;
	options.town.benefits.on = true;
	options.town.benefits.child = false; //ordered all the same, but nothing comes of it
	options.government = [](const government_settings&) { return std::make_unique<raises_benefits>(); };
	lines events = run_of(options, 4 * 1440)["events.csv"];

	const lines expected = { "minute,what,from,to", "1440,low pay benefit extra a day,0,0.022", "2880,lost job benefit multiplier,1,1.5",
		"4320,low pay benefit extra a day,0.022,0" };
	CHECK_EQUAL(events.size(), expected.size());
	for (size_t i = 0; i < events.size() && i < expected.size(); i++) CHECK_EQUAL(events[i], expected[i]);

	//benefits are paid only with benefits and household budgets both on
	options.town.benefits.on = false;
	CHECK_EQUAL(run_of(options, 4 * 1440)["events.csv"].size(), 1u);
	options.town.benefits.on = true;
	options.town.budget.on = false;
	CHECK_EQUAL(run_of(options, 4 * 1440)["events.csv"].size(), 1u);
}

TEST("records: a town with no government has no events.csv")
{
	simulation_options options;
	options.seed = 5;
	options.town = small_place();
	files found = run_of(options, 60);
	CHECK_EQUAL(found.count("infections.csv"), 1u);
	CHECK_EQUAL(found.count("events.csv"), 0u);
}

TEST("records: run.csv and places.csv are written before the first minute")
{
	simulation_options options;
	options.seed = 7;
	options.town = small_place();
	options.town.name = "Upper, \"Lower\" town";
	options.town.days = 30;
	files found = run_of(options, 0);

	const lines& run = found["run.csv"];
	auto has = [&](const lines& all, const std::string& line) { return std::find(all.begin(), all.end(), line) != all.end(); };
	CHECK(!run.empty() && run[0] == "name,value");
	for (const char* line : { "town,\"Upper, \"\"Lower\"\" town\"", "seed,7", "people,80", "days,30", "grid size,40", "metres to a square,80",
		"first cases,1", "latent minutes least,2880", "latent minutes most,4320", "infectious minutes mean,14400" })
	{
		if (!has(run, line)) CHECK_EQUAL(std::string("no line in run.csv: ") + line, "");
	}
	//every home has somebody in it: the houses that are lived in, and one each for whoever has none
	Simulation simulation(options);
	std::vector<int> houses;
	size_t homes = 0;
	for (const person_plan& person : simulation.population.people)
	{
		if (person.house == NOWHERE) homes++;
		else if (std::find(houses.begin(), houses.end(), person.house) == houses.end()) houses.push_back(person.house);
	}
	CHECK(has(run, "homes," + std::to_string(homes + houses.size())));
	//a setting that is not at its usual value, and none that is
	options.town.disease.infection_chance = 6e-4;
	files changed = run_of(options, 0);
	CHECK(has(changed["run.csv"], "setting disease.infection_chance,0.0006"));
	for (const std::string& line : run) CHECK(line.rfind("setting disease.", 0) != 0);

	const lines& places = found["places.csv"];
	CHECK(!places.empty() && places[0] == "place,type,x,y");
	CHECK_EQUAL(places.size(), 1 + options.town.buildings.size());
	CHECK(has(places, "25,shop,8,8"));
}

TEST("records: the program writes them")
{
	fs::path start = fs::current_path();
	fs::path folder = fs::temp_directory_path() / "covidsim_test_records_program";
	fs::remove_all(folder);
	fs::create_directories(folder);
	fs::current_path(folder);
	std::string command = std::string("\"") + COVIDSIM_EXE + "\" --seed 11 --days 1";
#ifdef _WIN32
	command = "\"" + command + " > run.txt\"";
#else
	command += " > run.txt";
#endif
	CHECK_EQUAL(std::system(command.c_str()), 0);
	fs::current_path(start);
	files found = read_output(folder);
	fs::remove_all(folder);
	CHECK_EQUAL(found.count("run.csv"), 1u);
	CHECK_EQUAL(found.count("places.csv"), 1u);
	CHECK_EQUAL(found.count("infections.csv"), 1u);
}
