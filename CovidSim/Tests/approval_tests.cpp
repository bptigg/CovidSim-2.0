#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <sstream>

#include "harness.h"

#include "../Tools/fingerprint.h"
#include "Approval.h"
#include "Editor.h"
#include "EditorCommands.h"
#include "Keyed.h"
#include "Scenario.h"
#include "Simulation.h"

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

namespace
{
	const size_t PEOPLE = 200;

	// A town's worth of people with opinions, and made-up news. Nobody moves: only the days pass.
	struct town_hall
	{
		Simulation simulation;
		Approval approval;
		orders in_force;
		town_news town;
		std::vector<person_news> news;
		int day = 0;

		static simulation_options options(const approval_settings& settings)
		{
			simulation_options options;
			options.seed = 7;
			options.town.people = PEOPLE;
			options.town.approval = settings;
			return options;
		}
		explicit town_hall(const approval_settings& settings) : simulation(options(settings)),
			approval(options(settings).town, simulation.behaviour, 7), news(PEOPLE)
		{
			town.governed = true;
			approval.start_the_day(day++, orders(), town_news(), news);
		}
		void days(int many) { for (; many > 0; many--) approval.start_the_day(day++, in_force, town, news); }
		void order(measure what, bool on) { in_force.in_force[(size_t)what] = on; }
	};

	approval_settings switched_on()
	{
		approval_settings settings;
		settings.on = true;
		return settings;
	}

	using P = approval_part;
	const P ALL_PARTS[] = { P::TRUST, P::WORRY, P::PATIENCE, P::MONEY, P::FAIRNESS };
	bool near(double one, double other) { return std::abs(one - other) < 1e-9; }
}

TEST("approval: keyed luck is the same on every computer, and evenly spread")
{
	CHECK_EQUAL(keyed::scatter(0), 16294208416658607535u); //the first number that splitmix64 gives from 0
	CHECK(keyed::luck(1, 2, 3, 4) == keyed::luck(1, 2, 3, 4));
	double sum = 0;
	size_t low = 0;
	for (uint32_t person = 0; person < 10000; person++)
	{
		double luck = keyed::luck(1, person, 0, 1);
		CHECK(luck >= 0 && luck < 1);
		sum += luck;
		low += luck < 0.1;
	}
	CHECK(std::abs(sum / 10000 - 0.5) < 0.02);
	CHECK(low > 850 && low < 1150);
	for (auto [seed, person, day, why] : { std::array{ 2u, 2u, 3u, 4u }, { 1u, 3u, 3u, 4u }, { 1u, 2u, 4u, 4u }, { 1u, 2u, 3u, 5u } })
	{
		CHECK(keyed::luck(seed, person, day, why) != keyed::luck(1, 2, 3, 4));
	}
}

TEST("approval: with nothing happening everyone thinks what they usually do, and the usual people do as they are told")
{
	approval_settings settings = switched_on();
	for (double& strength : settings.by_approval) strength = 1;
	for (double& strength : settings.by_worry) strength = 1;
	settings.moves[(size_t)P::TRUST] = false; //which would rise while the orders stay the same
	town_hall hall(settings);
	hall.days(30);
	std::vector<uint32_t> line = most_willing_first(hall.simulation.behaviour, PEOPLE);
	for (size_t place = 0; place < PEOPLE; place++)
	{
		uint32_t person = line[place];
		CHECK(near(hall.approval.of(person), hall.approval.usual(person)));
		CHECK(hall.approval.usual(person) >= 0.3 && hall.approval.usual(person) <= 0.7);
		for (choice what : { choice::MASKS, choice::NO_MIXING, choice::STAY_AT_HOME }) CHECK_EQUAL(hall.approval.follows(person, what), place < 160); //80%
		CHECK_EQUAL(hall.approval.follows(person, choice::VACCINE), place < 170);
		CHECK(!hall.approval.unasked(person, choice::STAY_AT_HOME));
	}
}

TEST("approval: mix changes who keeps to each rule, and never how many")
{
	std::vector<size_t> both;
	for (double mix : { 0.0, 0.5, 1.0 })
	{
		approval_settings settings = switched_on();
		settings.mix = mix;
		town_hall hall(settings);
		size_t masks = 0, mixing = 0, together = 0;
		for (size_t i = 0; i < PEOPLE; i++)
		{
			bool one = hall.approval.follows(i, choice::MASKS), other = hall.approval.follows(i, choice::NO_MIXING);
			masks += one;
			mixing += other;
			together += one && other;
		}
		CHECK_EQUAL(masks, 160u);
		CHECK_EQUAL(mixing, 160u);
		both.push_back(together);
	}
	CHECK_EQUAL(both[0], 160u);
	CHECK(both[1] < 160); //about 136 and 128, but who is where in line differs between Linux and Windows
	CHECK(both[2] < 150);
}

TEST("approval: the lower it is the fewer do as they are told, and nobody starts because it fell")
{
	const choice RULES[] = { choice::MASKS, choice::NO_MIXING, choice::STAY_AT_HOME };
	for (double mix : { 0.0, 0.5, 1.0 })
	{
		approval_settings settings = switched_on();
		settings.spread = settings.lopsided = 0; //so that everyone moves by exactly what they are pushed
		settings.mix = mix;
		for (choice what : RULES) settings.by_approval[(size_t)what] = 1;
		town_hall low(settings), usual(settings), high(settings);
		//these land on half a person, so that rounding cannot differ between Linux and Windows
		for (auto [hall, change] : { std::pair{ &low, -0.3275 }, { &usual, 0.0 }, { &high, 0.1125 } })
		{
			for (size_t i = 0; i < PEOPLE; i++) for (P part : ALL_PARTS) hall->approval.nudge(i, part, change);
			hall->days(1);
		}
		for (choice what : RULES)
		{
			size_t many_low = 0, many_usual = 0, many_high = 0;
			for (size_t i = 0; i < PEOPLE; i++)
			{
				bool l = low.approval.follows(i, what), u = usual.approval.follows(i, what), h = high.approval.follows(i, what);
				many_low += l; many_usual += u; many_high += h;
				CHECK((!l || u) && (!u || h));
			}
			CHECK_EQUAL(many_low, 95u);    //160 - 200 x 0.3275 is 94.5, and places 0 to 94 are below that
			CHECK_EQUAL(many_usual, 160u); //whatever the mix
			CHECK_EQUAL(many_high, 183u);  //160 + 200 x 0.1125 is 182.5
		}
	}
}

