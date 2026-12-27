#pragma once

// Which roads are closed or slower than usual, since when, until when, and who asked for it: the scenario, a government or
// a director. A road stays closed until everybody who closed it has opened it again, and where several slowdowns apply to
// the same stretch the slowest counts. So nobody undoes what somebody else asked for by lifting their own.
//
// Only what is ordered is kept here. Simulation looks once a minute and passes on what has changed to Routes, which works out
// what it does to journeys. So far only scenarios give any orders: a government or a director can do it through this.

#include <cstdint>
#include <string>
#include <vector>

#include "RoadNetwork.h"
#include "Scenario.h"

enum class road_owner : uint8_t { SCENARIO = 0, GOVERNMENT = 1, DIRECTOR = 2, COUNT };

class RoadOrders
{
public:
	// Roads are numbered as in the scenario.
	struct slowdown
	{
		uint32_t number = 0; // to lift it by; no two have the same
		road_owner owner = road_owner::SCENARIO;
		uint32_t starts = 0, ends = 0;
		std::vector<slower_part> parts; // one for each direction
	};

	RoadOrders() = default;
	explicit RoadOrders(const scenario& town); // with all that it has planned

	// These take effect at the start of the next minute, before anyone moves.
	void close(size_t road, road_owner whose);
	void reopen(size_t road, road_owner whose); // as far as they are concerned
	uint32_t slow(const scenario_slowdown& wanted, road_owner whose); // its number, or 0 if there is no such road or junction, or it is over before it starts
	bool lift(uint32_t number, road_owner whose); // before its time; false if they have none of that number

	bool closed_by(size_t road, road_owner whose) const;
	const std::vector<slowdown>& slowdowns() const { return m_slowdowns; } // under way or still to come

	// Does whatever is due by this minute of the run. Says whether it leaves other roads closed than it did last time, or other
	// slowdowns under way.
	struct changed { bool closures = false, slowdowns = false; };
	changed pass_to(uint32_t minute);
	const std::vector<bool>& closed() const { return m_closed; } // for each road
	std::vector<slower_part> slower() const;                     // every one under way

private:
	std::vector<scenario_road> m_roads;
	std::vector<uint8_t> m_closed_by;       // for each road, a bit for each owner
	std::vector<bool> m_closed;             // as it was last passed on
	std::vector<scenario_change> m_changes; // the scenario's, still to come, the next of them last
	std::vector<slowdown> m_slowdowns;
	std::vector<uint32_t> m_under_way;      // their numbers, as they were last passed on
	uint32_t m_next_number = 1;
	uint32_t m_minute = 0;
	uint32_t m_look_again = 0;              // when the next slowdown starts or ends, or 0 if any has been ordered or lifted since

	size_t find_road(const std::string& name) const;
};
