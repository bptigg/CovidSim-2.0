#include <cmath>

#include "harness.h"

#include "Routes.h"
#include "Simulation.h"

// The one calculation of ways and journey times that everything which travels asks. These pin down how each way of
// getting about measures the ground in a town without roads, because results from before there was one depend on it.

namespace
{
	scenario town_with(travel_settings travel)
	{
		scenario town;
		town.travel = travel;
		return town;
	}
}

TEST("routes: people walk up and across, and lose a little on the way")
{
	Routes wandering(town_with({}));
	CHECK_EQUAL(wandering.walk_minutes(2, 3, 5, 7), 7 * 1.2);
	Routes direct(town_with({ false, false, true, 10, false }));
	CHECK_EQUAL(direct.walk_minutes(2, 3, 5, 7), 8.0); // seven steps and a pause
	Routes never_stopping(town_with({ false, false, true, 0, false }));
	CHECK_EQUAL(never_stopping.walk_minutes(5, 7, 2, 3), 7.0);
}

TEST("routes: at a glance, people judge a walk by the straight line")
{
	for (bool with_purpose : { false, true })
	{
		Routes routes(town_with({ false, false, with_purpose, 10, false }));
		CHECK_EQUAL(routes.walk_at_a_glance(2, 3, 5, 7), 5.0);
		CHECK_EQUAL(routes.how_far(5, 7, 2, 3), 5.0);
		CHECK_EQUAL(routes.how_far_to_meet(2, 3, 5, 7), 5.0);
	}
}

TEST("routes: cars go in a straight line, in whole minutes")
{
	scenario town;
	town.cars.speed = 24;
	town.metres_per_square = 100; // four squares a minute
	Routes routes(town);
	CHECK_EQUAL(routes.drive_minutes(0, 0, 0, 0), 0u);
	CHECK_EQUAL(routes.drive_minutes(0, 0, 0, 8), 2u);
	CHECK_EQUAL(routes.drive_minutes(0, 0, 6, 8), 3u); // two and a half
	CHECK(routes.along_the_drive(0, 0, 6, 8, 0.0) == std::make_pair(0u, 0u));
	CHECK(routes.along_the_drive(6, 8, 0, 0, 0.5) == std::make_pair(3u, 4u));
	CHECK(routes.along_the_drive(0, 0, 6, 8, 1.0) == std::make_pair(6u, 8u));
}

TEST("routes: buses and trains go in a straight line, at the scenario's idea of their speed")
{
	Routes as_it_was(town_with({}));
	CHECK_EQUAL(as_it_was.ride_minutes(transport_type::BUS, 0, 0, 6, 8), 7u);    // at a square and a half a minute
	CHECK_EQUAL(as_it_was.ride_minutes(transport_type::TRAIN, 0, 0, 6, 8), 2u);
	CHECK_EQUAL(as_it_was.ride_minutes(transport_type::BUS, 4, 4, 4, 4), 1u);    // never no time at all
	scenario town = town_with({ false, false, false, 10, true });
	town.metres_per_square = 100;
	Routes real(town);
	CHECK_EQUAL(real.ride_minutes(transport_type::BUS, 0, 0, 6, 8), 3u);         // a kilometre at 20 an hour
	CHECK_EQUAL(real.ride_minutes(transport_type::TRAIN, 0, 0, 30, 40), 4u);     // five at 80, to the nearest minute
	CHECK(real.along_the_line(6, 8, 0, 0, 0.5) == std::make_pair(3u, 4u));
}

TEST("routes: someone on foot heads straight for where they are going")
{
	Routes routes{ scenario() };
	CHECK(routes.walk_towards(2, 3, 5, 7) == std::make_pair(5u, 7u));
	CHECK(routes.walk_towards(5, 7, 5, 7) == std::make_pair(5u, 7u));
}
