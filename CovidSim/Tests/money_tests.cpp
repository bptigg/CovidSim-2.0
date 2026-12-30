#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>

#include "harness.h"

#include "Editor.h"
#include "EditorCommands.h"
#include "Jobs.h"
#include "Keyed.h"
#include "../Tools/fingerprint.h"
#include "Money.h"
#include "Output.h"
#include "Simulation.h"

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
		{ "money.job_found", "0.52" }, { "money.cut_back", "0.53" }, { "money.pension", "0.54" },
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
		"wage_venue", "rent", "needs_adult", "needs_child", "wants_adult", "pension" })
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

namespace
{
	// Everyone alike, so that sums can be worked by hand
	budget_settings plain_budget()
	{
		budget_settings budget;
		budget.on = true;
		budget.savings_spread = 0;
		budget.savings = 10;
		return budget;
	}

	using flags = std::vector<bool>;
	flags just(size_t person) { flags who(5); who[person] = true; return who; }
}

TEST("money: needs come before wants, and every home's money adds up, whatever happens")
{
	street town;
	town.works_at(0, 1); //a pub
	town.works_at(1, 3);
	town.works_at(2, 2); //a shop
	town.works_at(4, 1);
	town.population.people[3].age = 8;
	for (uint32_t seed = 1; seed <= 20; seed++)
	{
		street now = town;
		for (auto& agent : now.agents) agent = std::make_shared<Agent>();
		budget_settings budget;
		budget.on = true;
		budget.savings = 3;
		budget.sick_pay = 0.3;
		money_settings settings;
		settings.furlough = 0.5;
		Money money(settings, now.population, budget, &now.places, seed);
		auto chance = [&](uint32_t day, uint32_t why, double of) { return keyed::luck(seed, why, day, 1) < of; };
		for (uint32_t day = 0; day < 200; day++)
		{
			if (chance(day, 1, 0.1)) now.places.order_shut(1, !now.places.at(1).ordered_shut);
			if (chance(day, 2, 0.1)) now.places.order_shut(2, !now.places.at(2).ordered_shut);
			flags off(5), kept(5), sick(5);
			for (uint32_t i = 0; i < 5; i++)
			{
				off[i] = chance(day, 10 + i, 0.1);
				kept[i] = chance(day, 20 + i, 0.05);
				sick[i] = chance(day, 30 + i, 0.2);
				if (chance(day, 40 + i, 0.1)) money.miss_a_day(i, day);
				if (chance(day, 50 + i, 0.05)) money.take(i, 5);
			}
			if (day == 150) now.agents[0]->set_infection_state(Agent::infection_state::DEAD);
			if (day == 100) money.lose_job(4);
			money.end_the_day(now.places, (DAY)(day % 7), now.agents, off, kept, sick);
			for (size_t i = 0; i < 5; i++)
			{
				const home_money& home = money.home(i);
				CHECK(home.paid_wants == 0 || home.paid_needs >= home.needs - 1e-9);
				CHECK(std::abs(home.savings - (home.at_start + home.came_in - home.spent - home.taken)) < 1e-6);
				CHECK(home.savings >= 0);
				CHECK(money.disgruntled(i) >= money.desperate(i)); //nobody goes without needs and does not mind
				for (double feeling : { money.disgruntled(i), money.desperate(i), home.short_wants, home.short_needs })
				{
					CHECK(feeling >= 0 && feeling <= 1);
				}
			}
			CHECK(money.today().disgruntled >= money.today().desperate - 1e-12);
		}
	}
}

TEST("money: with half the cushion in hand, half of what is wanted is spent")
{
	street town; //person 4 has no home, so no rent: needs and wants are 0.25 a day each
	budget_settings budget = plain_budget();
	budget.savings = 8;
	budget.benefit = 0;
	budget.sinks_in = 1;
	Money money(money_settings(), town.population, budget, &town.places, 1);
	CHECK(near(money.home(4).savings, 2));
	CHECK(near(money.home(0).needs, 0.9)); //two adults and the rent
	money.end_the_day(town.places, DAY::MONDAY, town.agents);
	CHECK(near(money.home(4).paid_needs, 0.25));
	CHECK(near(money.home(4).paid_wants, 0.125)); //7 days of needs left out of 14
	CHECK(near(money.home(4).savings, 1.625));
	CHECK(near(money.home(4).short_wants, 0.5));
	CHECK_EQUAL(money.desperate(4), 0.0);

	budget.savings = 0;
	budget.sinks_in = 7;
	Money none(money_settings(), town.population, budget, &town.places, 1);
	none.end_the_day(town.places, DAY::MONDAY, town.agents);
	CHECK(near(none.desperate(4), 1.0 / 7));
}

