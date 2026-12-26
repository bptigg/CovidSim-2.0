#pragma once

// The spaces that cars may stand in, who may use them, and which are taken.
//
// Every car has a space of its own for the whole run: on the drive of its house, or at a kerb near by, where nobody else may
// then stand whether it is there or not. Everything else goes to whoever gets there first. Workplaces, schools and hospitals
// keep their spaces for their staff, and shops, pubs and the like for whoever is going there. Kerbs and car parks are for
// anyone. People getting in or out need no space.
//
// All the numbers are settings in the scenario, and none of them has a source. A town whose scenario sets no limits keeps
// no spaces here at all, only a count of the cars on each square.

#include <cstdint>
#include <functional>
#include <unordered_map>
#include <vector>

#include "Places.h"
#include "Routes.h"
#include "Scenario.h"

enum class parking_kind { DRIVE, KERB, STAFF, VISITORS, CAR_PARK, COUNT };

class Parking
{
public:
	// Spaces of one kind on one square.
	struct group
	{
		uint32_t x = 0, y = 0;
		parking_kind kind = parking_kind::KERB;
		int place = NOWHERE;     // the building it belongs to, if it does
		uint32_t spaces = 0;
		uint32_t reserved = 0;   // of those, for cars that are kept here
		uint32_t parked = 0;     // in the rest of them
		size_t turned_away = 0;  // times that somebody found it full

		bool full() const { return parked + reserved >= spaces; }
	};
	struct tally { size_t spaces = 0, taken = 0, most_taken = 0, turned_away = 0; }; // of all the spaces of one kind

	Parking() = default;
	Parking(const scenario& town, const Places& places);

	bool limited() const { return m_settings.limits; }
	const parking_settings& settings() const { return m_settings; }
	const std::vector<group>& groups() const { return m_groups; }
	const tally& all_of(parking_kind kind) const { return m_tallies[(size_t)kind]; }

	// Finds a space for one more car to be kept at this house, or NOWHERE. Has_drive says whether the house has one.
	int reserve_near(size_t house, bool has_drive, const Places& places, const Routes& routes);

	// Every group near enough to a place to be worth walking from, nearest first in a straight line, whoever may use it.
	const std::vector<uint32_t>& close_to(size_t place, const Places& places) const;

	// The nearest space to a place in a straight line, however far off, that anybody may use, is free now, and that suits:
	// suits(which). None is further than so many squares. NOWHERE if there is none.
	int nearest_free(uint32_t x, uint32_t y, double furthest, const std::function<bool(uint32_t)>& suits) const;

	// Takes a space for a car on this square, and gives it up again. The group is NOWHERE where there are no limits, or
	// for a car that has stopped where it may not. False, and nothing taken, if it is full. A car's own space never is.
	bool claim(uint32_t x, uint32_t y, int which, bool own);
	void release(uint32_t x, uint32_t y, int which, bool own);
	void turn_away(int which);
	int any_free_on(uint32_t x, uint32_t y) const; // that anybody may use

	uint32_t parked_at(uint32_t x, uint32_t y) const; // cars, whether they may be there or not

private:
	parking_settings m_settings;
	std::vector<group> m_groups;
	tally m_tallies[(size_t)parking_kind::COUNT];
	std::unordered_map<uint64_t, uint32_t> m_parked;              // cars on each square
	std::unordered_map<uint64_t, std::vector<uint32_t>> m_public; // groups on each square, but for drives
	std::unordered_map<size_t, uint32_t> m_drives;                // house to group
	std::unordered_map<uint64_t, uint32_t> m_chosen;              // spaces on squares where the scenario says how many
	uint32_t m_width = 0;
	mutable std::unordered_map<size_t, std::vector<uint32_t>> m_near;

	static uint64_t square(uint32_t x, uint32_t y) { return (uint64_t)x << 32 | y; }
	uint32_t add(uint32_t x, uint32_t y, parking_kind kind, int place, double spaces);
};
