#include "Jobs.h"

#include "Keyed.h"

std::vector<std::pair<size_t, job>> Jobs::fill(uint32_t seed, uint32_t day, double chance, size_t people,
	const std::function<bool(size_t)>& looking)
{
	std::vector<std::pair<size_t, job>> hired;
	for (size_t i = 0; i < people && !m_free.empty(); i++)
	{
		if (!looking(i) || keyed::luck(seed, (uint32_t)i, day, (uint32_t)keyed::purpose::JOB_FOUND) >= chance) continue;
		hired.emplace_back(i, m_free.front());
		m_free.pop_front();
	}
	return hired;
}