TEST("money: a poor home with nothing changed is not disgruntled, and one that loses its pay becomes so no later than it is desperate")
{
	street town;
	town.works_at(0, 1); //one wage in a pub for two adults and the rent: enough for needs, not for all they want
	for (double savings : { 2.0, 20.0, 200.0 })
	{
		budget_settings budget = plain_budget();
		budget.savings = savings;
		budget.wage_venue = 1.4;
		Money money(money_settings(), town.population, budget, &town.places, 1);
		for (uint32_t day = 0; day < 400; day++)
		{
			money.end_the_day(town.places, (DAY)(day % 7), town.agents);
			CHECK(money.disgruntled(0) < 0.1);
			CHECK(money.desperate(0) < 0.1);
		}
		street shut = town;
		shut.shut_everything();
		int disgruntled_on = -1, desperate_on = -1;
		for (uint32_t day = 0; day < 600; day++) //long enough for 200 days of savings to run down
		{
			money.end_the_day(shut.places, (DAY)(day % 7), shut.agents);
			if (disgruntled_on < 0 && money.disgruntled(0) > 0.1) disgruntled_on = (int)day;
			if (desperate_on < 0 && money.desperate(0) > 0.1) desperate_on = (int)day;
		}
		CHECK(disgruntled_on >= 0);
		CHECK(desperate_on >= disgruntled_on); //the same day will do, since going without needs is enough to mind
	}
}

TEST("money: each reason for no pay, and two on one day cost one day")
{
	street town;
	town.works_at(0, 1); //a pub
	town.works_at(2, 3); //an office
	budget_settings budget = plain_budget();
	budget.sick_pay = 0.5;
	money_settings settings;
	settings.furlough = 0.8;
	Money money(settings, town.population, budget, &town.places, 1);
	CHECK(near(money.average_wage(), (0.65 + 1.1) / 2));
	uint32_t day = 0;
	auto monday = [&](const flags& off = {}, const flags& kept = {}, const flags& sick = {})
	{
		money.end_the_day(town.places, DAY::MONDAY, town.agents, off, kept, sick);
		day++;
		return money.today();
	};
	CHECK(near(monday().pay, 1.75));
	CHECK(near(monday(just(0)).pay, 1.1));    //stayed off in fear
	CHECK(near(monday(just(2)).pay, 1.75));   //from an office, which goes on paying
	CHECK(near(monday({}, just(0)).pay, 1.1)); //kept off by crime
	CHECK(near(monday({}, just(2)).pay, 1.75));
	money_day ill = monday({}, {}, just(2));
	CHECK(near(ill.pay, 0.65));
	CHECK(near(ill.sick_pay, 0.55));
	money.miss_a_day(2, day); //held or in prison, which costs any job the day
	money.miss_a_day(2, day);
	money_day held = monday({}, {}, just(2));
	CHECK(near(held.pay, 0.65));
	CHECK_EQUAL(held.sick_pay, 0.0);
	CHECK(near(monday().pay, 1.75)); //and only that day

	//a mark made at the first minute of the next day does not count against the one that is ending
	money.miss_a_day(2, day + 1);
	CHECK(near(monday().pay, 1.75));
	CHECK(near(monday().pay, 0.65));

	town.shut_everything();
	money.miss_a_day(0, day);
	money_day shut = monday(just(0), just(0), just(0));
	CHECK(near(shut.furlough, 0.52)); //the order is the first reason
	CHECK(near(shut.pay, 1.1));
	CHECK_EQUAL(shut.sick_pay, 0.0);
	money.end_the_day(town.places, DAY::SUNDAY, town.agents); //nobody has a shift
	CHECK_EQUAL(money.today().pay + money.today().furlough + money.today().sick_pay, 0.0);
}

TEST("money: the dead neither earn nor eat, and children want nothing bought for them")
{
	street town;
	town.works_at(0, 3);
	town.population.people[1].age = 8;
	Money money(money_settings(), town.population, plain_budget(), &town.places, 1);
	CHECK(near(money.home(0).needs, 0.25 + 0.12 + 0.4));
	CHECK(near(money.home(0).wants, 0.25));
	town.agents[0]->set_infection_state(Agent::infection_state::DEAD);
	money.end_the_day(town.places, DAY::MONDAY, town.agents);
	CHECK(near(money.home(0).needs, 0.12 + 0.4));
	CHECK_EQUAL(money.home(0).wants, 0.0);
	CHECK_EQUAL(money.today().pay, 0.0);
	town.agents[1]->set_infection_state(Agent::infection_state::DEAD);
	double savings = money.home(0).savings;
	for (int i = 0; i < 30; i++) money.end_the_day(town.places, DAY::MONDAY, town.agents);
	CHECK_EQUAL(money.home(0).needs, 0.0); //a home of only the dead is short of nothing
	CHECK_EQUAL(money.home(0).savings, savings);
	CHECK(money.desperate(0) < 0.001 && money.disgruntled(0) == 0);
}

TEST("money: the benefit starts after a week without pay, not over a weekend, and stops with the first pay")
{
	street town;
	town.works_at(4, 1); //a pub, and no home
	town.population.people[4].rest_days = (1 << (int)DAY::SATURDAY) | (1 << (int)DAY::SUNDAY);
	Money money(money_settings(), town.population, plain_budget(), &town.places, 1);
	uint32_t day = 0;
	auto next = [&]() { money.end_the_day(town.places, (DAY)(day++ % 7), town.agents); return money.home(4).benefit; };
	//the two others have no job at all, so it is paid to them from the first day
	CHECK_EQUAL(next(), 0.0);
	CHECK(near(money.home(0).benefit, 0.5 * 0.9));
	CHECK(near(money.today().benefit, 0.5 * 0.9 * 2));
	while (day < 16) CHECK_EQUAL(next(), 0.0); //two weekends among them, and then two days paid

	town.shut_everything();
	for (int i = 0; i < 7; i++) CHECK_EQUAL(next(), 0.0);
	CHECK(near(next(), 0.125)); //the eighth day
	CHECK(near(next(), 0.125));
	town.places.order_shut(1, false);
	while (day % 7 > 4) next(); //to a working day
	CHECK_EQUAL(next(), 0.0);
	town.places.order_shut(1, true);
	CHECK_EQUAL(next(), 0.0); //the count begins again
}

