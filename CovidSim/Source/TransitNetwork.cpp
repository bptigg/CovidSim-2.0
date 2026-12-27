#include "TransitNetwork.h"

#include "RouteGraph.h"

transit_network::transit_network(size_t stops, const std::vector<line>& lines, uint32_t minutes_at_stop, bool with_waits) : m_stops(stops)
{
	//Which lines stop where, and how long each hop takes
	std::vector<route_graph::way> hops;
	std::vector<uint32_t> minutes_of;
	std::vector<int> line_of;
	auto hop = [&](int from, int to, uint32_t minutes, size_t which)
	{
		if (from < 0 || to < 0) return;
		hops.push_back({ (uint32_t)from, (uint32_t)to, false });
		minutes_of.push_back(minutes);
		line_of.push_back((int)which);
	};
	auto back = [](const stop& from) { return from.minutes_back == 0 ? from.minutes_to_next : from.minutes_back; };
	for (size_t which = 0; which < lines.size(); which++)
	{
		const line& along = lines[which];
		size_t count = along.stops.size();
		if (with_waits)
		{
			auto ride = [&](size_t start, size_t step)
			{
				uint32_t minutes = along.usual_wait;
				size_t here = start;
				while (true)
				{
					size_t next = (here + step) % count;
					if (next == start || (!along.loop && (step == 1 ? here + 1 == count : here == 0))) return;
					minutes += (step == 1 ? along.stops[here].minutes_to_next : back(along.stops[next])) + minutes_at_stop;
					hop(along.stops[start].number, along.stops[next].number, minutes, which);
					here = next;
				}
			};
			for (size_t i = 0; i < count; i++)
			{
				ride(i, 1);
				if (!along.loop) ride(i, count - 1);
			}
			continue;
		}
		for (size_t i = 0; i < count; i++)
		{
			size_t next = (i + 1) % count;
			if (next == 0 && !along.loop) break;
			uint32_t minutes = along.stops[i].minutes_to_next + minutes_at_stop;
			hop(along.stops[i].number, along.stops[next].number, minutes, which);
			//a line that does not loop runs back the other way as well
			if (!along.loop) hop(along.stops[next].number, along.stops[i].number, back(along.stops[i]) + minutes_at_stop, which);
		}
	}

	m_minutes.assign(stops * stops, NEVER);
	m_first_line.assign(stops * stops, -1);
	m_first_stop.assign(stops * stops, -1);

	//One search from each stop, which is quick enough for a town's worth of them
	route_graph graph(stops, hops);
	std::vector<uint32_t> best;
	std::vector<uint32_t> came_from(stops), came_by(stops);
	for (size_t start = 0; start < stops; start++)
	{
		graph.quickest_from((uint32_t)start, minutes_of, NEVER, best, [&](uint32_t to, uint32_t from, uint32_t along)
		{
			came_from[to] = from;
			came_by[to] = along;
		});

		//Walk each way back to the start, so that we know the first hop to take
		for (size_t finish = 0; finish < stops; finish++)
		{
			m_minutes[start * stops + finish] = best[finish];
			if (finish == start || best[finish] >= NEVER) continue;
			size_t step = finish;
			while (came_from[step] != start) step = came_from[step];
			m_first_stop[start * stops + finish] = (int)step;
			m_first_line[start * stops + finish] = line_of[came_by[step]];
		}
	}
}
