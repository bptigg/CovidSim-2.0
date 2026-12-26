#include "Punctuality.h"

#include <algorithm>
#include <cstdlib>

namespace
{
	const int GIVEN_UP_ON = 4 * 60; //minutes after they were due, for someone who stopped trying to get there
	const int NEVER = -1;
}

Punctuality::Punctuality(const population_plan& population) : m_people(population.people.size())
{
	for (size_t i = 0; i < m_people.size(); i++)
	{
		int house = population.people[i].house;
		if (house != NOWHERE) m_people[i].home = (int)population.houses[(size_t)house];
	}
}

Punctuality::tally& Punctuality::tally::operator+=(const tally& other)
{
	journeys += other.journeys;
	late += other.late;
	stayed_on += other.stayed_on;
	left_late += other.left_late;
	misjudged += other.misjudged;
	never_there += other.never_there;
	left_in_time += other.left_in_time;
	left_in_time_and_late += other.left_in_time_and_late;
	minutes_late += other.minutes_late;
	minutes_early += other.minutes_early;
	return *this;
}

Punctuality::tally Punctuality::altogether() const
{
	tally all;
	for (const tally& one : m_tallies) all += one;
	return all;
}

void Punctuality::finish(traveller& who, int arrived)
{
	who.over = true;
	tally& count = m_tallies[(size_t)who.to.kind];
	count.journeys++;
	int late_by = arrived - who.to.due;
	bool late = arrived == NEVER || late_by > CALLED_LATE_AFTER;
	bool in_time = who.set_off + who.estimate <= who.to.due;
	if (in_time)
	{
		count.left_in_time++;
		count.left_in_time_and_late += late ? 1 : 0;
	}
	if (arrived == NEVER) count.never_there++;
	else (late_by > 0 ? count.minutes_late : count.minutes_early) += std::abs(late_by);
	if (!late) return;

	count.late++;
	bool as_they_reckoned = who.to.reckoned >= 0 && who.set_off + who.to.reckoned <= who.to.due;
	if (in_time || as_they_reckoned) count.misjudged++;
	else if (who.from_home) count.left_late++;
	else count.stayed_on++;
}

void Punctuality::watch(size_t person, uint32_t minute_count, const appointment& expected, const Agent& agent,
	const Places& places, const Travel& travel)
{
	traveller& who = m_people[person];
	int now = (int)minute_count;
	bool wanted = expected.kind != appointment::what::NOTHING;
	if (!who.over && !(wanted && expected.same_as(who.to)))
	{
		//They have stopped trying. If that was before they were due it was called off and nobody is late; if after,
		//they may only be waiting for the place to open, so give them a while.
		if (who.last_wanted < who.to.due) who.over = true;
		else if (wanted || now > who.to.due + GIVEN_UP_ON) finish(who, NEVER);
	}
	if (!wanted) return;

	auto [x, y] = agent.get_location();
	const Places::building& place = places.at((size_t)expected.where);
	int inside = agent.get_inside();
	bool at_the_door = x == place.x && y == place.y && (inside == NOWHERE || !places.at((size_t)inside).vehicle);
	if (!expected.same_as(who.to))
	{
		who.to = expected;
		who.set_off = now;
		who.estimate = travel.minutes_to(person, expected.where, agent);
		who.from_home = inside != NOWHERE && inside == who.home;
		who.over = at_the_door || expected.excused || expected.due <= who.estimate; //the last: the run began too late for them
	}
	who.last_wanted = now;
	if (!who.over && at_the_door) finish(who, now);
}
