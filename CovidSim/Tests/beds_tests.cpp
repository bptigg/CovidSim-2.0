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

namespace
{
	size_t the_hospital(const Simulation& simulation)
	{
		for (size_t i = 0; i < simulation.places.count(); i++)
		{
			const Places::building& place = simulation.places.at(i);
			if (!place.station && !place.vehicle && place.type == B::HOSPITAL) return i;
		}
		return 0;
	}

	// Two hundred grown-ups, a hospital with forty staff and these beds, and nobody catching anything from anybody.
	simulation_options hospital_town(const std::string& details, unsigned int seed)
	{
		simulation_options options;
		options.seed = seed;
		options.town = town_from({ "fill house 0 0 9 9 large", "place hospital 20 5 staff=40 " + details }, 200);
		change_scenario(options.town, "ages", "0,0,100,0,0");
		change_scenario(options.town, "disease.death_chance", "0,0,0,0,0");
		options.town.disease.infection_chance = 0;
		options.town.disease.infectious_mean = 6 * 1440;
		options.town.disease.infectious_sd = 0;
		return options;
	}

	// Ill enough to need a bed from this minute until they are over it. The illness begins now.
	void badly_ill(Simulation& simulation, const std::vector<std::shared_ptr<Agent>>& who)
	{
		simulation.infection->start_them_off(who);
		for (auto& agent : who)
		{
			agent->set_needs_care(true);
			agent->set_ready_for_care(true);
		}
	}

	// People who do not work at the hospital, or anywhere else if there is nowhere else.
	std::vector<std::shared_ptr<Agent>> not_staff(const Simulation& simulation, size_t many)
	{
		std::vector<std::shared_ptr<Agent>> some;
		for (size_t i = 0; i < simulation.agents.size() && some.size() < many; i++)
		{
			if (!simulation.population.people[i].staff) some.push_back(simulation.agents[i]);
		}
		return some;
	}
}

TEST("beds: when every bed is taken no patient gets in, and all the staff still do")
{
	for (bool staff_first : { true, false })
	{
		Places places(town_from({ "place hospital 5 5 capacity=10 beds=10" }, 20));
		Agent patients[11], staff[5];
		if (staff_first) for (Agent& one : staff) CHECK(places.enter(0, one, true));
		for (int i = 0; i < 10; i++) CHECK(places.enter(0, patients[i], false));
		CHECK(!places.enter(0, patients[10], false)); //the eleventh has no bed
		if (!staff_first) for (Agent& one : staff) CHECK(places.enter(0, one, true));
		CHECK_EQUAL(places.at(0).inside.size(), 15u);
		CHECK_EQUAL(places.at(0).staff_inside, 5u);
		places.leave(patients[3]);
		CHECK(places.enter(0, patients[10], false)); //and has one when somebody goes home
	}
}

TEST("beds: a hospital with none set shares its capacity between patients and staff, as it always did")
{
	Places places(town_from({ "place hospital 5 5 capacity=3 beds=0" }, 20));
	Agent one, two, three, four;
	CHECK(places.enter(0, one, true));
	CHECK(places.enter(0, two, false));
	CHECK(places.enter(0, three, false));
	CHECK(!places.enter(0, four, true));
	CHECK(!places.enter(0, four, false));
}

TEST("beds: the government counts beds, not the room")
{
	simulation_options options = hospital_town("capacity=100 beds=30", 61);
	options.town.government.model = government_model::RULES;
	Simulation simulation(options);
	CHECK_EQUAL(simulation.governance->what_it_knows().hospital_beds, 30u);
	options.town.buildings.back().beds = 0;
	Simulation before(options);
	CHECK_EQUAL(before.governance->what_it_knows().hospital_beds, 100u);
}

TEST("beds: a full hospital keeps its staff, and never holds more patients than it has beds")
{
	Simulation simulation(hospital_town("capacity=6 beds=6", 62));
	size_t hospital = the_hospital(simulation);
	badly_ill(simulation, not_staff(simulation, 20));
	size_t too_many = 0, most = 0, most_staff = 0, off_duty = 0;
	for (int minute = 0; minute < 2 * 1440; minute++)
	{
		simulation.step();
		const Places::building& place = simulation.places.at(hospital);
		size_t patients = 0;
		for (Agent* agent : place.inside)
		{
			patients += agent->in_hospital();
			off_duty += agent->in_hospital() && !agent->needs_care(); //a nurse whose shift is over is not a patient
		}
		too_many += patients > 6;
		most = std::max(most, patients);
		most_staff = std::max(most_staff, (size_t)place.staff_inside);
	}
	CHECK_EQUAL(most, 6u);
	CHECK_EQUAL(too_many, 0u);
	CHECK_EQUAL(off_duty, 0u);
	CHECK(most_staff > 6); //more than would ever have fitted in with them
}

