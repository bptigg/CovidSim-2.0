#pragma once

// Junctions and the ways between them, with the one search for the quickest way that everything here uses. Roads and
// transport lines are both kept as one of these. What each way costs is kept apart from it, so that a way can become
// slower, or shut, without the shape of the graph changing.

#include <cstdint>
#include <functional>
#include <queue>
#include <utility>
#include <vector>

class route_graph
{
public:
	struct way { uint32_t from, to; bool both_ways; };
	struct way_out { uint32_t to; uint32_t along; }; // from a junction: to which other, along which way

	route_graph() = default;
	route_graph(size_t junctions, const std::vector<way>& ways)
	{
		m_first.assign(junctions + 1, 0);
		for (const way& one : ways)
		{
			m_first[one.from + 1]++;
			if (one.both_ways) m_first[one.to + 1]++;
		}
		for (size_t i = 1; i < m_first.size(); i++) m_first[i] += m_first[i - 1];
		m_ways.resize(m_first.back());
		std::vector<uint32_t> next(m_first.begin(), m_first.end() - 1);
		for (uint32_t i = 0; i < ways.size(); i++)
		{
			m_ways[next[ways[i].from]++] = { ways[i].to, i };
			if (ways[i].both_ways) m_ways[next[ways[i].to]++] = { ways[i].from, i };
		}
	}

	size_t junctions() const { return m_first.empty() ? 0 : m_first.size() - 1; }
	const way_out* begin(uint32_t junction) const { return m_ways.data() + m_first[junction]; }
	const way_out* end(uint32_t junction) const { return m_ways.data() + m_first[junction + 1]; }

	// The least it costs to get from one junction to each of the others, given the cost of each way. The totals are set to
	// the most they can be first, and stay there for any that cannot be reached; pass that value. Calls came(to, from, along)
	// whenever a better way to a junction is found, so the last call for each is the one that counts.
	template<typename Total, typename Cost, typename Came>
	void quickest_from(uint32_t start, const std::vector<Cost>& costs, Total unreachable, std::vector<Total>& totals, Came came) const
	{
		totals.assign(junctions(), unreachable);
		using reached = std::pair<Total, uint32_t>;
		std::priority_queue<reached, std::vector<reached>, std::greater<reached>> to_do;
		totals[start] = 0;
		to_do.push({ Total(0), start });
		while (!to_do.empty())
		{
			auto [total, here] = to_do.top();
			to_do.pop();
			if (total > totals[here]) continue;
			for (const way_out* next = begin(here); next != end(here); next++)
			{
				Total further = (Total)(total + costs[next->along]);
				if (further >= totals[next->to]) continue;
				totals[next->to] = further;
				came(next->to, here, next->along);
				to_do.push({ further, next->to });
			}
		}
	}

private:
	std::vector<uint32_t> m_first; // of each junction's ways out, in the list below
	std::vector<way_out> m_ways;
};
