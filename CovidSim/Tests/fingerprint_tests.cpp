#include <sstream>

#include "harness.h"

#include "../Tools/fingerprint.h"
#include "Editor.h"
#include "EditorCommands.h"

namespace
{
	uint64_t two_days(const scenario& town, bool one_more_draw = false)
	{
		simulation_options options;
		options.seed = 4;
		options.town = town;
		Simulation simulation(options);
		fingerprint so_far;
		for (int minute = 0; minute < 2 * 1440; minute++)
		{
			simulation.step();
			if (minute % 60 == 59) so_far.add_everyone(simulation);
		}
		if (one_more_draw) rng::Luck();
		so_far.add_next_draw();
		return so_far.value();
	}

	scenario small_place()
	{
		scenario_editor editor;
		editor.start(scenario());
		std::ostringstream out;
		for (const char* command : { "fill house 0 0 4 4", "place shop 8 8 staff=6", "place park 10 3", "place work 12 12 staff=30 capacity=30" })
		{
			CHECK_EQUAL(run_command(editor, command, out), "");
		}
		scenario town = editor.town();
		town.people = 80;
		return town;
	}
}

TEST("fingerprint: the same run gives the same number, and a different one does not")
{
	scenario town = small_place(), changed = town;
	changed.meet_ups = 1; //friends ask each other along
	uint64_t usual = two_days(town);
	CHECK_EQUAL(two_days(town), usual);
	CHECK(two_days(changed) != usual);
}

TEST("fingerprint: one more number drawn is noticed, though nothing has come of it yet")
{
	scenario town = small_place();
	CHECK(two_days(town, true) != two_days(town));
}