TEST("money: fines and losses come out of savings, and what cannot be paid is counted")
{
	street town;
	town.works_at(0, 1);
	Money money(money_settings(), town.population, plain_budget(), &town.places, 1);
	Money without(money_settings(), town.population);
	CHECK(near(money.home(0).savings, 9));
	money.take(1, 2);
	without.take(1, 2);
	CHECK(near(money.home(0).savings, 7));
	CHECK_EQUAL(money.hardship(0), without.hardship(0)); //which is kept up as it was, budgets or none
	money.miss_a_day(0, 0);
	without.miss_a_day(0, 0);
	CHECK(near(money.home(0).savings, 7)); //a missed day is pay that never comes, and takes nothing
	CHECK_EQUAL(money.hardship(0), without.hardship(0));
	money.take(0, 10);
	CHECK_EQUAL(money.home(0).savings, 0.0);
	money.end_the_day(town.places, DAY::MONDAY, town.agents);
	CHECK(near(money.today().not_paid, 3));
	money.end_the_day(town.places, DAY::TUESDAY, town.agents);
	CHECK_EQUAL(money.today().not_paid, 0.0);
}

TEST("money: savings at the start average what the scenario says, however uneven")
{
	for (double spread : { 0.0, 0.5, 1.0 })
	{
		budget_settings budget = plain_budget();
		budget.savings = 20;
		budget.savings_spread = spread;
		double total = 0, short_of_two_days = 0;
		const uint32_t HOMES = 100'000;
		for (uint32_t home = 0; home < HOMES; home++)
		{
			double savings = savings_at_start(budget, 7, home, 1);
			total += savings;
			short_of_two_days += savings <= 2;
		}
		CHECK(std::abs(total / HOMES - 20) < 0.4);
		if (spread == 1) CHECK(std::abs(short_of_two_days / HOMES - 0.095) < 0.01); //about one home in ten
	}
}

namespace
{
	struct Says : Government //the same thing every day
	{
		orders what;
		explicit Says(const orders& all) : what(all) {}
		orders decide(const situation&) override { return what; }
	};

	// Somewhere with an office, a pub, shops, a school, a hospital and some cars.
	//Most of these tests are of money and not of illness, so nobody catches anything and nobody begins with it
	void keep_well(Simulation& simulation)
	{
		simulation.infection->start_them_off({});
		simulation.agents[0]->set_infection_state(Agent::infection_state::SUCEPTIBLE); //ill from the outset otherwise
	}

	simulation_options a_working_town(const std::vector<measure>& ordered)
	{
		scenario_editor editor;
		editor.start(scenario());
		std::ostringstream out;
		for (const char* command : { "fill house 0 0 5 9", "place pub 12 5 capacity=60 staff=20", "place supermarket 13 9 capacity=60 staff=9",
			"place shop 7 3 staff=3", "place primary-school 9 9 hours=09:00-15:00", "place work 9 5 staff=40 capacity=40", "place park 11 2",
			"place hospital 15 5 staff=9 capacity=2", "set cars.owned 0.8", "set government rules", "set government.cases_for_level 0,0,0" })
		{
			CHECK_EQUAL(run_command(editor, command, out), "");
		}
		simulation_options options;
		options.seed = 17;
		options.town = editor.town();
		options.town.people = 200;
		options.town.disease.infection_chance = 0;
		orders what;
		for (measure each : ordered) what.in_force[(size_t)each] = true;
		options.government = [what](const government_settings&) { return std::make_unique<Says>(what); };
		return options;
	}
}

TEST("money: budgets only count: a town runs the same with them as without")
{
	for (unsigned int seed : { 17u, 18u, 19u })
	{
		std::vector<uint64_t> runs;
		for (bool budgets : { false, true })
		{
			simulation_options options = a_working_town({ measure::SHUT_HOSPITALITY });
			options.town.budget.on = budgets;
			options.town.budget.cut_back = 0; //with these two budgets do nothing but count
			options.town.budget.job_found = 0;
			options.seed = seed;
			Simulation simulation(options);
			keep_well(simulation);
			fingerprint so_far;
			for (uint32_t minute = 0; minute <= 3 * 1440; minute++)
			{
				simulation.step();
				if (minute % 60 == 59) so_far.add_everyone(simulation);
			}
			so_far.add_next_draw();
			runs.push_back(so_far.value());
			CHECK_EQUAL(simulation.money != nullptr, budgets); //which nothing else here asks for
			if (!budgets) continue;
			CHECK_EQUAL(simulation.money->days_ended(), 3u);
			CHECK(simulation.money->today().pay > 0);
			CHECK(simulation.money->home(0).came_in > 0 || simulation.money->home(0).at_start > 0);
		}
		CHECK_EQUAL(runs[0], runs[1]);
	}
}

