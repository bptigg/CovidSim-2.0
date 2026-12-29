#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>

#include "harness.h"

#include "Editor.h"
#include "EditorCommands.h"
#include "Money.h"

namespace
{
	using DAY = CONSTANTS::DAY_OF_THE_WEEK;

	bool near(double one, double other) { return std::abs(one - other) < 1e-9; }

	// Place 0 is a house, 1 a pub, 2 a shop, 3 an office, 4 a school and 5 the hospital. The first two people live
	// together, and so do the next two. The fifth has no home.
	struct street
	{
		Places places;
		population_plan population;
		std::vector<std::shared_ptr<Agent>> agents;

		street()
		{
			scenario_editor editor;
			editor.start(scenario());
			std::ostringstream out;
			for (const char* command : { "place house 0 0", "place pub 5 5 staff=2", "place shop 6 5 staff=2", "place work 7 5", "place primary-school 8 5", "place hospital 9 5", "place house 1 0" })
			{
				CHECK_EQUAL(run_command(editor, command, out), "");
			}
			places = Places(editor.town());
			population.houses = { 0, 6 };
			for (int house : { 0, 0, 1, 1, NOWHERE })
			{
				person_plan person;
				person.age = 40;
				person.house = house;
				person.rest_days = 1 << (int)DAY::SUNDAY;
				population.people.push_back(person);
				agents.push_back(std::make_shared<Agent>());
			}
		}
		void works_at(size_t person, int place)
		{
			population.people[person].staff = true;
			population.people[person].daily_place = place;
		}
		void shut_everything() { for (size_t i = 1; i < 6; i++) places.order_shut(i, true); }
	};
}

TEST("money: a shut pub costs its staff the day, and their household its share of it")
{
	street town;
	town.works_at(0, 1);
	town.works_at(1, 3); //an office, which is shut too
	town.works_at(4, 2);
	Money money(money_settings(), town.population);
	money.end_the_day(town.places, DAY::MONDAY, town.agents);
	CHECK_EQUAL(money.lost(0), 0.0); //open, so nothing is lost
	town.shut_everything();
	money.end_the_day(town.places, DAY::TUESDAY, town.agents);
	CHECK(near(money.lost(0), 0.5)); //one of the two earners there
	CHECK(near(money.lost(1), 0.5));
	CHECK_EQUAL(money.lost(2), 0.0); //next door
	CHECK(near(money.lost(4), 1));
	CHECK_EQUAL(money.covered(0), 0.0);
}

TEST("money: a rest day, an office, a school, a hospital, a pupil and the dead lose nothing")
{
	street town;
	town.shut_everything();
	town.works_at(0, 1);
	const Places& places = town.places;
	CHECK(lost_a_days_work(town.population.people[0], places, DAY::SATURDAY));
	CHECK(!lost_a_days_work(town.population.people[0], places, DAY::SUNDAY));
	for (int place : { 3, 4, 5 })
	{
		town.works_at(1, place);
		CHECK(!lost_a_days_work(town.population.people[1], places, DAY::MONDAY));
	}
	town.population.people[2].daily_place = 1; //there, but not on the staff
	CHECK(!lost_a_days_work(town.population.people[2], places, DAY::MONDAY));
	CHECK(!lost_a_days_work(town.population.people[3], places, DAY::MONDAY)); //no work to lose

	Money money(money_settings(), town.population);
	town.agents[0]->set_infection_state(Agent::infection_state::DEAD);
	money.end_the_day(places, DAY::MONDAY, town.agents);
	CHECK_EQUAL(money.lost(1), 0.0);
}

TEST("money: hardship adds up and fades, and full furlough leaves none")
{
	street town;
	town.works_at(0, 1);
	town.shut_everything();
	money_settings settings;
	settings.hardship_fades = 0.1;
	Money unpaid(settings, town.population);
	settings.furlough = 1;
	Money furloughed(settings, town.population);
	for (DAY day : { DAY::MONDAY, DAY::TUESDAY })
	{
		unpaid.end_the_day(town.places, day, town.agents);
		furloughed.end_the_day(town.places, day, town.agents);
	}
	CHECK(near(unpaid.hardship(0), 1.9));
	CHECK_EQUAL(furloughed.hardship(0), 0.0);
	CHECK(near(furloughed.covered(0), 1));
	unpaid.end_the_day(town.places, DAY::SUNDAY, town.agents);
	CHECK(near(unpaid.hardship(0), 1.71));
	CHECK_EQUAL(unpaid.lost(0), 0.0);
}

TEST("money: a day stayed off for fear is paid or not as a shut one would be, with no furlough")
{
	street town;
	town.works_at(0, 1); //a pub
	town.works_at(2, 3); //an office, which goes on paying
	town.works_at(4, 2); //a shop
	money_settings settings;
	settings.furlough = 1; //for work that is shut by order, which this is not
	Money money(settings, town.population);
	money.end_the_day(town.places, DAY::MONDAY, town.agents, { true, false, true, false, false });
	CHECK(near(money.lost(0), 1));
	CHECK_EQUAL(money.lost(2), 0.0);
	CHECK_EQUAL(money.lost(4), 0.0); //who went in
	CHECK_EQUAL(money.covered(0), 0.0);
}

