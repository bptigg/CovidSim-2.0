#pragma once

// The quickest way from any stop to any other by the lines that run between them, changes and all, and which line to take
// first. It never changes once it is made: when the lines do, another is made.

#include <cstdint>
#include <vector>

class transit_network
{
public:
	static constexpr uint32_t NEVER = 1000000; // as good as no way at all

	struct stop
	{
		int number;               // among those the network is for, or -1 for one that it leaves out
		uint32_t minutes_to_next; // to the next stop along
		uint32_t minutes_back = 0; // and from there to here, if it is not the same; for a line that is not a loop
	};
	struct line
	{
		std::vector<stop> stops;  // none for one that is not running
		bool loop = false;
		uint32_t usual_wait = 0;
	};

	transit_network() = default;

	// With the waits, each ride is one hop, however many stops it passes, and costs the usual wait for it as well. Without,
	// people hop from each stop to the next and give no thought to waiting. Vehicles stand for so many minutes at each stop.
	transit_network(size_t stops, const std::vector<line>& lines, uint32_t minutes_at_stop, bool with_waits);

	bool empty() const { return m_stops == 0; }
	uint32_t minutes(size_t from, size_t to) const { return m_minutes[from * m_stops + to]; } // or NEVER
	int first_line(size_t from, size_t to) const { return m_first_line[from * m_stops + to]; } // to take, or -1
	int first_stop(size_t from, size_t to) const { return m_first_stop[from * m_stops + to]; } // where that hop ends, or -1

private:
	size_t m_stops = 0;
	std::vector<uint32_t> m_minutes; // from each stop to each other, laid out row by row, as are the others
	std::vector<int> m_first_line, m_first_stop;
};