TEST("money: whoever is ill as their shift begins is off sick, and no one else")
{
	for (unsigned int seed : { 1u, 2u, 3u })
	{
		for (bool ill : { false, true })
		{
			simulation_options options = a_working_town({});
			options.seed = seed;
			options.town.budget.on = true;
			options.town.budget.sick_pay = 0.5;
			options.town.disease.infection_chance = 0;
			options.town.disease.latent_min = options.town.disease.latent_max = 1;
			options.town.disease.infectious_mean = 20 * 1440;
			options.town.disease.infectious_sd = 0;
			options.town.disease.hospital_chance = options.town.disease.death_chance = by_age{};
			Simulation simulation(options);
			simulation.behaviour.set_caution_for_everyone(1); //so that whoever is ill keeps in
			if (ill) simulation.infection->start_them_off(simulation.agents);
			else
			{
				simulation.infection->start_them_off({});
				simulation.agents[0]->set_infection_state(Agent::infection_state::SUCEPTIBLE); //ill from the outset otherwise
			}
			double sick = 0;
			for (uint32_t minute = 0; minute <= 3 * 1440; minute++)
			{
				simulation.step();
				if (minute > 0 && minute % 1440 == 0) sick += simulation.money->today().sick_pay;
			}
			CHECK_EQUAL(sick > 0, ill);
			//and once everyone has caught it, nobody is paid in full
			if (ill) CHECK_EQUAL(simulation.money->today().pay, 0.0);
		}
	}
}

TEST("money: money.csv has a line for each day")
{
	street town;
	town.works_at(0, 1);
	Money money(money_settings(), town.population, plain_budget(), &town.places, 1);
	money.end_the_day(town.places, DAY::MONDAY, town.agents);
	std::ostringstream file;
	write_money_headings(file);
	write_money(file, money);
	const std::string text = file.str();
	CHECK_EQUAL(text.substr(0, text.find('\n')), "day,average savings,homes with none,homes disgruntled,homes desperate,disgruntled,desperate,"
		"pay,furlough,sick pay,benefit,not paid of fines and losses,without work,jobs lost,jobs found,outings cut,pension");
	std::string line = text.substr(text.find('\n') + 1);
	CHECK_EQUAL(line.substr(0, 2), "1,");
	CHECK_EQUAL(std::count(line.begin(), line.end(), ','), 16);
}

namespace
{
	// The town above with the pubs shut and household budgets on: nobody poor has a penny or any help, and everyone rich has years.
	simulation_options rich_or_poor(bool poor)
	{
		simulation_options options = a_working_town({ measure::SHUT_HOSPITALITY });
		options.town.budget.on = true;
		options.town.budget.savings_spread = 0;
		options.town.budget.savings = poor ? 0 : 10000;
		if (poor)
		{
			options.town.budget.rent = 100;
			options.town.budget.benefit = 0;
		}
		return options;
	}
}

TEST("money: what pushes to theft is lost pay without budgets, and desperation with them")
{
	street town;
	town.works_at(0, 1);
	Money without(money_settings(), town.population);
	without.take(0, 3);
	CHECK(near(without.pull_to_theft(0, 6), 0.5));
	CHECK(near(without.pull_to_theft(0, 2), 1));
	budget_settings budget = plain_budget();
	budget.savings = 0;
	budget.rent = 100;
	Money with(money_settings(), town.population, budget, &town.places, 1);
	with.take(0, 3);
	CHECK_EQUAL(with.pull_to_theft(0, 6), 0.0);
	with.end_the_day(town.places, DAY::MONDAY, town.agents);
	CHECK(with.desperate(0) > 0);
	CHECK_EQUAL(with.pull_to_theft(0, 6), with.desperate(0));
}

TEST("money: need pushes people to theft, and pay lost alone does not")
{
	for (unsigned int seed : { 17u, 18u, 19u })
	{
		std::vector<size_t> pushed;
		for (bool poor : { false, true })
		{
			simulation_options options = rich_or_poor(poor);
			options.seed = seed;
			options.town.crime.offences = true;
			options.town.crime.by_hardship = 5;
			for (double& rate : options.town.crime.rates) rate = 0.125;
			Simulation simulation(options);
			keep_well(simulation);
			for (uint32_t minute = 0; minute <= 5 * 1440; minute++) simulation.step();
			size_t found = 0;
			for (const true_offence& one : simulation.crime->all()) found += one.pressed;
			pushed.push_back(found);
		}
		CHECK_EQUAL(pushed[0], 0u);
		CHECK(pushed[1] > 0);
	}
}

TEST("money: going without costs approval, and pay lost that savings cover does not")
{
	for (unsigned int seed : { 17u, 18u, 19u })
	{
		std::vector<double> money_part;
		for (bool poor : { false, true })
		{
			simulation_options options = rich_or_poor(poor);
			options.seed = seed;
			options.town.approval.on = true;
			options.town.money.furlough = 0;
			Simulation simulation(options);
			keep_well(simulation);
			for (uint32_t minute = 0; minute <= 4 * 1440; minute++) simulation.step();
			double sum = 0;
			for (size_t i = 0; i < simulation.agents.size(); i++) sum += simulation.approval->part(i, approval_part::MONEY);
			money_part.push_back(sum / (double)simulation.agents.size());
		}
		CHECK(money_part[1] < money_part[0] - 0.01);
	}
}