TEST("beds: a nurse taken badly ill when every bed is taken goes home, and takes one when there is one")
{
	Simulation simulation(hospital_town("capacity=6 beds=6", 63));
	size_t hospital = the_hospital(simulation);
	std::vector<std::shared_ptr<Agent>> ill = not_staff(simulation, 6);
	badly_ill(simulation, ill);
	std::shared_ptr<Agent> nurse;
	for (int minute = 0; minute < 2 * 1440 && nurse == nullptr; minute++)
	{
		simulation.step();
		const Places::building& place = simulation.places.at(hospital);
		if (place.inside.size() - place.staff_inside < 6) continue;
		for (auto& agent : simulation.agents) if (nurse == nullptr && agent->get_inside() == (int)hospital && agent->working_here()) nurse = agent;
	}
	CHECK(nurse != nullptr);
	if (nurse == nullptr) return;

	ill.push_back(nurse);
	nurse->set_infection_state(Agent::infection_state::INFECTED);
	nurse->set_recovery_time(6 * 1440);
	nurse->set_needs_care(true);
	nurse->set_ready_for_care(true);
	simulation.step();
	CHECK(!nurse->in_hospital());
	CHECK(!nurse->working_here());
	int home = (int)simulation.population.houses[(size_t)simulation.population.people[nurse->number()].house];
	for (int minute = 0; minute < 120 && nurse->get_inside() != home; minute++) simulation.step();
	CHECK_EQUAL(nurse->get_inside(), home);
	CHECK_EQUAL(simulation.places.at(hospital).inside.size() - simulation.places.at(hospital).staff_inside, 6u);

	ill[0]->set_needs_care(false); //one of the others is over the worst
	ill[0]->set_ready_for_care(false);
	for (int minute = 0; minute < 240 && !nurse->in_hospital(); minute++) simulation.step();
	CHECK(nurse->in_hospital());
}

TEST("beds: whoever finds none free is counted once an illness, and again in the next one")
{
	Simulation simulation(hospital_town("capacity=6 beds=6", 64));
	std::vector<std::shared_ptr<Agent>> ill = not_staff(simulation, 9);
	badly_ill(simulation, ill);
	for (int minute = 0; minute < 1440; minute++) simulation.step();
	CHECK_EQUAL(simulation.behaviour.no_bed().size(), 3u); //six beds for nine
	if (simulation.behaviour.no_bed().size() != 3) return;
	uint32_t unlucky = simulation.behaviour.no_bed()[0].person;
	CHECK(simulation.behaviour.had_no_bed(unlucky, 1439));
	CHECK(!simulation.behaviour.had_no_bed(simulation.agents.size() - 1, 0));

	Agent& agent = *simulation.agents[unlucky];
	agent.set_needs_care(false);
	agent.set_ready_for_care(false);
	simulation.step();
	CHECK(!simulation.behaviour.had_no_bed(unlucky, 1440));
	agent.set_needs_care(true);
	agent.set_ready_for_care(true);
	for (int minute = 0; minute < 60; minute++) simulation.step();
	CHECK_EQUAL(simulation.behaviour.no_bed().size(), 4u);
}

TEST("beds: nobody is counted while any hospital in the town has a bed")
{
	//They look at four hospitals at random, and here only one in thirty has any beds free.
	std::vector<std::string> commands = { "fill house 0 0 9 9 large", "place hospital 20 20 capacity=100 staff=0 beds=100" };
	for (int i = 0; i < 29; i++) commands.push_back("place hospital " + std::to_string(i) + " 30 capacity=0 staff=0 beds=0");
	simulation_options options;
	options.seed = 65;
	options.town = town_from(commands, 200);
	options.town.disease.infection_chance = 0;
	Simulation simulation(options);
	badly_ill(simulation, { simulation.agents.begin(), simulation.agents.begin() + 50 });
	for (int minute = 0; minute < 200; minute++) simulation.step();
	CHECK_EQUAL(simulation.behaviour.no_bed().size(), 0u);
}

TEST("beds: a run writes down who had none")
{
	namespace fs = std::filesystem;
	simulation_options options = hospital_town("capacity=0 beds=0", 66);
	change_scenario(options.town, "disease.hospital_chance", "1,1,1,1,1");
	change_scenario(options.town, "disease.admitted_after", "0");
	std::string path = temp_file("covidsim_no_bed.cvsn"), said = temp_file("covidsim_no_bed.txt");
	CHECK_EQUAL(save_scenario(options.town, path), "");
	fs::path start = fs::current_path(), folder = fs::temp_directory_path() / "covidsim_no_bed";
	fs::remove_all(folder);
	fs::create_directories(folder);
	fs::current_path(folder);
	std::string command = std::string("\"") + COVIDSIM_EXE + "\" --seed 1 --days 1 --scenario \"" + path + "\" > \"" + said + "\"";
#ifdef _WIN32
	command = "\"" + command + "\"";
#endif
	CHECK_EQUAL(std::system(command.c_str()), 0);
	std::ifstream in(said);
	std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
	in.close();
	CHECK(text.find("The hospital at 20 5 has no beds set") != std::string::npos);
	CHECK(text.find("Needed a hospital bed when there was none: 1\n") != std::string::npos); //the one who starts ill
	size_t files = 0;
	for (auto& entry : fs::recursive_directory_iterator(folder)) files += entry.path().filename() == "no hospital bed.csv" ? 1 : 0;
	CHECK_EQUAL(files, 1u);
	fs::current_path(start);
	fs::remove_all(folder);
	fs::remove(path);
	fs::remove(said);
}

TEST("beds: a new hospital has as many as it holds, until somebody says otherwise")
{
	scenario town = town_from({ "place hospital 9 9 large", "place hospital 12 9 capacity=30", "place hospital 15 9 beds=0", "place shop 6 6",
		"fill hospital 20 20 21 20 capacity=8", "change 12 9 size=small" }, 40);
	CHECK_EQUAL(town.buildings[0].beds, town.buildings[0].capacity);
	CHECK(town.buildings[0].beds > 0);
	CHECK_EQUAL(town.buildings[1].beds, 30u); //somebody chose how many it holds, so its size does not change that
	CHECK_EQUAL(town.buildings[2].beds, 0u);
	CHECK_EQUAL(town.buildings[3].beds, 0u);
	CHECK_EQUAL(town.buildings[5].beds, 8u);
}