TEST("approval: the more frightened people are the more of them stay in, even when they think nothing of the government")
{
	std::vector<bool> stayed(PEOPLE);
	size_t at_none = 0, at_most = 0;
	for (double fear : { 0.0, 0.25, 0.5, 0.75, 1.0 })
	{
		approval_settings settings = switched_on();
		settings.mix = 0.5;
		settings.worry_close = fear; //which is what fear is after one day of it
		settings.by_approval[(size_t)choice::STAY_AT_HOME] = 1;
		settings.by_worry[(size_t)choice::STAY_AT_HOME] = 0.5;
		town_hall hall(settings);
		for (size_t i = 0; i < PEOPLE; i++)
		{
			hall.news[i].someone_close_ill = true;
			for (P part : ALL_PARTS) hall.approval.nudge(i, part, -5);
		}
		hall.days(1);
		size_t unasked = 0, in = 0;
		for (size_t i = 0; i < PEOPLE; i++)
		{
			CHECK_EQUAL(hall.approval.of(i), 0.0);
			CHECK(near(hall.approval.fear(i), fear));
			bool alone = hall.approval.stays_in_unasked(i);
			CHECK_EQUAL(hall.approval.keeps_apart_unasked(i), alone);
			bool stays = alone || hall.approval.follows(i, choice::STAY_AT_HOME);
			CHECK(!stayed[i] || stays);
			stayed[i] = stays;
			unasked += alone;
			in += stays;
		}
		CHECK_EQUAL(unasked, (size_t)(100 * fear));
		if (fear == 0) at_none = in;
		at_most = in;
	}
	CHECK(at_most > at_none);
}

TEST("approval: whoever would only keep apart unasked still goes out")
{
	approval_settings settings = switched_on();
	settings.worry_close = 1;
	settings.by_worry[(size_t)choice::NO_MIXING] = 0.5;
	town_hall hall(settings);
	for (person_news& news : hall.news) news.someone_close_ill = true;
	hall.days(1);
	size_t apart = 0, in = 0;
	for (size_t i = 0; i < PEOPLE; i++)
	{
		apart += hall.approval.keeps_apart_unasked(i);
		in += hall.approval.stays_in_unasked(i);
	}
	CHECK_EQUAL(apart, 100u);
	CHECK_EQUAL(in, 0u);
}

TEST("approval: each thing that happens moves its own part, the right way, and nothing else")
{
	struct happening { P part; bool up; std::function<void(town_hall&)> what; };
	const happening HAPPENINGS[] = {
		{ P::TRUST, true, [](town_hall& hall) { hall.days(20); } },                                       //steady orders
		{ P::TRUST, false, [](town_hall& hall) { hall.order(measure::MASKS, true); hall.days(3); hall.order(measure::MASKS, false); hall.days(1); } },
		{ P::TRUST, false, [](town_hall& hall) { hall.news[0].no_bed_close = true; hall.days(1); } },
		{ P::TRUST, false, [](town_hall& hall) { hall.town.no_bed = 0.5; hall.days(1); } },
		{ P::WORRY, true, [](town_hall& hall) { hall.town.visibly_ill = 0.02; hall.days(1); } },
		{ P::WORRY, true, [](town_hall& hall) { hall.town.reported = 0.02; hall.days(1); } },
		{ P::WORRY, true, [](town_hall& hall) { hall.news[0].someone_close_ill = true; hall.days(1); } },
		{ P::PATIENCE, false, [](town_hall& hall) { hall.order(measure::NO_MIXING, true); hall.days(1); } },
		{ P::PATIENCE, false, [](town_hall& hall) { hall.order(measure::STAY_AT_HOME, true); hall.days(1); } },
		{ P::MONEY, false, [](town_hall& hall) { hall.news[0].pay_lost = 1; hall.days(1); } },
		{ P::MONEY, true, [](town_hall& hall) { hall.news[0].pay_covered = 1; hall.days(1); } },
	};
	approval_settings settings = switched_on();
	settings.trust_no_bed_close = settings.trust_no_bed_town = 0.05;
	for (const happening& one : HAPPENINGS)
	{
		town_hall hall(settings);
		one.what(hall);
		double usual = hall.approval.usual(0);
		for (P part : ALL_PARTS)
		{
			double moved = hall.approval.part(0, part) - usual;
			if (part == one.part) CHECK(one.up ? moved > 0.001 : moved < -0.001);
			else CHECK(near(moved, 0));
		}
		CHECK_EQUAL(hall.approval.fear(0) > 0, one.part == P::WORRY);
	}

	//work or school shut to them wears out their patience, and is unfair if it is not shut to others
	town_hall alone(settings), everyone(settings);
	alone.news[0].kept_away = true;
	for (person_news& news : everyone.news) news.kept_away = true;
	for (town_hall* hall : { &alone, &everyone })
	{
		hall->days(5);
		CHECK(hall->approval.part(0, P::PATIENCE) < hall->approval.usual(0));
		CHECK_EQUAL(hall->approval.part(0, P::FAIRNESS) < hall->approval.usual(0) - 1e-9, hall == &alone);
		CHECK(near(hall->approval.part(0, P::MONEY), hall->approval.usual(0)));
	}
}

TEST("approval: an order that goes back on itself costs trust within a fortnight of its last change, and not after")
{
	for (int days : { 1, 13, 14, 20 })
	{
		town_hall hall(switched_on());
		hall.order(measure::SHUT_SHOPS, true);
		hall.days(days);
		double before = hall.approval.part(0, P::TRUST);
		hall.order(measure::SHUT_SHOPS, false);
		hall.days(1);
		CHECK_EQUAL(hall.approval.part(0, P::TRUST) < before - 0.05, days < 14);
	}
	town_hall hall(switched_on()); //two different orders are not a reversal
	hall.order(measure::SHUT_SHOPS, true);
	hall.days(1);
	hall.order(measure::MASKS, true);
	hall.days(1);
	CHECK(near(hall.approval.part(0, P::TRUST), hall.approval.usual(0)));
}

TEST("approval: with no government people are still frightened by what they see, and blame nobody")
{
	approval_settings settings = switched_on();
	settings.trust_no_bed_close = settings.trust_no_bed_town = 0.05;
	town_hall nobody(settings), governed(settings);
	nobody.town.governed = false;
	for (town_hall* hall : { &nobody, &governed })
	{
		hall->town.visibly_ill = 0.05;
		hall->town.no_bed = 1;
		hall->news[0].no_bed_close = true;
	}
	governed.town.reported = 0.02; //what the government says comes on top
	nobody.days(3);
	governed.days(3);
	CHECK(nobody.approval.fear(0) > 0.01);
	CHECK(governed.approval.fear(0) > nobody.approval.fear(0) * 1.5);
	CHECK(near(nobody.approval.part(0, P::TRUST), nobody.approval.usual(0)));
	CHECK(governed.approval.part(0, P::TRUST) < governed.approval.usual(0) - 0.05);

	//illness that stays high but stops rising frightens nobody any further
	double worst = 0;
	for (int day = 0; day < 40; day++) { nobody.days(1); worst = std::max(worst, nobody.approval.fear(0)); }
	CHECK(nobody.approval.fear(0) < worst / 2);
}