namespace
{
	bool costs_money(building_type type)
	{
		return type == building_type::SHOPPING_CENTRE || type == building_type::CAFE || type == building_type::RESTAURANT
			|| type == building_type::PUB || type == building_type::NIGHTCLUB || type == building_type::ARENA
			|| type == building_type::CINEMA || type == building_type::THEATRE;
	}

	simulation_options a_town_to_go_out_in()
	{
		simulation_options options = a_working_town({});
		scenario_editor editor;
		editor.start(options.town);
		std::ostringstream out;
		for (const char* command : { "place cafe 3 12 capacity=60 staff=3", "place cinema 15 11 capacity=60 staff=3" })
		{
			CHECK_EQUAL(run_command(editor, command, out), "");
		}
		options.town = editor.town();
		return options;
	}

	// Minutes spent by people who are not working there, in places that cost money and in the rest of those one goes to
	struct outings { uint64_t paid = 0, shopping = 0, park = 0; };
	void count_outings(const Simulation& simulation, outings& so_far)
	{
		for (const auto& agent : simulation.agents)
		{
			if (agent->get_inside() == NOWHERE || agent->working_here()) continue;
			building_type at = simulation.places.at((size_t)agent->get_inside()).type;
			so_far.paid += costs_money(at);
			so_far.shopping += at == building_type::SUPERMARKET;
			so_far.park += at == building_type::PARK;
		}
	}
}

TEST("money: whoever has cut everything goes nowhere that costs money, and still shops and walks")
{
	for (unsigned int seed : { 17u, 18u, 19u })
	{
		std::vector<uint64_t> runs;
		for (int how : { -1, 0, 1 }) //left alone, set to nothing, set to everything
		{
			simulation_options options = a_town_to_go_out_in();
			options.seed = seed;
			Simulation simulation(options);
			keep_well(simulation);
			if (how >= 0) for (size_t i = 0; i < simulation.agents.size(); i++) simulation.behaviour.set_cut_back(i, how);
			fingerprint so_far;
			outings seen;
			for (uint32_t minute = 0; minute <= 7 * 1440; minute++)
			{
				simulation.step();
				count_outings(simulation, seen);
				if (minute % 60 == 59) so_far.add_everyone(simulation);
			}
			so_far.add_next_draw();
			runs.push_back(so_far.value());
			CHECK_EQUAL(seen.paid == 0, how == 1);
			CHECK(seen.shopping > 0);
			CHECK(seen.park > 0);
		}
		CHECK_EQUAL(runs[0], runs[1]);
		CHECK(runs[0] != runs[2]);
	}
}

TEST("money: people who go without go out less, and money.csv is told how often")
{
	uint64_t paid[2] = {}; //over several towns, as one alone may come near to the half
	for (unsigned int seed : { 15u, 16u, 17u, 18u, 19u })
	{
		for (double cut_back : { 0.0, 1.0 })
		{
			simulation_options options = a_town_to_go_out_in();
			options.seed = seed;
			options.town.budget.on = true;
			options.town.budget.savings = 0;
			options.town.budget.savings_spread = 0;
			options.town.budget.rent = 100;
			options.town.budget.benefit = 0;
			options.town.budget.job_found = 0;
			options.town.budget.cut_back = cut_back;
			Simulation simulation(options);
			keep_well(simulation);
			outings seen;
			uint32_t cut = 0;
			for (uint32_t minute = 0; minute <= 10 * 1440; minute++)
			{
				simulation.step();
				if (minute >= 5 * 1440) count_outings(simulation, seen);
				if (minute > 0 && minute % 1440 == 0) cut += simulation.money->today().outings_cut;
			}
			paid[cut_back > 0] += seen.paid;
			CHECK_EQUAL(cut > 0, cut_back > 0);
		}
	}
	CHECK(paid[1] * 2 < paid[0]);
}

TEST("money: a free job is found by about the share of lookers that the scenario says, and never where there is none")
{
	auto everyone = [](size_t) { return true; };
	Jobs jobs;
	CHECK(jobs.fill(1, 1, 1, 100, everyone).empty());
	for (uint32_t seed = 1; seed <= 20; seed++)
	{
		Jobs many;
		for (int i = 0; i < 20000; i++) many.comes_free({ 1, 0, 0, 0 });
		size_t found = many.fill(seed, 3, 0.02, 20000, everyone).size();
		CHECK(found > 320 && found < 480);
		CHECK_EQUAL(many.free(), 20000 - found);
	}
}

TEST("money: a job goes to one person only, and the one free longest goes first")
{
	Jobs jobs;
	jobs.comes_free({ 7, 60, 120, 1 });
	auto hired = jobs.fill(1, 1, 1, 3, [](size_t i) { return i > 0; });
	CHECK_EQUAL(hired.size(), 1u);
	CHECK(hired[0].first == 1 && hired[0].second.place == 7 && hired[0].second.shift_starts == 60);
	CHECK_EQUAL(jobs.free(), 0u);
	jobs.comes_free({ 8, 0, 0, 0 });
	jobs.comes_free({ 9, 0, 0, 0 });
	auto two = jobs.fill(1, 2, 1, 3, [](size_t) { return true; });
	CHECK(two.size() == 2 && two[0].second.place == 8 && two[1].second.place == 9);
}

