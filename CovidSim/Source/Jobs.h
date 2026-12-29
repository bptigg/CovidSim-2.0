#pragma once

// The jobs in the town that nobody has, and who gets them. A job comes free when a sentence costs someone theirs, and
// goes to somebody without work, so a town never has more jobs than it began with. All luck is looked up, not drawn.

#include <cstdint>
#include <deque>
#include <functional>
#include <utility>
#include <vector>

// A place of work, with the hours and the days off that go with it.
struct job
{
	int place = -1; // a place number
	uint32_t shift_starts = 0, shift_ends = 0;
	uint8_t rest_days = 0; // one bit per day, Monday first
};

class Jobs
{
public:
	void comes_free(const job& one) { m_free.push_back(one); }
	size_t free() const { return m_free.size(); }

	// Call once a day. Each of those looking, in person order, has this chance of the job that has been free longest.
	std::vector<std::pair<size_t, job>> fill(uint32_t seed, uint32_t day, double chance, size_t people,
		const std::function<bool(size_t)>& looking);

private:
	std::deque<job> m_free;
};