namespace
{
	// Sixty hard days, with something of everything in them and not the same for everybody, and then peace.
	void hard_days(town_hall& hall, int from, int until)
	{
		for (int day = from; day < until; day++)
		{
			bool hard = day < 60;
			hall.order(measure::NO_MIXING, hard);
			hall.order(measure::MASKS, hard && day / 5 % 2 == 0);
			hall.town.visibly_ill = hard ? 0.002 * day : 0;
			hall.town.reported = hard ? 0.004 : 0;
			for (size_t i = 0; i < PEOPLE; i++)
			{
				hall.news[i].kept_away = hard && i % 3 == 0;
				hall.news[i].pay_lost = hard && i % 6 == 0 ? 1 : 0;
				hall.news[i].someone_close_ill = hard && (i + (size_t)day) % 4 == 0;
			}
			hall.days(1);
		}
	}
}

TEST("approval: a part that is switched off never moves, and still counts")
{
	for (P off : ALL_PARTS)
	{
		approval_settings settings = switched_on();
		settings.moves[(size_t)off] = false;
		town_hall hall(settings);
		hard_days(hall, 0, 40);
		for (size_t i = 0; i < PEOPLE; i++) CHECK_EQUAL(hall.approval.part(i, off), hall.approval.usual(i));
		double sum = 0;
		for (P part : ALL_PARTS) sum += hall.approval.part(0, part);
		CHECK(near(hall.approval.of(0), sum / 5));
	}
}

TEST("approval: a push that is there never leaves anyone on the wrong side of where they would be without it")
{
	using S = approval_settings;
	struct driver { P part; bool up; double S::* strength; };
	const driver DRIVERS[] = { { P::TRUST, false, &S::trust_reversal }, { P::TRUST, true, &S::trust_steady }, { P::WORRY, true, &S::worry_seen },
		{ P::WORRY, true, &S::worry_cases }, { P::WORRY, true, &S::worry_close }, { P::PATIENCE, false, &S::patience_restricted },
		{ P::MONEY, false, &S::money_lost }, { P::FAIRNESS, false, &S::fairness_hit } };
	for (const driver& one : DRIVERS)
	{
		approval_settings settings = switched_on();
		for (P part : ALL_PARTS) settings.moves[(size_t)part] = part == one.part; //only this part, on the same news
		town_hall with(settings);
		settings.*one.strength = 0;
		town_hall without(settings);
		size_t wrong = 0;
		for (int day = 0; day < 90; day++)
		{
			hard_days(with, day, day + 1);
			hard_days(without, day, day + 1);
			for (size_t i = 0; i < PEOPLE; i++)
			{
				double more = with.approval.of(i) - without.approval.of(i);
				wrong += one.up ? more < -1e-9 : more > 1e-9;
			}
		}
		CHECK_EQUAL(wrong, 0u);
	}
}

TEST("approval: two towns that start far apart come together, and everyone gets over it in the end")
{
	town_hall low(switched_on()), high(switched_on());
	for (size_t i = 0; i < PEOPLE; i++) for (P part : ALL_PARTS) { low.approval.nudge(i, part, -0.3); high.approval.nudge(i, part, 0.3); }
	hard_days(low, 0, 1);
	hard_days(high, 0, 1);
	double apart = high.approval.summary().approval - low.approval.summary().approval;
	CHECK(apart > 0.4); //to begin with
	hard_days(low, 1, 120);
	hard_days(high, 1, 120);
	CHECK(std::abs(high.approval.summary().approval - low.approval.summary().approval) < 0.1);

	town_hall hall(switched_on());
	double usual = hall.approval.summary().approval;
	hard_days(hall, 0, 60);
	double worst = hall.approval.summary().approval;
	hard_days(hall, 60, 150);
	double after = hall.approval.summary().approval;
	std::cout << "    average approval " << usual << " at first, " << worst << " after sixty hard days, " << after << " ninety days later\n";
	CHECK(std::abs(worst - usual) > 0.02);
	CHECK(std::abs(after - usual) < 0.02);
}

TEST("approval: the dead are left out of the averages")
{
	town_hall hall(switched_on());
	for (size_t i = 1; i < PEOPLE; i++) hall.news[i].dead = true;
	hall.days(2);
	CHECK(near(hall.approval.summary().approval, hall.approval.of(0)));
	hall.news[0].dead = true;
	hall.days(1);
	CHECK_EQUAL(hall.approval.summary().approval, 0.0);
}