TEST("money: whoever is given a job is paid what that place pays")
{
	street town;
	Money money(money_settings(), town.population, plain_budget(), &town.places, 1);
	money.give_job(4, town.places, { 1, 600, 900, 0 });
	CHECK_EQUAL(money.today().jobs_found, 1u);
	CHECK(near(money.wage(4), 0.65));
	money.end_the_day(town.places, DAY::MONDAY, town.agents);
	CHECK(near(money.today().pay, 0.65));
}

namespace
{
	// Two hundred homes like the example town's, on paper: every grown-up has a job, nearly every home has two or three of
	// them, and most have a child. Every other day somebody loses their job. Money and Jobs only: there is no town to step
	// through, and so no disease.
	// Gives the average desperation in days 181 to 240 and in days 301 to 360, added up over 60 runs.
	std::pair<double, double> paper_town(double job_found)
	{
		scenario_editor editor;
		editor.start(scenario());
		std::ostringstream out;
		for (const char* command : { "place house 0 0", "place work 1 0", "place primary-school 2 0", "place shop 3 0", "place pub 4 0" })
		{
			CHECK_EQUAL(run_command(editor, command, out), "");
		}
		const Places places(editor.town());
		const uint32_t HOMES = 200;
		population_plan town;
		std::vector<job> first_jobs;
		for (uint32_t home = 0; home < HOMES; home++)
		{
			town.houses.push_back(0);
			uint32_t adults = home % 25 == 0 ? 1 : home % 2 == 0 ? 2 : 3;
			for (uint32_t i = 0; i < adults + (home % 10 < 7 ? 1u : 0u); i++)
			{
				person_plan person;
				person.house = (int)home;
				person.age = i < adults ? 40 : 8;
				if (i < adults)
				{
					size_t which = first_jobs.size() % 10;
					person.staff = true;
					person.daily_place = which < 5 ? 1 : which < 7 ? 2 : which < 9 ? 3 : 4;
					uint32_t off = (uint32_t)(first_jobs.size() % 7); //two days off a week, spread over it
					person.rest_days = (uint8_t)((1 << off) | (1 << (off + 1) % 7));
					first_jobs.push_back({ person.daily_place, 540, 1020, person.rest_days });
				}
				town.people.push_back(person);
			}
		}
		std::vector<std::shared_ptr<Agent>> agents;
		for (size_t i = 0; i < town.people.size(); i++) agents.push_back(std::make_shared<Agent>());

		budget_settings budget;
		budget.on = true;
		std::pair<double, double> desperate;
		for (uint32_t seed = 1; seed <= 60; seed++)
		{
			Money money(money_settings(), town, budget, &places, seed);
			Jobs jobs;
			std::vector<person_plan> now = town.people;
			for (uint32_t day = 1; day <= 360; day++)
			{
				if (day % 2 == 0)
				{
					std::vector<size_t> working;
					for (size_t i = 0; i < now.size(); i++) if (now[i].staff) working.push_back(i);
					size_t who = working[(size_t)(keyed::luck(seed, 0, day, 1) * (double)working.size())];
					jobs.comes_free({ now[who].daily_place, 540, 1020, now[who].rest_days });
					now[who].staff = false;
					money.lose_job(who);
				}
				money.end_the_day(places, (DAY)((day - 1) % 7), agents);
				auto looking = [&](size_t i) { return !now[i].staff && now[i].age >= 18; };
				for (const auto& [person, one] : jobs.fill(seed, day, job_found, now.size(), looking))
				{
					now[person].staff = true;
					now[person].daily_place = one.place;
					now[person].rest_days = one.rest_days;
					money.give_job(person, places, one);
				}
				if (day > 180 && day <= 240) desperate.first += money.today().desperate;
				if (day > 300) desperate.second += money.today().desperate;
			}
		}
		return desperate;
	}
}

TEST("money: hardship levels off when people can find work again, and goes on climbing when they cannot")
{
	auto [earlier, later] = paper_town(budget_settings().job_found);
	auto [before, after] = paper_town(0);
	std::printf("     desperation, days 301-360 against 181-240: %+.0f%% with work to be found, %+.0f%% without\n",
		100 * (later / earlier - 1), 100 * (after / before - 1));
	CHECK(earlier > 0);
	CHECK(later < 1.25 * earlier);
	CHECK(after > 1.25 * before);
}

TEST("workforce: those who do not want work are not counted as without it")
{
	street town;
	town.population.people[0].in_workforce = false;
	Money money(money_settings(), town.population, plain_budget(), &town.places, 1);
	money.end_the_day(town.places, DAY::MONDAY, town.agents);
	CHECK_EQUAL(money.today().without_work, 4u);
}

namespace
{
	// Person 0 is 70, without work and alone in the first house; 2 is 70 without work and 3 works in a pub, in the second;
	// 4 is 70 and has no home. Person 1 has been moved out, so that person 0 is alone.
	street pensioners()
	{
		street town;
		town.population.people[1].house = NOWHERE;
		for (size_t i : { 0, 2, 4 }) town.population.people[i].age = 70;
		town.works_at(3, 1);
		return town;
	}

	budget_settings with_pensions(double share)
	{
		budget_settings budget = plain_budget(); //needs of 0.25 each, and rent of 0.4
		budget.pension = share;
		return budget;
	}
}

