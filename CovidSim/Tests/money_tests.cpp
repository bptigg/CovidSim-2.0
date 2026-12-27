#include <cmath>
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