namespace
{
	// Somewhere with an office, a pub, a school and a hospital with two beds, under orders from the first day.
	simulation_options governed_town(bool with_approval)
	{
		scenario_editor editor;
		editor.start(scenario());
		std::ostringstream out;
		for (const char* command : { "fill house 0 0 5 9", "place pub 12 5 capacity=60 staff=20", "place supermarket 13 9 capacity=60 staff=9",
			"place primary-school 9 9 hours=09:00-15:00", "place work 9 5 staff=40 capacity=40", "place hospital 15 5 staff=9 capacity=2",
			"set government rules", "set government.cases_for_level 0,0,0", "set government.vaccine_ready 1", "set government.vaccine_a_day 0.05",
			"set disease.hospital_chance 1,1,1,1,1", "set disease.admitted_after 0" })
		{
			std::string problem = run_command(editor, command, out);
			if (!problem.empty()) CHECK_EQUAL(command + (": " + problem), "");
		}
		simulation_options options;
		options.seed = 17;
		options.town = editor.town();
		options.town.people = 200;
		options.town.approval.on = with_approval;
		return options;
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

	simulation_options told(const std::vector<measure>& measures, const approval_settings& settings, bool vaccinate = false)
	{
		orders what;
		for (measure each : measures) what.in_force[(size_t)each] = true;
		what.vaccinate = vaccinate;
		simulation_options options = governed_town(true);
		options.town.approval = settings;
		options.government = [what](const government_settings&) { return std::make_unique<Says>(what); };
		return options;
	}

	// A day on which everyone's opinion moves by this much, and someone close to them is ill or not.
	void a_day(Approval& approval, int day, double change, bool ill)
	{
		std::vector<person_news> news(PEOPLE);
		for (size_t i = 0; i < PEOPLE; i++)
		{
			news[i].someone_close_ill = ill;
			for (P part : ALL_PARTS) approval.nudge(i, part, change);
		}
		approval.start_the_day(day, orders(), town_news(), news);
	}

	// Old enough for the vaccine, and not ill, so that they are asked when their turn comes.
	bool can_be_asked(const Simulation& simulation, size_t i)
	{
		return simulation.population.people[i].age >= 12 && simulation.agents[i]->get_infection_state() != Agent::infection_state::INFECTED;
	}

	// Half say yes when nothing has happened, and everyone moves by exactly what they are pushed.
	simulation_options offered_a_vaccine(approval_settings settings, double a_day)
	{
		settings.spread = settings.lopsided = 0;
		simulation_options options = told({}, settings, true);
		options.town.government.vaccine_uptake = 0.5;
		options.town.government.vaccine_a_day = a_day;
		return options; //there is a vaccine from day 1: see governed_town
	}
}

TEST("approval: with nothing depending on it, whoever complied keeps to every rule, however bad things are")
{
	approval_settings strong = switched_on();
	for (double& strength : strong.by_approval) strength = 1;
	for (double& strength : strong.by_worry) strength = 1;
	simulation_options unmoved = governed_town(true), waiting = governed_town(true);
	waiting.town.approval = strong;
	for (const simulation_options& options : { governed_town(false), unmoved, waiting })
	{
		Simulation simulation(options);
		if (options.town.approval.on && options.town.approval.by_approval[0] == 0) a_day(*simulation.approval, 1, -0.3, true);
		for (size_t i = 0; i < PEOPLE; i++)
		{
			for (size_t m = 0; m < government_settings::MEASURES; m++)
			{
				CHECK_EQUAL(simulation.governance->keeps_to(i, (measure)m), simulation.governance->complies(i));
			}
		}
	}
}

TEST("approval: with some mix, people keep to one rule and not another")
{
	approval_settings settings = switched_on();
	settings.mix = 1;
	for (choice what : { choice::MASKS, choice::NO_MIXING, choice::STAY_AT_HOME }) settings.by_approval[(size_t)what] = 1;
	for (const std::vector<measure>& ordered : { std::vector<measure>{ measure::NO_MIXING }, { measure::STAY_AT_HOME },
		{ measure::NO_MIXING, measure::STAY_AT_HOME } })
	{
		Simulation simulation(told(ordered, settings));
		simulation.governance->pass_a_minute(0, simulation.places, simulation.agents);
		a_day(*simulation.approval, 1, -0.1, false);
		bool mixing_ordered = simulation.governance->in_force().has(measure::NO_MIXING);
		bool home_ordered = simulation.governance->in_force().has(measure::STAY_AT_HOME);
		size_t one_and_not_the_other = 0;
		for (size_t i = 0; i < PEOPLE; i++)
		{
			bool m = simulation.approval->follows(i, choice::NO_MIXING), h = simulation.approval->follows(i, choice::STAY_AT_HOME);
			CHECK_EQUAL(simulation.governance->may_mix(i), !((mixing_ordered && m) || (home_ordered && h)));
			CHECK_EQUAL(simulation.governance->may_go_to(i, building_type::PUB, false), !(home_ordered && h));
			if (mixing_ordered && home_ordered && m && !h)
			{
				one_and_not_the_other++;
				CHECK(simulation.governance->may_go_to(i, building_type::PUB, false) && !simulation.governance->may_mix(i));
			}
		}
		if (mixing_ordered && home_ordered) CHECK(one_and_not_the_other > 0); //about 40
	}
}

TEST("approval: what people think and fear decides who takes the vaccine, whatever the mix")
{
	struct row { double change, by_approval, by_worry, worry_close; size_t say_yes; };
	const row rows[] = {
		{ -0.2525, 1, 0, 0, 50 },
		{ 0, 1, 0, 0, 100 },
		{ 0.2475, 1, 0, 0, 150 },
		{ -1, 0, 1, 0.2475, 150 }, //frightened, and thinking nothing of the government
	};
	std::vector<bool> before(PEOPLE, false);
	for (size_t r = 0; r < 4; r++)
	{
		std::vector<bool> at_no_mix;
		for (double mix : { 0.0, 1.0 })
		{
			approval_settings settings = switched_on();
			settings.mix = mix;
			settings.by_approval[(size_t)choice::VACCINE] = rows[r].by_approval;
			settings.by_worry[(size_t)choice::VACCINE] = rows[r].by_worry;
			settings.worry_close = rows[r].worry_close;
			Simulation simulation(offered_a_vaccine(settings, 1));
			simulation.governance->pass_a_minute(0, simulation.places, simulation.agents);
			a_day(*simulation.approval, 1, rows[r].change, rows[r].worry_close > 0);
			simulation.governance->pass_a_minute(1440, simulation.places, simulation.agents);
			size_t say_yes = 0, vaccinated = 0;
			std::vector<bool> had_it(PEOPLE);
			for (size_t i = 0; i < PEOPLE; i++)
			{
				bool yes = simulation.approval->follows(i, choice::VACCINE);
				say_yes += yes;
				had_it[i] = simulation.governance->vaccinated(i);
				vaccinated += had_it[i];
				CHECK_EQUAL(had_it[i], can_be_asked(simulation, i) && yes);
			}
			CHECK_EQUAL(say_yes, rows[r].say_yes);
			CHECK_EQUAL((size_t)simulation.governance->doses_given(), vaccinated); //a refusal used no dose
			if (mix == 0) at_no_mix = had_it;
			else CHECK(had_it == at_no_mix);
		}
		if (r < 3)
		{
			for (size_t i = 0; i < PEOPLE; i++) CHECK(!before[i] || at_no_mix[i]);
			before = at_no_mix;
		}
	}
}

TEST("approval: people are asked about the vaccine once, and only when there is a dose for them")
{
	approval_settings settings = switched_on();
	settings.by_approval[(size_t)choice::VACCINE] = 1;
	Simulation simulation(offered_a_vaccine(settings, 0.05));
	auto pass = [&](int day) { simulation.governance->pass_a_minute(day * 1440, simulation.places, simulation.agents); };
	pass(0);
	a_day(*simulation.approval, 1, -0.2525, false);
	pass(1);
	CHECK_EQUAL(simulation.governance->doses_given(), 10u); //refusals used none

	auto hospital_staff = [&](size_t i)
	{
		const person_plan& plan = simulation.population.people[i];
		return plan.staff && plan.daily_place != NOWHERE && simulation.places.at((size_t)plan.daily_place).type == building_type::HOSPITAL;
	};
	int youngest = 1000;
	std::vector<bool> said_yes(PEOPLE);
	for (size_t i = 0; i < PEOPLE; i++)
	{
		said_yes[i] = simulation.approval->follows(i, choice::VACCINE);
		if (simulation.governance->vaccinated(i) && !hospital_staff(i)) youngest = std::min(youngest, (int)simulation.population.people[i].age);
	}
	CHECK(youngest < 1000);

	a_day(*simulation.approval, 2, 1, false);
	for (size_t i = 0; i < PEOPLE; i++) CHECK(simulation.approval->follows(i, choice::VACCINE));
	for (int day = 2; day <= 30; day++) pass(day);
	size_t asked_later = 0;
	for (size_t i = 0; i < PEOPLE; i++)
	{
		if (!can_be_asked(simulation, i) || hospital_staff(i)) continue;
		int age = (int)simulation.population.people[i].age;
		if (age < youngest) //no dose was left for them on day 1, so they had not been asked
		{
			asked_later++;
			CHECK(simulation.governance->vaccinated(i));
		}
		else if (age > youngest) CHECK_EQUAL(simulation.governance->vaccinated(i), (bool)said_yes[i]);
	}
	CHECK(asked_later > 0);
}

TEST("approval: with nothing depending on it, the same people are vaccinated on the same day")
{
	approval_settings off, on = switched_on();
	Simulation without(offered_a_vaccine(off, 0.013)), with(offered_a_vaccine(on, 0.013));
	for (int day = 0; day <= 60; day++)
	{
		if (day > 0) a_day(*with.approval, day, -0.1, true);
		without.governance->pass_a_minute(day * 1440, without.places, without.agents);
		with.governance->pass_a_minute(day * 1440, with.places, with.agents);
		for (size_t i = 0; i < PEOPLE; i++) CHECK_EQUAL(with.governance->vaccinated(i), without.governance->vaccinated(i));
		CHECK_EQUAL(with.governance->doses_given(), without.governance->doses_given());
	}
	CHECK(without.governance->doses_given() > 0);
	bool somebody_missed = false;
	for (size_t i = 0; i < PEOPLE; i++) somebody_missed = somebody_missed || (can_be_asked(without, i) && !without.governance->vaccinated(i));
	CHECK(somebody_missed);
}

TEST("approval: people who stop following take their masks off, and by_worry alone puts none on unless they are ordered")
{
	auto fill_the_supermarket = [](Simulation& simulation) -> const Places::building&
	{
		size_t shop = 0;
		while (simulation.places.at(shop).type != building_type::SUPERMARKET || simulation.places.at(shop).station
			|| simulation.places.at(shop).vehicle) shop++;
		for (auto& agent : simulation.agents) simulation.places.leave(*agent);
		for (auto& agent : simulation.agents) simulation.places.enter(shop, *agent, false);
		CHECK(simulation.places.at(shop).inside.size() > 40);
		return simulation.places.at(shop);
	};

	approval_settings settings = switched_on();
	settings.lopsided = 0;
	settings.by_approval[(size_t)choice::MASKS] = 1;
	Simulation simulation(told({ measure::MASKS }, settings));
	const Places::building& shop = fill_the_supermarket(simulation);
	auto covered_as_they_keep_to_it = [&]
	{
		for (const Agent* agent : shop.inside)
		{
			bool old_enough = simulation.population.people[agent->number()].age >= 11;
			CHECK_EQUAL(agent->lets_out() < 1, simulation.governance->keeps_to(agent->number(), measure::MASKS) && old_enough);
		}
	};
	simulation.governance->pass_a_minute(0, simulation.places, simulation.agents);
	covered_as_they_keep_to_it();
	for (const Agent* agent : shop.inside)
	{
		CHECK_EQUAL(simulation.governance->keeps_to(agent->number(), measure::MASKS), simulation.governance->complies(agent->number()));
	}

	a_day(*simulation.approval, 1, -0.3, false);
	simulation.governance->pass_a_minute(1440, simulation.places, simulation.agents);
	covered_as_they_keep_to_it();
	size_t stopped = 0;
	for (const Agent* agent : shop.inside)
	{
		stopped += simulation.governance->complies(agent->number()) && !simulation.governance->keeps_to(agent->number(), measure::MASKS);
	}
	CHECK(stopped > 0);

	approval_settings afraid = switched_on();
	afraid.by_worry[(size_t)choice::MASKS] = 1;
	afraid.worry_close = 1;
	afraid.fear_mask = 0; //which is what puts masks on without an order
	Simulation unordered(told({}, afraid));
	const Places::building& other = fill_the_supermarket(unordered);
	a_day(*unordered.approval, 1, 0, true);
	unordered.governance->pass_a_minute(0, unordered.places, unordered.agents);
	for (const Agent* agent : other.inside) CHECK_EQUAL(agent->lets_out(), 1.0);
}

namespace
{
	// Where someone with this strength of fear has had a day of it, thinking nothing of the government, and Behaviour has been told.
	approval_settings frightened_distrusters(choice what)
	{
		approval_settings settings = switched_on();
		settings.worry_close = 1;
		settings.by_worry[(size_t)what] = 0.5;
		settings.by_approval[(size_t)what] = 1;
		return settings;
	}
}

TEST("approval: a frightened person who distrusts the government stays in, with nobody asking")
{
	for (choice what : { choice::STAY_AT_HOME, choice::NO_MIXING })
	{
		town_hall hall(frightened_distrusters(what));
		for (size_t i = 0; i < PEOPLE; i++)
		{
			hall.news[i].someone_close_ill = true;
			for (P part : ALL_PARTS) hall.approval.nudge(i, part, -5);
		}
		hall.days(1);
		Behaviour& behaviour = hall.simulation.behaviour;
		behaviour.set_approval(&hall.approval);
		size_t afraid = 0;
		for (size_t i = 0; i < PEOPLE; i++)
		{
			bool a = what == choice::STAY_AT_HOME ? hall.approval.stays_in_unasked(i) : hall.approval.keeps_apart_unasked(i);
			bool in = a && what == choice::STAY_AT_HOME;
			afraid += a;
			CHECK_EQUAL(behaviour.may_go_to(i, building_type::PUB, false), !in);
			CHECK(behaviour.may_go_to(i, building_type::SUPERMARKET, false));
			CHECK_EQUAL(behaviour.may_go_to(i, building_type::SUPERMARKET, true), !in);
			CHECK_EQUAL(behaviour.may_meet(i), !a);
		}
		CHECK_EQUAL(afraid, 100u);
	}
}

TEST("approval: an order does not free those who would stay in anyway")
{
	simulation_options options = told({ measure::STAY_AT_HOME }, frightened_distrusters(choice::STAY_AT_HOME));
	options.town.government.compliance = 0.3;
	Simulation simulation(options);
	simulation.governance->pass_a_minute(0, simulation.places, simulation.agents);
	a_day(*simulation.approval, 1, -5, true);
	size_t freed_by_the_order_alone = 0;
	for (size_t i = 0; i < PEOPLE; i++)
	{
		if (!simulation.approval->stays_in_unasked(i)) continue;
		CHECK(!simulation.behaviour.may_go_to(i, building_type::PUB, false));
		if (!simulation.approval->follows(i, choice::STAY_AT_HOME))
		{
			freed_by_the_order_alone++;
			CHECK(simulation.governance->may_go_to(i, building_type::PUB, false));
		}
	}
	CHECK(freed_by_the_order_alone > 0);
}

TEST("approval: in a frightened town with no government the pub is empty and the supermarket is not")
{
	for (double strength : { 0.0, 1.0 })
	{
		simulation_options options = governed_town(true);
		options.town.government = government_settings(); //nobody governs
		options.town.approval.worry_seen = 1;            //one day of rising illness, and everyone is as frightened as can be
		options.town.approval.worry_at = 0.001;
		options.town.approval.by_worry[(size_t)choice::STAY_AT_HOME] = strength;
		Simulation simulation(options);
		CHECK(simulation.governance == nullptr);
		simulation.step(); //the first midnight, before anyone is ill, so that there is a rise to see
		simulation.infection->start_them_off({ simulation.agents.begin(), simulation.agents.begin() + 20 });
		size_t pub = 0, supermarket = 0;
		for (int minute = 1; minute < 3 * 1440; minute++)
		{
			simulation.step();
			if (minute < 1440 + 420) continue;
			for (const Places::building& place : simulation.places.all())
			{
				if (place.station || place.vehicle) continue;
				if (place.type == building_type::PUB) pub += place.inside.size() - place.staff_inside;
				if (place.type == building_type::SUPERMARKET) supermarket += place.inside.size() - place.staff_inside;
			}
		}
		if (strength == 0) CHECK(pub > 0);
		else
		{
			CHECK_EQUAL(pub, 0u);
			CHECK(supermarket > 0);
		}
	}
}

TEST("approval: with no strengths and no mix, a run with it is the same run, draw for draw")
{
	auto run = [](const simulation_options& options)
	{
		Simulation simulation(options);
		CHECK_EQUAL(simulation.approval != nullptr, options.town.approval.on);
		simulation.infection->start_them_off({ simulation.agents.begin(), simulation.agents.begin() + 20 });
		fingerprint so_far;
		for (int minute = 0; minute < 3 * 1440; minute++)
		{
			simulation.step();
			if (minute % 60 == 59) so_far.add_everyone(simulation);
		}
		CHECK_EQUAL(orders_in_force(simulation), "11111111"); //a match while nothing is ordered would prove little
		CHECK(simulation.governance->doses_given() > 0);
		so_far.add_next_draw();
		return so_far.value();
	};
	//fear keeps some off work and puts masks on some whatever the strengths, unless those chances are 0 too
	auto unafraid = [](simulation_options options) { options.town.approval.fear_absent = options.town.approval.fear_mask = 0; return options; };
	uint64_t without = run(governed_town(false));
	CHECK_EQUAL(run(unafraid(governed_town(true))), without);
	//a vaccine for everyone on the second day, that works at once, so that who has it shows
	auto quick = [](simulation_options options)
	{
		options.town.government.vaccine_uptake = 0.5;
		options.town.government.vaccine_a_day = 1;
		options.town.government.vaccine_takes = 0;
		return options;
	};
	uint64_t half_say_yes = run(quick(governed_town(false)));
	CHECK_EQUAL(run(quick(unafraid(governed_town(true)))), half_say_yes);
	simulation_options frightened = quick(unafraid(governed_town(true)));
	frightened.town.approval.worry_close = 1;
	frightened.town.approval.by_worry[(size_t)choice::VACCINE] = 1;
	CHECK(run(frightened) != half_say_yes);
	simulation_options mixed = unafraid(governed_town(true)); //but who keeps to which order does
	mixed.town.approval.mix = 1;
	CHECK(run(mixed) != without);
}

TEST("approval: people hear about the day that has just ended")
{
	Simulation simulation(governed_town(true));
	auto midnight = [&] { do simulation.step(); while (simulation.minute_of_day() != 1); }; //to the end of the first minute of the next day
	midnight();
	CHECK_EQUAL(simulation.approval->day(), 0);

	//The first day is a Monday, and by its end the pub, the school and most of the office have been shut to them for it
	simulation.infection->start_them_off({ simulation.agents.begin(), simulation.agents.begin() + 20 });
	for (int i = 0; i < 20; i++) simulation.agents[(size_t)i]->set_ready_for_care(true);
	midnight();
	CHECK_EQUAL(simulation.approval->day(), 1);
	size_t lost_pay = 0;
	for (size_t i = 0; i < simulation.agents.size(); i++)
	{
		const person_plan& plan = simulation.population.people[i];
		bool shut = plan.daily_place != NOWHERE && !plan.rests_on(CONSTANTS::DAY_OF_THE_WEEK::MONDAY)
			&& simulation.governance->sent_home(i, simulation.places.at((size_t)plan.daily_place));
		double usual = simulation.approval->usual(i);
		CHECK(simulation.approval->part(i, P::PATIENCE) < usual); //everyone is told to stay at home
		CHECK(simulation.approval->part(i, P::FAIRNESS) <= usual + 1e-9);
		if (shut) CHECK(simulation.approval->part(i, P::FAIRNESS) < usual);
		CHECK_EQUAL(simulation.approval->part(i, P::MONEY) < usual, simulation.money->lost(i) > 0);
		lost_pay += simulation.money->lost(i) > 0;
	}
	CHECK(lost_pay > 0);
	approval_summary now = simulation.approval->summary();
	CHECK(now.news.governed);
	CHECK(now.news.visibly_ill > 0.05);
	CHECK(now.news.no_bed > 0.5); //twenty of them, and two beds
	CHECK(now.fear > 0);
}

TEST("approval: the government hears how angry the public was at a poll a week ago")
{
	struct Listens : Government // orders nothing, and keeps what it was told
	{
		std::vector<double>* heard;
		explicit Listens(std::vector<double>* into) : heard(into) {}
		orders decide(const situation& today) override { heard->push_back(today.public_anger); return orders(); }
	};
	for (bool on : { true, false })
	{
		std::vector<double> heard, approval;
		simulation_options options = governed_town(on);
		options.government = [&heard](const government_settings&) { return std::make_unique<Listens>(&heard); };
		Simulation simulation(options);
		for (int day = 0; day < 22; day++)
		{
			if (on)
			{
				if (day > 0) a_day(*simulation.approval, day, -0.01, false); // lower every day, so no two polls agree
				approval.push_back(simulation.approval->summary().approval);
			}
			simulation.governance->pass_a_minute((uint32_t)day * 1440, simulation.places, simulation.agents);
		}
		CHECK_EQUAL(heard.size(), 22u);
		heard.resize(22);
		for (size_t day = 0; day < heard.size(); day++)
		{
			//polled on days 0, 7, 14 and so on, and each is heard a week later
			CHECK_EQUAL(heard[day], !on || day < 7 ? 0.0 : 1 - approval[day / 7 * 7 - 7]);
		}
		if (on) CHECK(heard[7] < heard[14] && heard[14] < heard[21]);
	}
}

TEST("approval: a run writes a line a day, and a town without it writes nothing")
{
	namespace fs = std::filesystem;
	std::string path = temp_file("covidsim_approval_run.cvsn");
	fs::path start = fs::current_path(), folder = fs::temp_directory_path() / "covidsim_approval_run";
	for (bool on : { true, false })
	{
		CHECK_EQUAL(save_scenario(governed_town(on).town, path), "");
		fs::remove_all(folder);
		fs::create_directories(folder);
		fs::current_path(folder);
		std::string command = std::string("\"") + COVIDSIM_EXE + "\" --seed 1 --days 2 --scenario \"" + path + "\" > run.txt";
#ifdef _WIN32
		command = "\"" + command + "\"";
#endif
		CHECK_EQUAL(std::system(command.c_str()), 0);
		std::vector<std::string> lines;
		for (auto& entry : fs::recursive_directory_iterator(folder))
		{
			if (entry.path().filename() != "approval.csv") continue;
			std::ifstream file(entry.path());
			for (std::string line; std::getline(file, line);) lines.push_back(line);
		}
		CHECK_EQUAL(lines.size(), on ? 3u : 0u);
		if (lines.size() == 3)
		{
			CHECK_EQUAL(lines[0].rfind("day,approval,trust,worry,patience,money,fairness,fear,", 0), 0u);
			CHECK_EQUAL(lines[2].rfind("1,", 0), 0u);
			CHECK_EQUAL(std::count(lines[1].begin(), lines[1].end(), ','), std::count(lines[0].begin(), lines[0].end(), ','));
		}
		fs::current_path(start);
	}
	fs::remove_all(folder);
	fs::remove(path);
}

TEST("approval: the chance of staying off for fear is saved, scripted and undone, and costs no bytes at its usual value")
{
	scenario_editor editor;
	editor.start(scenario());
	std::ostringstream out;
	CHECK_EQUAL(run_command(editor, "set approval on", out), "");
	std::string path = temp_file("covidsim_fear_absent.cvsn");
	CHECK_EQUAL(save_scenario(editor.town(), path), "");
	auto usual = std::filesystem::file_size(path);
	CHECK(!run_command(editor, "set approval.fear_absent 1.5", out).empty());
	CHECK_EQUAL(run_command(editor, "set approval.fear_absent 0.32", out), "");
	CHECK_EQUAL(save_scenario(editor.town(), path), "");
	CHECK_EQUAL(std::filesystem::file_size(path), usual + 8);
	scenario loaded;
	CHECK_EQUAL(load_scenario(loaded, path), "");
	CHECK_EQUAL(loaded.approval.fear_absent, 0.32);
	CHECK(describe_scenario(loaded).find("approval.fear_absent = 0.32\n") != std::string::npos);
	CHECK_EQUAL(run_command(editor, "undo", out), "");
	CHECK_EQUAL(editor.town().approval.fear_absent, 0.005);
	std::filesystem::remove(path);
}

TEST("approval: a frightened person stays off work or school at a chance of 1, a calm one does not, and it is settled once a day")
{
	for (bool frightened : { false, true })
	{
		simulation_options options = governed_town(true);
		options.town.government = government_settings();
		options.town.approval.worry_close = 1;
		options.town.approval.fear_absent = 1;
		Simulation simulation(options);
		a_day(*simulation.approval, 1, 0, frightened);
		auto where = [&](size_t i, uint32_t minute, CONSTANTS::DAY_OF_THE_WEEK day)
		{
			return simulation.behaviour.where_to_be(i, minute, (int)(minute % 1440), day, 0.5, simulation.places, *simulation.agents[i]);
		};
		std::vector<size_t> due;
		for (size_t i = 0; i < PEOPLE; i++)
		{
			const person_plan& plan = simulation.population.people[i];
			if (plan.daily_place == NOWHERE || plan.rests_on(CONSTANTS::DAY_OF_THE_WEEK::MONDAY) || plan.rests_on(CONSTANTS::DAY_OF_THE_WEEK::TUESDAY)
				|| !between_times(600, plan.shift_starts, plan.shift_ends)) continue;
			due.push_back(i);
			int home = plan.house == NOWHERE ? NOWHERE : (int)simulation.population.houses[(size_t)plan.house];
			CHECK_EQUAL(where(i, 600, CONSTANTS::DAY_OF_THE_WEEK::MONDAY), frightened ? home : plan.daily_place);
		}
		CHECK(due.size() > 50);
		CHECK_EQUAL(simulation.behaviour.stayed_off().size(), frightened ? due.size() : 0u);

		//news that comes during the day changes nothing until the next one
		a_day(*simulation.approval, 2, 0, !frightened);
		for (size_t i : due)
		{
			const person_plan& plan = simulation.population.people[i];
			CHECK_EQUAL(where(i, 601, CONSTANTS::DAY_OF_THE_WEEK::MONDAY) == plan.daily_place, !frightened);
		}
		if (!frightened)
		{
			for (size_t i : due) CHECK(where(i, 1440 + 600, CONSTANTS::DAY_OF_THE_WEEK::TUESDAY) != simulation.population.people[i].daily_place);
		}
	}
}

TEST("approval: fear keeps nobody off at a chance of 0, and those it does keep off are written down")
{
	auto run = [](bool approval_on, double chance, double* absences)
	{
		simulation_options options = governed_town(approval_on);
		options.town.government = government_settings();
		options.town.approval.worry_seen = 1;
		options.town.approval.worry_at = 0.001;
		options.town.approval.fear_absent = chance;
		options.town.approval.fear_mask = 0;
		Simulation simulation(options);
		simulation.step(); //the first midnight, before anyone is ill, so that there is a rise to see
		simulation.infection->start_them_off({ simulation.agents.begin(), simulation.agents.begin() + 20 });
		fingerprint so_far;
		int seen = 0;
		for (int minute = 1; minute <= 3 * 1440; minute++)
		{
			simulation.step();
			if (minute % 60 == 59) so_far.add_everyone(simulation);
			if (simulation.approval != nullptr && simulation.approval->day() > seen)
			{
				seen = simulation.approval->day();
				*absences += simulation.approval->summary().news.stayed_off;
			}
		}
		so_far.add_next_draw();
		return so_far.value();
	};
	double none = 0, zero = 0, one = 0;
	uint64_t without = run(false, 0, &none);
	CHECK_EQUAL(run(true, 0, &zero), without);
	CHECK(run(true, 1, &one) != without);
	CHECK_EQUAL(zero, 0.0);
	CHECK(one > 20);
}

TEST("approval: the chance of a mask out of fear is saved and undone, and costs no bytes at its usual value")
{
	scenario_editor editor;
	editor.start(scenario());
	std::ostringstream out;
	CHECK_EQUAL(run_command(editor, "set approval on", out), "");
	std::string path = temp_file("covidsim_fear_mask.cvsn");
	CHECK_EQUAL(save_scenario(editor.town(), path), "");
	auto usual = std::filesystem::file_size(path);
	CHECK(!run_command(editor, "set approval.fear_mask -0.1", out).empty());
	CHECK_EQUAL(run_command(editor, "set approval.fear_mask 0.4", out), "");
	CHECK_EQUAL(save_scenario(editor.town(), path), "");
	CHECK_EQUAL(std::filesystem::file_size(path), usual + 16); //it comes after the other, which goes with it
	scenario loaded;
	CHECK_EQUAL(load_scenario(loaded, path), "");
	CHECK(loaded == editor.town());
	CHECK(describe_scenario(loaded).find("approval.fear_mask = 0.4\n") != std::string::npos);
	CHECK_EQUAL(run_command(editor, "undo", out), "");
	CHECK_EQUAL(editor.town().approval.fear_mask, 0.3);
	std::filesystem::remove(path);
}

TEST("approval: how many wear a mask out of fear goes with how frightened they are, and is drawn afresh each day")
{
	for (double fear : { 0.0, 0.5, 1.0 })
	{
		for (double chance : { 0.0, 0.3, 1.0 })
		{
			approval_settings settings = switched_on();
			settings.worry_close = fear;
			settings.fear_mask = chance;
			town_hall hall(settings);
			for (person_news& news : hall.news) news.someone_close_ill = true;
			hall.days(1);
			size_t wearing = 0;
			std::vector<bool> first(PEOPLE);
			for (size_t i = 0; i < PEOPLE; i++) wearing += first[i] = hall.approval.masks_unasked(i);
			double expected = PEOPLE * chance * fear;
			if (expected == 0 || expected == PEOPLE) CHECK_EQUAL(wearing, (size_t)expected);
			else CHECK(wearing > expected / 2 && wearing < expected * 3 / 2);
			if (fear == 1 && chance == 0.3)
			{
				hall.days(1);
				size_t changed = 0;
				for (size_t i = 0; i < PEOPLE; i++) changed += hall.approval.masks_unasked(i) != first[i];
				CHECK(changed > 20);
			}
		}
	}
}

TEST("approval: the frightened wear a mask where one would be ordered, government or none, and an order takes none off")
{
	for (int government : { 0, 1, 2 }) //none, one that orders nothing, and one that orders masks
	{
		for (double chance : { 0.0, 1.0 })
		{
			approval_settings settings = switched_on();
			settings.worry_seen = 1;
			settings.worry_at = 0.001;
			settings.fear_absent = 0;
			settings.fear_mask = chance;
			simulation_options options = government == 2 ? told({ measure::MASKS }, settings) : told({}, settings);
			if (government == 0)
			{
				options.government = nullptr;
				options.town.government = government_settings();
			}
			Simulation simulation(options);
			CHECK_EQUAL(simulation.governance == nullptr, government == 0);
			simulation.step(); //the first midnight, before anyone is ill, so that there is a rise to see
			simulation.infection->start_them_off({ simulation.agents.begin(), simulation.agents.begin() + 20 });
			size_t wrong = 0, unasked = 0, bare_where_masks_go = 0;
			for (int minute = 1; minute < 2 * 1440 + 720; minute++)
			{
				simulation.step();
				for (size_t i = 0; i < PEOPLE; i++)
				{
					const Agent& agent = *simulation.agents[i];
					if (agent.get_infection_state() == Agent::infection_state::DEAD) continue;
					bool there = agent.get_inside() != NOWHERE && !agent.in_hospital()
						&& masks_worn_in(simulation.places.at((size_t)agent.get_inside()))
						&& simulation.population.people[i].age >= 11;
					bool ordered = government == 2 && simulation.governance->keeps_to(i, measure::MASKS);
					bool afraid = simulation.approval->masks_unasked(i);
					wrong += (agent.lets_out() < 1) != (there && (ordered || afraid));
					unasked += there && afraid && !ordered;
					bare_where_masks_go += there && agent.lets_out() == 1;
				}
			}
			CHECK_EQUAL(wrong, 0u);
			CHECK_EQUAL(unasked > 0, chance > 0);
			CHECK(bare_where_masks_go > 0); //before they were frightened, at the least, if not after
		}
	}
}

TEST("approval: masks worn unasked are counted, and at a chance of 0 the run is as it was")
{
	auto run = [](bool approval_on, double chance, double* masked)
	{
		simulation_options options = governed_town(approval_on);
		options.town.government = government_settings();
		options.town.approval.worry_seen = 1;
		options.town.approval.worry_at = 0.001;
		options.town.approval.fear_absent = 0;
		options.town.approval.fear_mask = chance;
		Simulation simulation(options);
		simulation.step();
		simulation.infection->start_them_off({ simulation.agents.begin(), simulation.agents.begin() + 20 });
		fingerprint so_far;
		int seen = 0;
		for (int minute = 1; minute <= 3 * 1440; minute++)
		{
			simulation.step();
			if (minute % 60 == 59) so_far.add_everyone(simulation);
			if (simulation.approval != nullptr && simulation.approval->day() > seen)
			{
				seen = simulation.approval->day();
				*masked += simulation.approval->summary().news.masked_unasked;
			}
		}
		so_far.add_next_draw();
		return so_far.value();
	};
	double none = 0, zero = 0, one = 0;
	uint64_t without = run(false, 0, &none);
	CHECK_EQUAL(run(true, 0, &zero), without);
	CHECK(run(true, 1, &one) != without);
	CHECK_EQUAL(zero, 0.0);
	CHECK(one > 100);
}