TEST("pension: each of 65 and over without work is paid a share of their own needs, the rent split between the grown-ups")
{
	street town = pensioners();
	Money money(money_settings(), town.population, with_pensions(1.1), &town.places, 1);
	//and nobody minds going without what the pension never covered: 0.715 comes in, 0.65 goes on needs, of 0.25 wanted
	CHECK(near(money.home(0).used_to, 1 - 0.065 / 0.25));
	money.end_the_day(town.places, DAY::MONDAY, town.agents);
	CHECK(near(money.home(0).came_in, 1.1 * 0.65));
	CHECK_EQUAL(money.home(0).benefit, 0.0); //the pension is more than the benefit would bring the home up to
	CHECK(near(money.home(2).came_in, 1.1 * 0.45 + 0.65)); //beside a wage
	CHECK(near(money.home(4).came_in, 1.1 * 0.25)); //no home, so no rent
	CHECK(near(money.today().pension, 1.1 * (0.65 + 0.45 + 0.25)));
	CHECK(near(money.today().pay, 0.65));
}

TEST("pension: not for the dead, those in prison, those at work or those of 64")
{
	street town = pensioners();
	town.works_at(4, 2);
	Money money(money_settings(), town.population, with_pensions(1.1), &town.places, 1);
	flags away(5);
	away[2] = true;
	money.end_the_day(town.places, DAY::MONDAY, town.agents, {}, {}, {}, away);
	CHECK(near(money.today().pension, 1.1 * 0.65)); //person 0 alone
	town.agents[0]->set_infection_state(Agent::infection_state::DEAD);
	money.end_the_day(town.places, DAY::TUESDAY, town.agents);
	CHECK(near(money.today().pension, 1.1 * 0.45)); //and person 2 is out again

	street young = pensioners();
	young.population.people[0].age = 64;
	young.population.people[2].age = 65;
	young.population.people[4].age = 40;
	Money other(money_settings(), young.population, with_pensions(1.1), &young.places, 1);
	other.end_the_day(young.places, DAY::MONDAY, young.agents);
	CHECK(near(other.today().pension, 1.1 * 0.45));
}

TEST("pension: the benefit only makes up what a pension falls short of, and money in equals money out")
{
	street town = pensioners();
	Money money(money_settings(), town.population, with_pensions(0.3), &town.places, 1);
	money.end_the_day(town.places, DAY::MONDAY, town.agents);
	CHECK(near(money.home(0).benefit, 0.5 * 0.65 - 0.3 * 0.65));
	CHECK(near(money.home(0).came_in, 0.5 * 0.65));
	CHECK_EQUAL(money.home(2).benefit, 0.0); //there is pay
	for (int day = 1; day < 100; day++)
	{
		if (day == 40) town.agents[2]->set_infection_state(Agent::infection_state::DEAD);
		money.end_the_day(town.places, (DAY)(day % 7), town.agents);
		for (size_t i = 0; i < 5; i++)
		{
			const home_money& home = money.home(i);
			CHECK(std::abs(home.savings - (home.at_start + home.came_in - home.spent - home.taken)) < 1e-6);
		}
	}
}

TEST("pension: a town without one has the file it had")
{
	scenario town;
	town.budget.on = true;
	size_t without = bytes_of(town).size();
	town.budget.pension = 1.1;
	CHECK_EQUAL(bytes_of(town).size(), without + 8u);
	CHECK_EQUAL(save_scenario(town, harness::temp_file("covidsim_pension.cvsn")), "");
	scenario loaded;
	CHECK_EQUAL(load_scenario(loaded, harness::temp_file("covidsim_pension.cvsn")), "");
	CHECK_EQUAL(loaded.budget.pension, 1.1);
}

namespace
{
	benefit_settings benefits_on()
	{
		benefit_settings benefits;
		benefits.on = true;
		return benefits;
	}
}

TEST("benefits: they take the place of the old benefit, and count only with budgets")
{
	street town; //two couples and one person with no home, and nobody in work
	Money off(money_settings(), town.population, plain_budget(), &town.places, 1);
	Money on(money_settings(), town.population, plain_budget(), &town.places, 1, benefits_on());
	Money tally(money_settings(), town.population, budget_settings(), &town.places, 1, benefits_on());
	CHECK(!off.benefits());
	CHECK(on.benefits());
	CHECK(!tally.benefits());
	off.end_the_day(town.places, DAY::MONDAY, town.agents);
	on.end_the_day(town.places, DAY::MONDAY, town.agents);
	CHECK(near(off.home(0).benefit, 0.45));
	CHECK(near(on.home(0).benefit, 0.168 + 0.4));
	CHECK(near(on.home(4).benefit, 0.107)); //no rent to pay
	CHECK(near(on.today().benefit, 2 * 0.568 + 0.107));
	CHECK(near(on.today().benefits_paid[(size_t)benefit::LOW_PAY], 2 * 0.568 + 0.107));
	CHECK_EQUAL(on.today().benefit_homes[(size_t)benefit::LOW_PAY], 3u);
	CHECK_EQUAL(on.today().benefit_homes[(size_t)benefit::CHILD], 0u);
	//and are part of what a home is used to, so that nobody minds what they were going without already
	budget_settings cheap = plain_budget(); //needs that the benefit can more than meet
	cheap.needs_adult = 0.05;
	Money without(money_settings(), town.population, cheap, &town.places, 1);
	Money with(money_settings(), town.population, cheap, &town.places, 1, benefits_on());
	CHECK(near(without.home(0).used_to, 1));
	CHECK(near(with.home(0).used_to, 1 - 0.068 / 0.5)); //0.068 of the 0.5 wanted, once needs are paid
}