namespace
{
	// Every household money setting, each with a value unlike its usual one and unlike any other
	const std::vector<std::pair<std::string, std::string>> BUDGET_CHANGES = {
		{ "money.budgets", "on" }, { "money.wage_office", "1.31" }, { "money.wage_health", "1.32" }, { "money.wage_school", "1.33" },
		{ "money.wage_police", "1.34" }, { "money.wage_transport", "1.35" }, { "money.wage_other", "1.36" }, { "money.wage_shop", "0.37" },
		{ "money.wage_venue", "0.38" }, { "money.rent", "0.39" }, { "money.needs_adult", "0.41" }, { "money.needs_child", "0.42" },
		{ "money.wants_adult", "0.43" }, { "money.savings", "44" }, { "money.savings_spread", "0.45" }, { "money.cushion", "46" },
		{ "money.sinks_in", "47" }, { "money.benefit", "0.48" }, { "money.benefit_after", "49" }, { "money.sick_pay", "0.51" },
		{ "money.job_found", "0.52" }, { "money.cut_back", "0.53" },
	};

	std::string bytes_of(const scenario& town)
	{
		std::string path = harness::temp_file("covidsim_money.cvsn");
		CHECK_EQUAL(save_scenario(town, path), "");
		std::ifstream file(path, std::ios::binary);
		return std::string{ std::istreambuf_iterator<char>(file), {} };
	}
}

TEST("money: every household money setting survives being saved, opened, scripted and undone")
{
	scenario_editor editor;
	editor.start(scenario());
	std::ostringstream out;
	for (auto& [name, value] : BUDGET_CHANGES) CHECK_EQUAL(run_command(editor, "set " + name + " " + value, out), "");

	std::string path = harness::temp_file("covidsim_money_saved.cvsn");
	CHECK_EQUAL(save_scenario(editor.town(), path), "");
	scenario loaded;
	CHECK_EQUAL(load_scenario(loaded, path), "");
	CHECK(loaded == editor.town());
	std::filesystem::remove(path);
	//by name as well, so that no two settings share a place
	for (auto& [name, value] : BUDGET_CHANGES)
	{
		if (describe_scenario(loaded).find(name + " = " + value + "\n") == std::string::npos) CHECK_EQUAL(name, value);
	}

	scenario_editor copy;
	copy.start(scenario());
	std::istringstream script(write_script(editor.town()));
	for (std::string line; std::getline(script, line);) CHECK_EQUAL(run_command(copy, line, out), "");
	CHECK(copy.town() == editor.town());

	for (size_t i = 0; i < BUDGET_CHANGES.size(); i++) CHECK_EQUAL(run_command(editor, "undo", out), "");
	CHECK(editor.town() == scenario());
}

TEST("money: household money settings that make no sense are refused")
{
	scenario_editor editor;
	editor.start(scenario());
	std::ostringstream out;
	std::vector<std::string> nonsense = { "set money.budgets maybe", "set money.cushion 0", "set money.cushion 1001", "set money.sinks_in 0.5",
		"set money.sinks_in 1001", "set money.benefit_after 1001", "set money.benefit_after 1.5", "set money.benefit_after -1",
		"set money.savings 10001", "set money.rent nan" };
	for (const char* name : { "wage_office", "wage_health", "wage_school", "wage_police", "wage_transport", "wage_other", "wage_shop",
		"wage_venue", "rent", "needs_adult", "needs_child", "wants_adult" })
	{
		for (const char* value : { "-0.1", "101" }) nonsense.push_back(std::string("set money.") + name + " " + value);
	}
	for (const char* name : { "savings_spread", "benefit", "sick_pay", "job_found", "cut_back" })
	{
		for (const char* value : { "-0.1", "1.1" }) nonsense.push_back(std::string("set money.") + name + " " + value);
	}
	nonsense.push_back("set money.savings -1");
	for (const std::string& command : nonsense)
	{
		if (run_command(editor, command, out).empty()) CHECK_EQUAL(command, "refused");
	}
	CHECK(editor.town() == scenario());

	//and the ends of each range are allowed
	for (const char* command : { "set money.cushion 1000", "set money.sinks_in 1", "set money.benefit_after 0", "set money.savings 0",
		"set money.rent 100", "set money.savings_spread 1", "set money.cut_back 0" })
	{
		CHECK_EQUAL(run_command(editor, command, out), "");
	}
}

TEST("money: a town that says nothing of household money has the file it had, and such a file opens")
{
	scenario town;
	std::string without = bytes_of(town);
	CHECK(without.find("MONY") == std::string::npos);
	town.budget.on = true;
	std::string with = bytes_of(town);
	CHECK(with.find("MONY") != std::string::npos);
	//tag and length, on, days before the benefit, how many reals, and 20 reals
	CHECK_EQUAL(with.size() - without.size(), 8u + 1u + 4u + 1u + 20u * 8u);
	CHECK(without.find("APRV") == std::string::npos && with.find("APRV") == std::string::npos);

	std::string path = harness::temp_file("covidsim_money_old.cvsn");
	CHECK_EQUAL(save_scenario(scenario(), path), "");
	scenario loaded;
	loaded.budget.on = true;
	CHECK_EQUAL(load_scenario(loaded, path), "");
	CHECK(loaded.budget == budget_settings());
	std::filesystem::remove(path);
}
