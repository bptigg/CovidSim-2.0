#pragma once

// How long it takes to get somewhere, by whatever means a person would really use: at the wheel if they have a car to
// hand, by bus or train if that is quicker, and otherwise on foot. This is the one estimate in the model. Everybody who
// works out when to set off uses it, and lateness is judged against it, so the two can never disagree.

#include "Agent.h"
#include "Cars.h"
#include "Places.h"
#include "Transport.h"
#include "Routes.h"

class Travel
{
public:
	// All of these must outlast it.
	Travel(const Places& places, const Transport& transport, const Cars& cars, const Routes& routes)
		: m_places(places), m_transport(transport), m_cars(cars), m_routes(routes) {}

	// From where they are now. Someone aboard something counts from where they got on, which is as well as they could
	// judge it. It allows for the longest wait for a bus, but not for one that is full, nor for a lift.
	double minutes_to(size_t person, int where, const Agent& agent) const;

	// The same from anywhere, for someone without a car.
	double minutes_without_a_car(uint32_t x, uint32_t y, int where) const;

	// And from one place to another, for later on: by car only if they have one out with them now.
	double minutes_between(size_t person, int from, int where) const;

private:
	const Places& m_places;
	const Transport& m_transport;
	const Cars& m_cars;
	const Routes& m_routes;
};