TEST("benefits: money in equals money out over 100 days with a death, and nothing jumps on a day off")
{
	street town;
	town.works_at(0, 1); //a pub, with Sundays off
	town.works_at(2, 2);
	town.population.people[3].age = 8;
	for (size_t i : { 0, 2 }) town.population.people[i].rest_days |= 1 << (int)DAY::SATURDAY;
	Money money(money_settings(), town.population, plain_budget(), &town.places, 1, benefits_on());
	double in = 0, last = 0;
	for (uint32_t day = 0; day < 100; day++)
	{
		if (day == 50) town.agents[2]->set_infection_state(Agent::infection_state::DEAD);
		money.end_the_day(town.places, (DAY)(day % 7), town.agents);
		const money_day& now = money.today();
		in += now.pay + now.sick_pay + now.furlough + now.pension + now.benefit;
		double paid = 0;
		for (double amount : now.benefits_paid) paid += amount;
		CHECK(near(paid, now.benefit));
		CHECK(near(money.home(0).benefit + money.home(2).benefit + money.home(4).benefit, now.benefit));
		CHECK(money.home(0).benefit > 0); //topping up one wage
		//judged day by day it would move by more than 0.3 every weekend
		if (day > 0 && day != 50) CHECK(std::abs(money.home(0).benefit - last) < 0.03);
		last = money.home(0).benefit;
		for (size_t i : { 0, 2, 4 })
		{
			const home_money& home = money.home(i);
			CHECK(std::abs(home.savings - (home.at_start + home.came_in - home.spent - home.taken)) < 1e-6);
		}
	}
	CHECK(std::abs(in - money.home(0).came_in - money.home(2).came_in - money.home(4).came_in) < 1e-6);
}

TEST("benefits: whoever is in prison is no claimant, and a home claims or does not")
{
	street town;
	Money money(money_settings(), town.population, plain_budget(), &town.places, 1, benefits_on());
	money.end_the_day(town.places, DAY::MONDAY, town.agents, {}, {}, {}, just(1));
	CHECK(near(money.home(0).benefit, 0.107 + 0.4)); //as for one living alone
	CHECK(near(money.home(2).benefit, 0.168 + 0.4));
	money.end_the_day(town.places, DAY::TUESDAY, town.agents, {}, {}, {}, just(4));
	CHECK_EQUAL(money.home(4).benefit, 0.0);

	benefit_settings nobody = benefits_on();
	nobody.claimed_by = 0;
	Money unclaimed(money_settings(), town.population, plain_budget(), &town.places, 1, nobody);
	unclaimed.end_the_day(town.places, DAY::MONDAY, town.agents);
	CHECK_EQUAL(unclaimed.today().benefit, 0.0);

	benefit_settings some = benefits_on();
	some.claimed_by = 0.5;
	uint32_t claimed = 0;
	for (uint32_t seed = 1; seed <= 200; seed++)
	{
		Money one(money_settings(), town.population, plain_budget(), &town.places, seed, some);
		one.end_the_day(town.places, DAY::MONDAY, town.agents);
		claimed += one.today().benefit_homes[(size_t)benefit::LOW_PAY];
	}
	CHECK(claimed > 250 && claimed < 350); //half of 600
}

TEST("benefits: lost job pay runs for its days, and comes off low pay")
{
	street town;
	town.works_at(4, 1);
	benefit_settings benefits = benefits_on();
	benefits.lost_job_days = 3;
	Money money(money_settings(), town.population, plain_budget(), &town.places, 1, benefits);
	uint32_t day = 0;
	auto next = [&](const flags& away = {})
	{
		money.end_the_day(town.places, (DAY)(day++ % 7), town.agents, {}, {}, {}, away);
		return money.today().benefits_paid[(size_t)benefit::LOST_JOB];
	};
	CHECK_EQUAL(next(), 0.0); //in work
	money.lose_job(4);
	CHECK_EQUAL(next(just(4)), 0.0); //held, so no claim, and none of the days used up
	for (int i = 0; i < 3; i++)
	{
		CHECK(near(next(), 0.105));
		CHECK(money.home(4).benefit >= 0.105);
	}
	CHECK_EQUAL(next(), 0.0);
}

TEST("benefits: benefits.csv has a line for each day")
{
	street town;
	town.population.people[3].age = 8;
	Money money(money_settings(), town.population, plain_budget(), &town.places, 1, benefits_on());
	money.end_the_day(town.places, DAY::MONDAY, town.agents);
	std::ostringstream file;
	write_benefits_headings(file);
	write_benefits(file, money);
	const std::string text = file.str();
	CHECK_EQUAL(text.substr(0, text.find('\n')), "day,low pay,homes with low pay,child,homes with child,lost job,homes with lost job,"
		"pension top-up,homes with pension top-up,clawed back");
	std::string line = text.substr(text.find('\n') + 1);
	CHECK_EQUAL(line.substr(0, 2), "1,");
	CHECK_EQUAL(std::count(line.begin(), line.end(), ','), 9);
	CHECK(line.find(",0.03,1,") != std::string::npos); //one child, in one home
}
