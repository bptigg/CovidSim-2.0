#include "RideRecord.h"

RideRecord::RideRecord(size_t people, size_t lines, size_t stops) : m_people(people), m_by_line(lines), m_by_stop(stops) {}

void RideRecord::count(const traveller& who, size_t trips::*what)
{
	m_by_line[(size_t)who.line].*what += 1;
	m_by_stop[(size_t)who.stop].*what += 1;
}

void RideRecord::rides(size_t person, int to, int line, int stop, int last_stop)
{
	traveller& who = m_people[person];
	if (who.to < 0)
	{
		who = { to, line, stop, last_stop };
		count(who, &trips::started);
	}
	who.last_stop = last_stop;
}

void RideRecord::set_down(size_t person, int stop)
{
	if (m_people[person].last_stop == stop) finished(person);
}

void RideRecord::finished(size_t person)
{
	if (m_people[person].to < 0) return;
	count(m_people[person], &trips::finished);
	m_people[person] = traveller();
}

void RideRecord::lost(size_t person, bool at_stop)
{
	if (m_people[person].to < 0) return;
	count(m_people[person], &trips::lost);
	if (at_stop) count(m_people[person], &trips::lost_at_stop);
	m_people[person] = traveller();
}

void RideRecord::by_car(size_t person)
{
	if (m_people[person].to < 0) return;
	count(m_people[person], &trips::went_by_car);
	m_people[person] = traveller();
}

void RideRecord::left_behind(int line, int stop)
{
	m_by_line[(size_t)line].left_behind++;
	m_by_stop[(size_t)stop].left_behind++;
}
