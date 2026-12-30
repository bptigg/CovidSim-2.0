#include "Scenario.h"

#include "Roads.h"

#include <algorithm>
#include <bit>
#include <charconv>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <set>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>

namespace
{
	const std::string MAGIC = "CVSN";
	const uint16_t FORMAT_VERSION = 3; // version 1 is the text format of the first CovidSim
	const size_t HEADER_SIZE = 16;     // magic, version, two spare bytes, length of the rest, checksum
	const size_t CHECKSUM_AT = 12;

	const uint32_t MAX_PEOPLE = 10'000'000;
	const uint32_t MAX_GRID = 10'000;
	const uint32_t MAX_DAYS = 36'500;
	const uint32_t MAX_MINUTES = 100 * 365 * 1440;
	const uint32_t MINUTES_IN_DAY = 1440;

	std::string trim_zeros(std::string text)
	{
		if (text.find('.') == std::string::npos) return text;
		while (text.back() == '0') text.pop_back();
		if (text.back() == '.') text.pop_back();
		return text;
	}

	// CRC-32, as used by zip and png. Finds any single damaged byte, and nearly all other damage.
	uint32_t checksum(const std::string& bytes)
	{
		uint32_t crc = 0xFFFFFFFFu;
		for (size_t i = 0; i < bytes.size(); i++)
		{
			// the checksum cannot cover itself, so count it as zeros
			bool own_place = i >= CHECKSUM_AT && i < CHECKSUM_AT + 4;
			crc ^= own_place ? 0 : (uint8_t)bytes[i];
			for (int bit = 0; bit < 8; bit++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1)));
		}
		return ~crc;
	}

	// Numbers are always written lowest byte first, so files can be shared between any two computers.
	class writer
	{
	public:
		std::string bytes;

		template<typename T> void number(T value)
		{
			for (size_t i = 0; i < sizeof(T); i++) bytes += (char)(uint8_t)((uint64_t)value >> (8 * i));
		}
		void real(double value) { number(std::bit_cast<uint64_t>(value)); }
		void text(const std::string& value)
		{
			number((uint16_t)value.size());
			bytes += value;
		}
		void section(const std::string& tag, const writer& contents)
		{
			bytes += tag;
			number((uint32_t)contents.bytes.size());
			bytes += contents.bytes;
		}
	};

	// Throws rather than read past the end, whatever the file says.
	class reader
	{
		const std::string& m_bytes;
		size_t m_at;
		size_t m_end;
	public:
		reader(const std::string& bytes, size_t begin, size_t end) : m_bytes(bytes), m_at(begin), m_end(end) {}

		size_t left() const { return m_end - m_at; }
		size_t skip(size_t size)
		{
			if (size > left()) throw std::runtime_error("it ends too early");
			m_at += size;
			return m_at - size;
		}
		template<typename T> T number()
		{
			size_t from = skip(sizeof(T));
			uint64_t value = 0;
			for (size_t i = 0; i < sizeof(T); i++) value |= (uint64_t)(uint8_t)m_bytes[from + i] << (8 * i);
			return (T)value;
		}
		double real() { return std::bit_cast<double>(number<uint64_t>()); }
		std::string text()
		{
			size_t size = number<uint16_t>();
			return m_bytes.substr(skip(size), size);
		}
		std::string tag() { return m_bytes.substr(skip(4), 4); }
		reader part(size_t size)
		{
			size_t from = skip(size);
			return reader(m_bytes, from, from + size);
		}
		template<typename T> T type()
		{
			uint8_t value = number<uint8_t>();
			if (value >= (uint8_t)T::COUNT) throw std::runtime_error("it uses a type this version does not know");
			return (T)value;
		}
	};

	void write_info(writer& out, const scenario& town)
	{
		out.text(town.name);
		out.number(town.people);
		out.number(town.days);
		out.number(town.grid_size);
	}
	void read_info(reader& in, scenario& town)
	{
		town.name = in.text();
		town.people = in.number<uint32_t>();
		town.days = in.number<uint32_t>();
		town.grid_size = in.number<uint32_t>();
	}

	void write_disease(writer& out, const scenario& town)
	{
		const disease_profile& disease = town.disease;
		out.text(disease.name);
		out.real(disease.infection_radius);
		out.real(disease.infection_chance);
		out.number(disease.latent_min);
		out.number(disease.latent_max);
		out.number(disease.infectious_mean);
		out.number(disease.infectious_sd);
		out.number(disease.immunity_time);
		out.real(disease.immunity_loss_chance);
	}
	void read_disease(reader& in, scenario& town)
	{
		disease_profile& disease = town.disease;
		disease.name = in.text();
		disease.infection_radius = in.real();
		disease.infection_chance = in.real();
		disease.latent_min = in.number<uint32_t>();
		disease.latent_max = in.number<uint32_t>();
		disease.infectious_mean = in.number<uint32_t>();
		disease.infectious_sd = in.number<uint32_t>();
		disease.immunity_time = in.number<uint32_t>();
		disease.immunity_loss_chance = in.real();
	}

	void write_data(writer& out, const scenario& town)
	{
		out.text(town.population_pyramid);
		out.text(town.population_race_dist);
		out.text(town.adult_medical_data);
		out.text(town.child_medical_data);
	}
	void read_data(reader& in, scenario& town)
	{
		town.population_pyramid = in.text();
		town.population_race_dist = in.text();
		town.adult_medical_data = in.text();
		town.child_medical_data = in.text();
	}

	// Houses with gardens, as one bit each, in the order the buildings are listed. Older files have no such section
	// and so no gardens, and older versions of CovidSim skip it.
	void write_grid(writer& out, const scenario& town)
	{
		out.number(town.metres_per_square);
	}
	void read_grid(reader& in, scenario& town)
	{
		town.metres_per_square = in.number<uint32_t>();
	}
	void write_gardens(writer& out, const scenario& town)
	{
		out.number((uint32_t)town.buildings.size());
		uint8_t bits = 0;
		for (size_t i = 0; i < town.buildings.size(); i++)
		{
			if (town.buildings[i].garden) bits |= (uint8_t)(1 << (i % 8));
			if (i % 8 == 7 || i + 1 == town.buildings.size()) { out.number(bits); bits = 0; }
		}
	}
	void read_gardens(reader& in, scenario& town)
	{
		uint32_t count = in.number<uint32_t>();
		uint8_t bits = 0;
		for (uint32_t i = 0; i < count; i++)
		{
			if (i % 8 == 0) bits = in.number<uint8_t>();
			bool garden = (bits & (1 << (i % 8))) != 0;
			if (i < town.buildings.size()) town.buildings[i].garden = garden;
		}
	}
	// Hospitals with beds of their own for patients, by their place in the list of buildings. A town where none has any has
	// no such section, so its file is the same as it was before there were any.
	void write_beds(writer& out, const scenario& town)
	{
		uint32_t count = 0;
		for (auto& building : town.buildings) count += building.beds > 0 ? 1 : 0;
		if (count == 0) return;
		out.number(count);
		for (size_t i = 0; i < town.buildings.size(); i++)
		{
			if (town.buildings[i].beds == 0) continue;
			out.number((uint32_t)i);
			out.number(town.buildings[i].beds);
		}
	}
	void read_beds(reader& in, scenario& town)
	{
		for (uint32_t left = in.number<uint32_t>(); left > 0; left--)
		{
			uint32_t which = in.number<uint32_t>(), beds = in.number<uint32_t>();
			if (which >= town.buildings.size()) throw std::runtime_error("it has beds in a building that is not there");
			town.buildings[which].beds = beds;
		}
	}
	void write_buildings(writer& out, const scenario& town)
	{
		out.number((uint32_t)town.buildings.size());
		for (auto& building : town.buildings)
		{
			out.number((uint8_t)building.type);
			out.number((uint8_t)building.size);
			out.number(building.x);
			out.number(building.y);
			out.number(building.staff);
			out.number(building.capacity);
			out.number((uint16_t)building.opens);
			out.number((uint16_t)building.closes);
		}
	}
	void read_buildings(reader& in, scenario& town)
	{
		// lists grow as they are read, so a false count cannot ask for more memory than the file could fill
		for (uint32_t left = in.number<uint32_t>(); left > 0; left--)
		{
			scenario_building building;
			building.type = in.type<building_type>();
			building.size = in.type<building_size>();
			building.x = in.number<uint32_t>();
			building.y = in.number<uint32_t>();
			building.staff = in.number<uint32_t>();
			building.capacity = in.number<uint32_t>();
			building.opens = in.number<uint16_t>();
			building.closes = in.number<uint16_t>();
			town.buildings.push_back(building);
		}
	}

	void write_stations(writer& out, const scenario& town)
	{
		out.number((uint32_t)town.stations.size());
		for (auto& station : town.stations)
		{
			out.number((uint8_t)station.types.size());
			for (auto type : station.types) out.number((uint8_t)type);
			out.number(station.x);
			out.number(station.y);
			out.number(station.staff);
			out.number(station.capacity);
		}
	}
	void read_stations(reader& in, scenario& town)
	{
		for (uint32_t left = in.number<uint32_t>(); left > 0; left--)
		{
			scenario_station station;
			for (int types = in.number<uint8_t>(); types > 0; types--) station.types.push_back(in.type<transport_type>());
			station.x = in.number<uint32_t>();
			station.y = in.number<uint32_t>();
			station.staff = in.number<uint32_t>();
			station.capacity = in.number<uint32_t>();
			town.stations.push_back(station);
		}
	}

	void write_lines(writer& out, const scenario& town)
	{
		out.number((uint32_t)town.lines.size());
		for (auto& line : town.lines)
		{
			out.text(line.name);
			out.number((uint8_t)line.type);
			out.number(line.red);
			out.number(line.green);
			out.number(line.blue);
			out.number((uint8_t)line.loop);
			out.number((uint32_t)line.stops.size());
			for (auto stop : line.stops) out.number(stop);
		}
	}
	void read_lines(reader& in, scenario& town)
	{
		for (uint32_t left = in.number<uint32_t>(); left > 0; left--)
		{
			scenario_line line;
			line.name = in.text();
			line.type = in.type<transport_type>();
			line.red = in.number<uint8_t>();
			line.green = in.number<uint8_t>();
			line.blue = in.number<uint8_t>();
			line.loop = in.number<uint8_t>() != 0;
			for (uint32_t stops = in.number<uint32_t>(); stops > 0; stops--) line.stops.push_back(in.number<uint32_t>());
			town.lines.push_back(line);
		}
	}

	struct section
	{
		std::string tag;
		void (*write)(writer&, const scenario&);
		void (*read)(reader&, scenario&);
	};
	void write_ages(writer& out, const scenario& town)
	{
		out.number((uint8_t)age_bands::COUNT);
		for (double share : town.ages.percentage) out.real(share);
	}
	void read_ages(reader& in, scenario& town)
	{
		//a file from a version with more bands than this one cannot be used, rather than quietly losing people
		if (in.number<uint8_t>() != age_bands::COUNT) throw std::runtime_error("it uses age bands this version does not know");
		for (double& share : town.ages.percentage) share = in.real();
	}

	void write_air(writer& out, const scenario& town)
	{
		out.real(town.disease.indoor_multiplier);
		out.real(town.disease.outdoor_multiplier);
	}
	void read_air(reader& in, scenario& town)
	{
		town.disease.indoor_multiplier = in.real();
		if (in.left() >= sizeof(double)) town.disease.outdoor_multiplier = in.real(); // older files say only the indoor figure
	}

	// A town that says nothing about cars has no such section, so its file is the same as it was before there were any.
	void write_cars(writer& out, const scenario& town)
	{
		if (town.cars == car_settings()) return;
		out.real(town.cars.owned);
		out.real(town.cars.second_car);
		out.real(town.cars.drivers);
		out.number(town.cars.seats);
		out.real(town.cars.speed);
		out.number(town.cars.furthest_walk);
		out.real(town.cars.family_lifts);
		out.real(town.cars.friend_lifts);
		out.number(town.cars.out_of_their_way);
	}
	void read_cars(reader& in, scenario& town)
	{
		town.cars.owned = in.real();
		town.cars.second_car = in.real();
		town.cars.drivers = in.real();
		town.cars.seats = in.number<uint32_t>();
		town.cars.speed = in.real();
		town.cars.furthest_walk = in.number<uint32_t>();
		town.cars.family_lifts = in.real();
		town.cars.friend_lifts = in.real();
		town.cars.out_of_their_way = in.number<uint32_t>();
	}

	// Left out when every setting has its usual value.
	void write_parking(writer& out, const scenario& town)
	{
		if (town.parking == parking_settings()) return;
		out.number((uint8_t)town.parking.limits);
		out.real(town.parking.drives);
		out.number(town.parking.drive_spaces);
		out.real(town.parking.kerb);
		out.real(town.parking.kerb_on_roads);
		out.number(town.parking.kerb_without_roads);
		out.real(town.parking.at_work);
		out.real(town.parking.at_school);
		out.real(town.parking.at_hospital);
		out.real(town.parking.at_venues);
		out.number(town.parking.home_walk);
		out.number(town.parking.furthest_walk);
		out.number(town.parking.tries);
	}
	void read_parking(reader& in, scenario& town)
	{
		town.parking.limits = in.number<uint8_t>() != 0;
		town.parking.drives = in.real();
		town.parking.drive_spaces = in.number<uint32_t>();
		town.parking.kerb = in.real();
		town.parking.kerb_on_roads = in.real();
		town.parking.kerb_without_roads = in.number<uint32_t>();
		town.parking.at_work = in.real();
		town.parking.at_school = in.real();
		town.parking.at_hospital = in.real();
		town.parking.at_venues = in.real();
		town.parking.home_walk = in.number<uint32_t>();
		town.parking.furthest_walk = in.number<uint32_t>();
		town.parking.tries = in.number<uint32_t>();
	}

	void write_behaviour(writer& out, const scenario& town)
	{
		out.number((uint8_t)town.behaviour);
	}
	void read_behaviour(reader& in, scenario& town)
	{
		town.behaviour = in.type<behaviour_model>();
	}

	void write_health(writer& out, const scenario& town)
	{
		out.number((uint8_t)age_bands::COUNT);
		for (double chance : town.disease.hospital_chance.chance) out.real(chance);
		for (double chance : town.disease.death_chance.chance) out.real(chance);
		out.real(town.disease.death_without_care);
		out.real(town.disease.hospital_spread);
		out.real(town.disease.admitted_after);
		out.real(town.disease.isolation_spread);
		out.real(town.disease.outside_the_home);
	}
	void read_health(reader& in, scenario& town)
	{
		if (in.number<uint8_t>() != age_bands::COUNT) throw std::runtime_error("it uses age bands this version does not know");
		for (double& chance : town.disease.hospital_chance.chance) chance = in.real();
		for (double& chance : town.disease.death_chance.chance) chance = in.real();
		town.disease.death_without_care = in.real();
		town.disease.hospital_spread = in.real();
		town.disease.admitted_after = in.real();
		if (in.left() >= sizeof(double)) town.disease.isolation_spread = in.real(); //older files do not say
		if (in.left() >= sizeof(double)) town.disease.outside_the_home = in.real();
	}

	// A town where friends never ask each other along has no such section, so its file is the same as it was before they could.
	void write_meet_ups(writer& out, const scenario& town)
	{
		if (town.meet_ups != scenario().meet_ups) out.real(town.meet_ups);
	}
	void read_meet_ups(reader& in, scenario& town)
	{
		town.meet_ups = in.real();
	}

	// A town where people travel as they always did has no such section.
	void write_travel(writer& out, const scenario& town)
	{
		if (town.travel == travel_settings()) return;
		out.number((uint8_t)town.travel.leave_in_time);
		out.number((uint8_t)town.travel.leave_early_for_work);
		out.number((uint8_t)town.travel.walk_with_purpose);
		out.number(town.travel.pause_every);
		out.number((uint8_t)town.travel.real_speeds);
	}
	void read_travel(reader& in, scenario& town)
	{
		town.travel.leave_in_time = in.number<uint8_t>() != 0;
		town.travel.leave_early_for_work = in.number<uint8_t>() != 0;
		town.travel.walk_with_purpose = in.number<uint8_t>() != 0;
		town.travel.pause_every = in.number<uint32_t>();
		town.travel.real_speeds = in.number<uint8_t>() != 0;
	}

	// What the government is and how it behaves. A town that says nothing about its government has no such section, so
	// that its file is the same as it was before there were any.
	void write_government(writer& out, const scenario& town)
	{
		const government_settings& government = town.government;
		//what it does with benefits is saved with them, so does not count here
		government_settings without = government;
		const government_settings usual;
		std::copy(std::begin(usual.benefit_at), std::end(usual.benefit_at), without.benefit_at);
		std::copy(std::begin(usual.benefit_extra), std::end(usual.benefit_extra), without.benefit_extra);
		if (without == government_settings()) return;
		out.number((uint8_t)government.model);
		out.number((uint8_t)government_settings::LEVELS);
		for (double cases : government.cases_for_level) out.real(cases);
		for (double beds : government.beds_for_level) out.real(beds);
		out.number(government.fewest_cases);
		out.number(government.eases_after);
		out.number((uint8_t)government_settings::MEASURES);
		for (uint32_t level : government.measure_at) out.number((uint8_t)level);
		out.real(government.compliance);
		out.real(government.testing_finds);
		out.number(government.reports_take);
		out.real(government.key_workers);
		out.real(government.mask_protects_others);
		out.real(government.mask_protects_wearer);
		out.real(government.ppe_protects);
		out.real(government.ppe_stock);
		out.real(government.ppe_a_day);
		out.number(government.ppe_arrives_after);
		out.number(government.vaccine_ready);
		out.real(government.vaccine_a_day);
		out.real(government.vaccine_uptake);
		out.real(government.vaccine_against_catching);
		out.real(government.vaccine_against_illness);
		out.number(government.vaccine_takes);
	}
	void read_government(reader& in, scenario& town)
	{
		government_settings& government = town.government;
		government.model = in.type<government_model>();
		if (in.number<uint8_t>() != government_settings::LEVELS) throw std::runtime_error("it uses lockdown levels this version does not know");
		for (double& cases : government.cases_for_level) cases = in.real();
		for (double& beds : government.beds_for_level) beds = in.real();
		government.fewest_cases = in.number<uint32_t>();
		government.eases_after = in.number<uint32_t>();
		//measures are only ever added at the end, so a file from before the newest ones says nothing of them
		size_t measures = in.number<uint8_t>();
		if (measures > government_settings::MEASURES) throw std::runtime_error("it uses a measure this version does not know");
		for (size_t i = 0; i < government_settings::MEASURES; i++) government.measure_at[i] = i < measures ? in.number<uint8_t>() : 0;
		government.compliance = in.real();
		government.testing_finds = in.real();
		government.reports_take = in.number<uint32_t>();
		government.key_workers = in.real();
		government.mask_protects_others = in.real();
		government.mask_protects_wearer = in.real();
		government.ppe_protects = in.real();
		government.ppe_stock = in.real();
		government.ppe_a_day = in.real();
		government.ppe_arrives_after = in.number<uint32_t>();
		government.vaccine_ready = in.number<uint32_t>();
		government.vaccine_a_day = in.real();
		government.vaccine_uptake = in.real();
		government.vaccine_against_catching = in.real();
		government.vaccine_against_illness = in.real();
		government.vaccine_takes = in.number<uint32_t>();
	}

	// What people think of the government, and the pay they lose. Left out when every setting has its usual value.
	void write_approval(writer& out, const scenario& town)
	{
		const approval_settings& approval = town.approval;
		if (approval == approval_settings() && town.money == money_settings()) return;
		out.number((uint8_t)approval.on);
		out.number((uint8_t)approval_settings::PARTS); // the lists say how long they are, so that more can be added at the end
		for (bool moves : approval.moves) out.number((uint8_t)moves);
		out.number((uint8_t)approval_settings::CHOICES);
		for (double strength : approval.by_approval) out.real(strength);
		for (double strength : approval.by_worry) out.real(strength);
		out.real(approval.usual);
		out.real(approval.spread);
		out.real(approval.drift);
		out.real(approval.lopsided);
		out.real(approval.trust_reversal);
		out.real(approval.trust_steady);
		out.number(approval.trust_days);
		out.real(approval.trust_no_bed_close);
		out.real(approval.trust_no_bed_town);
		out.real(approval.worry_seen);
		out.real(approval.worry_cases);
		out.real(approval.worry_at);
		out.real(approval.worry_close);
		out.real(approval.patience_restricted);
		out.real(approval.money_lost);
		out.real(approval.money_covered);
		out.real(approval.fairness_hit);
		out.number(approval.fairness_days);
		out.real(approval.mix);
		out.real(town.money.furlough);
		out.real(town.money.hardship_fades);
		//Added later, and only when it is not the usual value, so that a file from before reads as it did
		bool masks_differ = approval.fear_mask != approval_settings().fear_mask; //and then the one before is needed too
		if (masks_differ || approval.fear_absent != approval_settings().fear_absent) out.real(approval.fear_absent);
		if (masks_differ) out.real(approval.fear_mask);
	}
	void read_approval(reader& in, scenario& town)
	{
		approval_settings& approval = town.approval;
		approval.on = in.number<uint8_t>() != 0;
		size_t parts = in.number<uint8_t>();
		if (parts > approval_settings::PARTS) throw std::runtime_error("it uses a part of approval this version does not know");
		for (size_t i = 0; i < parts; i++) approval.moves[i] = in.number<uint8_t>() != 0;
		size_t choices = in.number<uint8_t>();
		if (choices > approval_settings::CHOICES) throw std::runtime_error("it uses a choice this version does not know");
		for (size_t i = 0; i < choices; i++) approval.by_approval[i] = in.real();
		for (size_t i = 0; i < choices; i++) approval.by_worry[i] = in.real();
		approval.usual = in.real();
		approval.spread = in.real();
		approval.drift = in.real();
		approval.lopsided = in.real();
		approval.trust_reversal = in.real();
		approval.trust_steady = in.real();
		approval.trust_days = in.number<uint32_t>();
		approval.trust_no_bed_close = in.real();
		approval.trust_no_bed_town = in.real();
		approval.worry_seen = in.real();
		approval.worry_cases = in.real();
		approval.worry_at = in.real();
		approval.worry_close = in.real();
		approval.patience_restricted = in.real();
		approval.money_lost = in.real();
		approval.money_covered = in.real();
		approval.fairness_hit = in.real();
		approval.fairness_days = in.number<uint32_t>();
		approval.mix = in.real();
		town.money.furlough = in.real();
		town.money.hardship_fades = in.real();
		if (in.left() > 0) approval.fear_absent = in.real();
		if (in.left() > 0) approval.fear_mask = in.real();
	}

	// A town without roads has neither of these sections.
	void write_roads(writer& out, const scenario& town)
	{
		if (town.roads.empty()) return;
		out.number((uint32_t)town.roads.size());
		for (auto& road : town.roads)
		{
			out.text(road.name);
			out.number((uint8_t)road.type);
			out.number((uint8_t)((road.on_foot ? 1 : 0) | (road.by_car ? 2 : 0) | (road.by_bus ? 4 : 0)));
			out.real(road.speed);
			out.number((uint32_t)road.points.size());
			for (auto& point : road.points) { out.number(point.x); out.number(point.y); }
		}
	}
	void read_roads(reader& in, scenario& town)
	{
		for (uint32_t left = in.number<uint32_t>(); left > 0; left--)
		{
			scenario_road road;
			road.name = in.text();
			road.type = in.type<road_type>();
			uint8_t users = in.number<uint8_t>();
			if (users > 7) throw std::runtime_error("it has a road for something this version does not know");
			road.on_foot = (users & 1) != 0;
			road.by_car = (users & 2) != 0;
			road.by_bus = (users & 4) != 0;
			road.speed = in.real();
			for (uint32_t points = in.number<uint32_t>(); points > 0; points--)
			{
				road_point point;
				point.x = in.number<uint32_t>();
				point.y = in.number<uint32_t>();
				road.points.push_back(point);
			}
			town.roads.push_back(road);
		}
	}
	void write_doors(writer& out, const scenario& town)
	{
		if (town.doors.empty()) return;
		out.number((uint32_t)town.doors.size());
		for (auto& door : town.doors) for (auto& point : { door.building, door.onto }) { out.number(point.x); out.number(point.y); }
	}
	void read_doors(reader& in, scenario& town)
	{
		for (uint32_t left = in.number<uint32_t>(); left > 0; left--)
		{
			scenario_door door;
			for (auto* point : { &door.building, &door.onto }) { point->x = in.number<uint32_t>(); point->y = in.number<uint32_t>(); }
			town.doors.push_back(door);
		}
	}

	void write_car_parks(writer& out, const scenario& town)
	{
		if (town.car_parks.empty()) return;
		out.number((uint32_t)town.car_parks.size());
		for (auto& park : town.car_parks) for (uint32_t value : { park.where.x, park.where.y, park.spaces }) out.number(value);
	}
	void read_car_parks(reader& in, scenario& town)
	{
		for (uint32_t left = in.number<uint32_t>(); left > 0; left--)
		{
			scenario_car_park park;
			for (uint32_t* value : { &park.where.x, &park.where.y, &park.spaces }) *value = in.number<uint32_t>();
			town.car_parks.push_back(park);
		}
	}

	void write_changes(writer& out, const scenario& town)
	{
		if (town.changes.empty()) return;
		out.number((uint32_t)town.changes.size());
		for (auto& change : town.changes)
		{
			out.number((uint8_t)change.type);
			out.number(change.minute);
			out.text(change.road);
		}
	}
	void read_changes(reader& in, scenario& town)
	{
		for (uint32_t left = in.number<uint32_t>(); left > 0; left--)
		{
			scenario_change change;
			change.type = in.type<change_type>();
			change.minute = in.number<uint32_t>();
			change.road = in.text();
			town.changes.push_back(change);
		}
	}

	void write_slowdowns(writer& out, const scenario& town)
	{
		if (town.slowdowns.empty()) return;
		out.number((uint32_t)town.slowdowns.size());
		for (auto& slowdown : town.slowdowns)
		{
			out.text(slowdown.road);
			out.real(slowdown.speed);
			out.number(slowdown.starts);
			out.number(slowdown.ends);
			out.number((uint8_t)slowdown.part);
			for (auto& point : { slowdown.from, slowdown.to }) { out.number(point.x); out.number(point.y); }
		}
	}
	void read_slowdowns(reader& in, scenario& town)
	{
		for (uint32_t left = in.number<uint32_t>(); left > 0; left--)
		{
			scenario_slowdown slowdown;
			slowdown.road = in.text();
			slowdown.speed = in.real();
			slowdown.starts = in.number<uint32_t>();
			slowdown.ends = in.number<uint32_t>();
			slowdown.part = in.type<slowed_part>();
			for (auto* point : { &slowdown.from, &slowdown.to }) { point->x = in.number<uint32_t>(); point->y = in.number<uint32_t>(); }
			town.slowdowns.push_back(slowdown);
		}
	}

	// Crime. Left out when every setting has its usual value. The lists say how long they are, so that more can be added
	// at the end.
	void write_crime(writer& out, const scenario& town)
	{
		const crime_settings& crime = town.crime;
		if (crime == crime_settings()) return;
		out.number((uint8_t)7); // switches
		for (bool on : { crime.offences, crime.breaches, crime.effects, crime.wariness, crime.police, crime.rule_fines, crime.prison_on })
		{
			out.number((uint8_t)on);
		}
		out.number((uint8_t)crime_settings::DRAWN);
		for (double rate : crime.rates) out.real(rate);
		for (double chance : crime.reports) out.real(chance);
		for (double chance : crime.writes_down) out.real(chance);
		std::vector<const double*> numbers = each_number(crime);
		out.number((uint8_t)numbers.size());
		for (const double* number : numbers) out.real(*number);
	}
	void read_crime(reader& in, scenario& town)
	{
		crime_settings& crime = town.crime;
		size_t switches = in.number<uint8_t>();
		bool* const known[] = { &crime.offences, &crime.breaches, &crime.effects, &crime.wariness, &crime.police, &crime.rule_fines, &crime.prison_on };
		if (switches > std::size(known)) throw std::runtime_error("it uses a part of crime this version does not know");
		for (size_t i = 0; i < switches; i++) *known[i] = in.number<uint8_t>() != 0;
		size_t offences = in.number<uint8_t>();
		if (offences > crime_settings::DRAWN) throw std::runtime_error("it uses an offence this version does not know");
		for (size_t i = 0; i < offences; i++) crime.rates[i] = in.real();
		for (size_t i = 0; i < offences; i++) crime.reports[i] = in.real();
		for (size_t i = 0; i < offences; i++) crime.writes_down[i] = in.real();
		std::vector<double*> numbers = each_number(crime);
		size_t many = in.number<uint8_t>();
		if (many > numbers.size()) throw std::runtime_error("it uses a setting for crime this version does not know");
		for (size_t i = 0; i < many; i++) *numbers[i] = in.real();
	}

	// Its numbers, in the order they are saved: add to the end, never reorder.
	template<typename Budget> auto each_number_of(Budget& budget)
	{
		return std::vector<decltype(&budget.rent)>{ &budget.wage_office, &budget.wage_health, &budget.wage_school, &budget.wage_police,
			&budget.wage_transport, &budget.wage_other, &budget.wage_shop, &budget.wage_venue, &budget.rent, &budget.needs_adult,
			&budget.needs_child, &budget.wants_adult, &budget.savings, &budget.savings_spread, &budget.cushion, &budget.sinks_in,
			&budget.benefit, &budget.sick_pay, &budget.job_found, &budget.cut_back, &budget.pension };
	}
	void write_budget(writer& out, const scenario& town)
	{
		if (town.budget == budget_settings()) return;
		out.number((uint8_t)town.budget.on);
		out.number(town.budget.benefit_after);
		auto numbers = each_number_of(town.budget);
		if (town.budget.pension == 0) numbers.pop_back(); // added later, and left out so that a town without one has the file it had
		out.number((uint8_t)numbers.size());
		for (const double* number : numbers) out.real(*number);
	}
	void read_budget(reader& in, scenario& town)
	{
		town.budget.on = in.number<uint8_t>() != 0;
		town.budget.benefit_after = in.number<uint32_t>();
		auto numbers = each_number_of(town.budget);
		size_t many = in.number<uint8_t>();
		if (many > numbers.size()) throw std::runtime_error("it uses a setting for household money this version does not know");
		for (size_t i = 0; i < many; i++) *numbers[i] = in.real();
	}

	// How lives are arranged. Left out when every setting is usual. The numbers say how many there are, so that more can be
	// added at the end.
	void write_life(writer& out, const scenario& town)
	{
		if (town.life == life_settings()) return;
		out.number((uint8_t)town.life.families);
		out.number((uint8_t)2); // numbers
		out.real(town.life.work_share);
		out.real(town.life.work_share_over_65);
	}
	void read_life(reader& in, scenario& town)
	{
		town.life.families = in.number<uint8_t>() != 0;
		double* const known[] = { &town.life.work_share, &town.life.work_share_over_65 };
		size_t many = in.number<uint8_t>();
		if (many > std::size(known)) throw std::runtime_error("it uses a setting for how people live that this version does not know");
		for (size_t i = 0; i < many; i++) *known[i] = in.real();
	}

	// Benefits. Left out when every setting is usual. Each list says how long it is, so that more can be added at the end.
	template<typename Benefits> auto switches_of(Benefits& b)
	{
		return std::vector<decltype(&b.on)>{ &b.on, &b.low_pay, &b.child, &b.lost_job, &b.pension_top_up };
	}
	template<typename Benefits> auto reals_of(Benefits& b)
	{
		return std::vector<decltype(&b.single)>{ &b.single, &b.couple, &b.further_adult, &b.per_child, &b.rent_share, &b.work_allowance,
			&b.taper, &b.savings_from, &b.savings_to, &b.savings_count, &b.claimed_by, &b.first_child, &b.next_child, &b.claw_from,
			&b.claw_to, &b.lost_job_pay, &b.old_single, &b.old_couple };
	}
	template<typename Benefits> auto wholes_of(Benefits& b)
	{
		return std::vector<decltype(&b.averaged_over)>{ &b.averaged_over, &b.lost_job_days };
	}
	bool usual_benefit_orders(const government_settings& government)
	{
		const government_settings usual;
		return std::equal(std::begin(usual.benefit_at), std::end(usual.benefit_at), government.benefit_at)
			&& std::equal(std::begin(usual.benefit_extra), std::end(usual.benefit_extra), government.benefit_extra);
	}
	void write_benefits(writer& out, const scenario& town)
	{
		if (town.benefits == benefit_settings() && usual_benefit_orders(town.government)) return;
		auto switches = switches_of(town.benefits);
		out.number((uint8_t)switches.size());
		for (const bool* on : switches) out.number((uint8_t)*on);
		auto reals = reals_of(town.benefits);
		out.number((uint8_t)reals.size());
		for (const double* real : reals) out.real(*real);
		auto wholes = wholes_of(town.benefits);
		out.number((uint8_t)wholes.size());
		for (const uint32_t* whole : wholes) out.number(*whole);
		out.number((uint8_t)benefit_settings::COUNT); // and what the government does with each
		for (uint32_t level : town.government.benefit_at) out.number((uint8_t)level);
		for (double extra : town.government.benefit_extra) out.real(extra);
	}
	void read_benefits(reader& in, scenario& town)
	{
		auto unknown = []() { return std::runtime_error("it uses a setting for benefits this version does not know"); };
		auto switches = switches_of(town.benefits);
		size_t many = in.number<uint8_t>();
		if (many > switches.size()) throw unknown();
		for (size_t i = 0; i < many; i++) *switches[i] = in.number<uint8_t>() != 0;
		auto reals = reals_of(town.benefits);
		many = in.number<uint8_t>();
		if (many > reals.size()) throw unknown();
		for (size_t i = 0; i < many; i++) *reals[i] = in.real();
		auto wholes = wholes_of(town.benefits);
		many = in.number<uint8_t>();
		if (many > wholes.size()) throw unknown();
		for (size_t i = 0; i < many; i++) *wholes[i] = in.number<uint32_t>();
		many = in.number<uint8_t>();
		if (many > benefit_settings::COUNT) throw unknown();
		for (size_t i = 0; i < many; i++) town.government.benefit_at[i] = in.number<uint8_t>();
		for (size_t i = 0; i < many; i++) town.government.benefit_extra[i] = in.real();
	}

	const section SECTIONS[] = {
		{ "INFO", write_info, read_info },
		{ "DISE", write_disease, read_disease },
		{ "DATA", write_data, read_data },
		{ "BLDG", write_buildings, read_buildings },
		{ "STOP", write_stations, read_stations },
		{ "LINE", write_lines, read_lines },
		{ "AGES", write_ages, read_ages },
		{ "AIR ", write_air, read_air },
		{ "CARS", write_cars, read_cars },
		{ "PARK", write_parking, read_parking },
		{ "BHVR", write_behaviour, read_behaviour },
		{ "HLTH", write_health, read_health },
		{ "GRDN", write_gardens, read_gardens },
		{ "GRID", write_grid, read_grid },
		{ "MEET", write_meet_ups, read_meet_ups },
		{ "TRVL", write_travel, read_travel },
		{ "GOVT", write_government, read_government },
		{ "ROAD", write_roads, read_roads },
		{ "DOOR", write_doors, read_doors },
		{ "CHNG", write_changes, read_changes },
		{ "CPRK", write_car_parks, read_car_parks },
		{ "SLOW", write_slowdowns, read_slowdowns },
		{ "BEDS", write_beds, read_beds },
		{ "APRV", write_approval, read_approval },
		{ "CRIM", write_crime, read_crime },
		{ "MONY", write_budget, read_budget },
		{ "LIFE", write_life, read_life },
		{ "BENE", write_benefits, read_benefits },
	};

	// The settings that can be read and changed by name.
	struct setting
	{
		std::string name;
		std::function<std::string(const scenario&)> get;
		std::function<bool(scenario&, const std::string&)> set;
	};

	template<typename T> bool parse(const std::string& text, T& value)
	{
		T parsed{};
		auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), parsed);
		if (error != std::errc() || end != text.data() + text.size()) return false;
		value = parsed;
		return true;
	}
	std::string show(const std::string& value) { return value; }
	std::string show(double value);
	std::string show(bool value) { return value ? "on" : "off"; }
	std::string show(uint32_t value) { return std::to_string(value); }
	std::string show(double value)
	{
		char buffer[400];
		auto result = std::to_chars(buffer, buffer + sizeof(buffer), value, std::chars_format::fixed);
		return trim_zeros(std::string(buffer, result.ptr));
	}
	bool assign(std::string& value, const std::string& text) { value = text; return true; }
	bool assign(bool& value, const std::string& text)
	{
		if (text != "on" && text != "off") return false;
		value = text == "on";
		return true;
	}
	bool assign(uint32_t& value, const std::string& text) { return parse(text, value); }
	bool assign(double& value, const std::string& text) { return parse(text, value); }

	// Several numbers of the same kind, written with commas between them: one for each age band, or each level.
	template<size_t N> std::string show_list(const double (&values)[N])
	{
		std::string text;
		for (double value : values) text += (text.empty() ? "" : ",") + show(value);
		return text;
	}

	template<size_t N> bool read_list(const std::string& text, double (&values)[N])
	{
		double read[N];
		for (size_t i = 0, from = 0; i < N; i++)
		{
			size_t comma = text.find(',', from);
			if ((comma == std::string::npos) != (i + 1 == N)) return false;
			if (!parse(text.substr(from, comma - from), read[i])) return false;
			from = comma + 1;
		}
		std::copy(std::begin(read), std::end(read), values);
		return true;
	}

	std::string show_by_age(const by_age& chances) { return show_list(chances.chance); }
	bool read_by_age(const std::string& text, by_age& chances) { return read_list(text, chances.chance); }

	// find returns the setting's place in a scenario, for example [](auto& town) -> auto& { return town.people; }
	template<typename Find> setting make(const std::string& name, Find find)
	{
		return { name,
			[find](const scenario& town) { return show(find(town)); },
			[find](scenario& town, const std::string& text) { return assign(find(town), text); } };
	}
#define SETTING(name, member) make(name, [](auto& town) -> auto& { return town.member; })
#define LIST_SETTING(name, member) { name, \
	[](const scenario& town) { return show_list(town.member); }, \
	[](scenario& town, const std::string& text) { return read_list(text, town.member); } }

	const std::vector<setting>& settings()
	{
		static const std::vector<setting> all = {
			SETTING("name", name),
			SETTING("people", people),
			SETTING("days", days),
			SETTING("grid_size", grid_size),
			SETTING("disease.name", disease.name),
			SETTING("disease.infection_radius", disease.infection_radius),
			SETTING("disease.infection_chance", disease.infection_chance),
			SETTING("disease.latent_min", disease.latent_min),
			SETTING("disease.latent_max", disease.latent_max),
			SETTING("disease.infectious_mean", disease.infectious_mean),
			SETTING("disease.infectious_sd", disease.infectious_sd),
			SETTING("disease.immunity_time", disease.immunity_time),
			SETTING("disease.immunity_loss_chance", disease.immunity_loss_chance),
			SETTING("disease.indoor_multiplier", disease.indoor_multiplier),
			SETTING("disease.outdoor_multiplier", disease.outdoor_multiplier),
			SETTING("metres_per_square", metres_per_square),
			{ "disease.hospital_chance",
				[](const scenario& town) { return show_by_age(town.disease.hospital_chance); },
				[](scenario& town, const std::string& text) { return read_by_age(text, town.disease.hospital_chance); } },
			{ "disease.death_chance",
				[](const scenario& town) { return show_by_age(town.disease.death_chance); },
				[](scenario& town, const std::string& text) { return read_by_age(text, town.disease.death_chance); } },
			SETTING("disease.death_without_care", disease.death_without_care),
			SETTING("disease.hospital_spread", disease.hospital_spread),
			SETTING("disease.isolation_spread", disease.isolation_spread),
			SETTING("disease.outside_the_home", disease.outside_the_home),
			SETTING("disease.admitted_after", disease.admitted_after),
			SETTING("cars.owned", cars.owned),
			SETTING("cars.second_car", cars.second_car),
			SETTING("cars.drivers", cars.drivers),
			SETTING("cars.seats", cars.seats),
			SETTING("cars.speed", cars.speed),
			SETTING("cars.furthest_walk", cars.furthest_walk),
			SETTING("cars.family_lifts", cars.family_lifts),
			SETTING("cars.friend_lifts", cars.friend_lifts),
			SETTING("cars.out_of_their_way", cars.out_of_their_way),
			SETTING("parking.limits", parking.limits),
			SETTING("parking.drives", parking.drives),
			SETTING("parking.drive_spaces", parking.drive_spaces),
			SETTING("parking.kerb", parking.kerb),
			SETTING("parking.kerb_on_roads", parking.kerb_on_roads),
			SETTING("parking.kerb_without_roads", parking.kerb_without_roads),
			SETTING("parking.at_work", parking.at_work),
			SETTING("parking.at_school", parking.at_school),
			SETTING("parking.at_hospital", parking.at_hospital),
			SETTING("parking.at_venues", parking.at_venues),
			SETTING("parking.home_walk", parking.home_walk),
			SETTING("parking.furthest_walk", parking.furthest_walk),
			SETTING("parking.tries", parking.tries),
			SETTING("meet_ups", meet_ups),
			SETTING("travel.leave_in_time", travel.leave_in_time),
			SETTING("travel.leave_early_for_work", travel.leave_early_for_work),
			SETTING("travel.walk_with_purpose", travel.walk_with_purpose),
			SETTING("travel.pause_every", travel.pause_every),
			SETTING("travel.real_speeds", travel.real_speeds),
			{ "behaviour",
				[](const scenario& town) { return std::string(town.behaviour == behaviour_model::TIMETABLE ? "timetable" : "rules"); },
				[](scenario& town, const std::string& text)
				{
					if (text == "timetable") town.behaviour = behaviour_model::TIMETABLE;
					else if (text == "rules") town.behaviour = behaviour_model::RULES;
					else return false;
					return true;
				} },
			{ "ages",
				[](const scenario& town)
				{
					std::string text;
					for (double share : town.ages.percentage) text += (text.empty() ? "" : ",") + show(share);
					return text;
				},
				[](scenario& town, const std::string& text)
				{
					age_bands bands;
					size_t band = 0;
					for (size_t from = 0; band < age_bands::COUNT; band++)
					{
						size_t comma = text.find(',', from);
						if ((comma == std::string::npos) != (band + 1 == age_bands::COUNT)) return false;
						if (!parse(text.substr(from, comma - from), bands.percentage[band])) return false;
						from = comma + 1;
					}
					town.ages = bands;
					return true;
				} },
			{ "government",
				[](const scenario& town) { return std::string(town.government.model == government_model::RULES ? "rules" : "none"); },
				[](scenario& town, const std::string& text)
				{
					if (text == "none") town.government.model = government_model::NONE;
					else if (text == "rules") town.government.model = government_model::RULES;
					else return false;
					return true;
				} },
			LIST_SETTING("government.cases_for_level", government.cases_for_level),
			LIST_SETTING("government.beds_for_level", government.beds_for_level),
			SETTING("government.fewest_cases", government.fewest_cases),
			SETTING("government.eases_after", government.eases_after),
			SETTING("government.masks_at", government.measure_at[(size_t)measure::MASKS]),
			SETTING("government.ppe_at", government.measure_at[(size_t)measure::HOSPITAL_PPE]),
			SETTING("government.shut_hospitality_at", government.measure_at[(size_t)measure::SHUT_HOSPITALITY]),
			SETTING("government.no_mixing_at", government.measure_at[(size_t)measure::NO_MIXING]),
			SETTING("government.shut_shops_at", government.measure_at[(size_t)measure::SHUT_SHOPS]),
			SETTING("government.shut_schools_at", government.measure_at[(size_t)measure::SHUT_SCHOOLS]),
			SETTING("government.work_from_home_at", government.measure_at[(size_t)measure::WORK_FROM_HOME]),
			SETTING("government.stay_at_home_at", government.measure_at[(size_t)measure::STAY_AT_HOME]),
			SETTING("government.low_pay_at", government.benefit_at[(size_t)benefit::LOW_PAY]),
			SETTING("government.low_pay_extra", government.benefit_extra[(size_t)benefit::LOW_PAY]),
			SETTING("government.child_at", government.benefit_at[(size_t)benefit::CHILD]),
			SETTING("government.child_extra", government.benefit_extra[(size_t)benefit::CHILD]),
			SETTING("government.lost_job_at", government.benefit_at[(size_t)benefit::LOST_JOB]),
			SETTING("government.lost_job_extra", government.benefit_extra[(size_t)benefit::LOST_JOB]),
			SETTING("government.pension_top_up_at", government.benefit_at[(size_t)benefit::PENSION_TOP_UP]),
			SETTING("government.pension_top_up_extra", government.benefit_extra[(size_t)benefit::PENSION_TOP_UP]),
			SETTING("government.compliance", government.compliance),
			SETTING("government.testing_finds", government.testing_finds),
			SETTING("government.reports_take", government.reports_take),
			SETTING("government.key_workers", government.key_workers),
			SETTING("government.mask_protects_others", government.mask_protects_others),
			SETTING("government.mask_protects_wearer", government.mask_protects_wearer),
			SETTING("government.ppe_protects", government.ppe_protects),
			SETTING("government.ppe_stock", government.ppe_stock),
			SETTING("government.ppe_a_day", government.ppe_a_day),
			SETTING("government.ppe_arrives_after", government.ppe_arrives_after),
			SETTING("government.vaccine_ready", government.vaccine_ready),
			SETTING("government.vaccine_a_day", government.vaccine_a_day),
			SETTING("government.vaccine_uptake", government.vaccine_uptake),
			SETTING("government.vaccine_against_catching", government.vaccine_against_catching),
			SETTING("government.vaccine_against_illness", government.vaccine_against_illness),
			SETTING("government.vaccine_takes", government.vaccine_takes),
			SETTING("approval.trust", approval.moves[(size_t)approval_part::TRUST]),
			SETTING("approval.worry", approval.moves[(size_t)approval_part::WORRY]),
			SETTING("approval.patience", approval.moves[(size_t)approval_part::PATIENCE]),
			SETTING("approval.money", approval.moves[(size_t)approval_part::MONEY]),
			SETTING("approval.fairness", approval.moves[(size_t)approval_part::FAIRNESS]),
			SETTING("approval.usual", approval.usual),
			SETTING("approval.spread", approval.spread),
			SETTING("approval.drift", approval.drift),
			SETTING("approval.lopsided", approval.lopsided),
			SETTING("approval.trust_reversal", approval.trust_reversal),
			SETTING("approval.trust_steady", approval.trust_steady),
			SETTING("approval.trust_days", approval.trust_days),
			SETTING("approval.trust_no_bed_close", approval.trust_no_bed_close),
			SETTING("approval.trust_no_bed_town", approval.trust_no_bed_town),
			SETTING("approval.worry_seen", approval.worry_seen),
			SETTING("approval.worry_cases", approval.worry_cases),
			SETTING("approval.worry_at", approval.worry_at),
			SETTING("approval.worry_close", approval.worry_close),
			SETTING("approval.patience_restricted", approval.patience_restricted),
			SETTING("approval.money_lost", approval.money_lost),
			SETTING("approval.money_covered", approval.money_covered),
			SETTING("approval.fairness_hit", approval.fairness_hit),
			SETTING("approval.fairness_days", approval.fairness_days),
			SETTING("approval.mix", approval.mix),
			SETTING("approval.fear_absent", approval.fear_absent),
			SETTING("approval.fear_mask", approval.fear_mask),
			LIST_SETTING("approval.by_approval", approval.by_approval), // masks, mixing, staying at home, vaccine
			LIST_SETTING("approval.by_worry", approval.by_worry),
			SETTING("money.furlough", money.furlough),
			SETTING("money.hardship_fades", money.hardship_fades),
			SETTING("money.budgets", budget.on),
			SETTING("money.wage_office", budget.wage_office),
			SETTING("money.wage_health", budget.wage_health),
			SETTING("money.wage_school", budget.wage_school),
			SETTING("money.wage_police", budget.wage_police),
			SETTING("money.wage_transport", budget.wage_transport),
			SETTING("money.wage_other", budget.wage_other),
			SETTING("money.wage_shop", budget.wage_shop),
			SETTING("money.wage_venue", budget.wage_venue),
			SETTING("money.rent", budget.rent),
			SETTING("money.needs_adult", budget.needs_adult),
			SETTING("money.needs_child", budget.needs_child),
			SETTING("money.wants_adult", budget.wants_adult),
			SETTING("money.savings", budget.savings),
			SETTING("money.savings_spread", budget.savings_spread),
			SETTING("money.cushion", budget.cushion),
			SETTING("money.sinks_in", budget.sinks_in),
			SETTING("money.benefit", budget.benefit),
			SETTING("money.benefit_after", budget.benefit_after),
			SETTING("money.sick_pay", budget.sick_pay),
			SETTING("money.job_found", budget.job_found),
			SETTING("money.cut_back", budget.cut_back),
			SETTING("money.pension", budget.pension),
			SETTING("benefits.on", benefits.on),
			SETTING("benefits.low_pay", benefits.low_pay),
			SETTING("benefits.child", benefits.child),
			SETTING("benefits.lost_job", benefits.lost_job),
			SETTING("benefits.pension_top_up", benefits.pension_top_up),
			SETTING("benefits.single", benefits.single),
			SETTING("benefits.couple", benefits.couple),
			SETTING("benefits.further_adult", benefits.further_adult),
			SETTING("benefits.per_child", benefits.per_child),
			SETTING("benefits.rent_share", benefits.rent_share),
			SETTING("benefits.work_allowance", benefits.work_allowance),
			SETTING("benefits.taper", benefits.taper),
			SETTING("benefits.savings_from", benefits.savings_from),
			SETTING("benefits.savings_to", benefits.savings_to),
			SETTING("benefits.savings_count", benefits.savings_count),
			SETTING("benefits.averaged_over", benefits.averaged_over),
			SETTING("benefits.claimed_by", benefits.claimed_by),
			SETTING("benefits.first_child", benefits.first_child),
			SETTING("benefits.next_child", benefits.next_child),
			SETTING("benefits.claw_from", benefits.claw_from),
			SETTING("benefits.claw_to", benefits.claw_to),
			SETTING("benefits.lost_job_pay", benefits.lost_job_pay),
			SETTING("benefits.lost_job_days", benefits.lost_job_days),
			SETTING("benefits.old_single", benefits.old_single),
			SETTING("benefits.old_couple", benefits.old_couple),
			SETTING("homes.families", life.families),
			SETTING("work.share", life.work_share),
			SETTING("work.share_over_65", life.work_share_over_65),
			SETTING("approval", approval.on), // after the others: some are only checked against each other when it is on
			SETTING("crime.offences", crime.offences),
			SETTING("crime.breaches", crime.breaches),
			SETTING("crime.effects", crime.effects),
			SETTING("crime.wariness", crime.wariness),
			LIST_SETTING("crime.rates", crime.rates), // rule-breaking, burglary, shoplifting, theft, car theft, assault, damage, disorder
			LIST_SETTING("crime.reports", crime.reports),
			LIST_SETTING("crime.writes_down", crime.writes_down),
			SETTING("crime.reports_arson", crime.reports_arson),
			SETTING("crime.uneven", crime.uneven),
			SETTING("crime.by_approval", crime.by_approval),
			SETTING("crime.by_hardship", crime.by_hardship),
			SETTING("crime.by_friends", crime.by_friends),
			SETTING("crime.hardship_at", crime.hardship_at),
			SETTING("crime.friends_for", crime.friends_for),
			SETTING("crime.reach", crime.reach),
			SETTING("crime.near", crime.near),
			SETTING("crime.someone_in", crime.someone_in),
			SETTING("crime.about_halves", crime.about_halves),
			SETTING("crime.staff_halve", crime.staff_halve),
			SETTING("crime.staff_notice", crime.staff_notice),
			SETTING("crime.victim_sees", crime.victim_sees),
			SETTING("crime.other_sees", crime.other_sees),
			SETTING("crime.gathering", crime.gathering),
			SETTING("crime.arson", crime.arson),
			SETTING("crime.sleeps_from", crime.sleeps_from),
			SETTING("crime.sleeps_until", crime.sleeps_until),
			SETTING("crime.losses", crime.losses),
			SETTING("crime.loss_burglary", crime.loss_burglary),
			SETTING("crime.loss_theft", crime.loss_theft),
			SETTING("crime.loss_damage", crime.loss_damage),
			SETTING("crime.violence", crime.violence),
			SETTING("crime.injury", crime.injury),
			SETTING("crime.hurt_from", crime.hurt_from),
			SETTING("crime.hurt_to", crime.hurt_to),
			SETTING("crime.hurt_by_fire", crime.hurt_by_fire),
			SETTING("crime.need_bed", crime.need_bed),
			SETTING("crime.bed_from", crime.bed_from),
			SETTING("crime.bed_to", crime.bed_to),
			SETTING("crime.no_car_from", crime.no_car_from),
			SETTING("crime.no_car_to", crime.no_car_to),
			SETTING("crime.shut_from", crime.shut_from),
			SETTING("crime.shut_to", crime.shut_to),
			SETTING("crime.wary_to", crime.wary_to),
			SETTING("crime.wary_trips", crime.wary_trips),
			SETTING("crime.trust_loss", crime.trust_loss),
			SETTING("crime.again", crime.again),
			SETTING("crime.again_for", crime.again_for),
			SETTING("crime.friend_arson", crime.friend_arson),
			SETTING("crime.friend_assault", crime.friend_assault),
			SETTING("crime.friend_theft", crime.friend_theft),
			SETTING("crime.friend_damage", crime.friend_damage),
			SETTING("crime.friend_mends", crime.friend_mends),
			SETTING("crime.police", crime.police),
			SETTING("crime.rule_fines", crime.rule_fines),
			SETTING("crime.police_level", crime.police_level),
			LIST_SETTING("crime.police_first", crime.police_first), // in the order of crime.rates
			SETTING("crime.screen_minutes", crime.screen_minutes),
			SETTING("crime.case_minutes", crime.case_minutes),
			SETTING("crime.arrest_minutes", crime.arrest_minutes),
			SETTING("crime.withdraw_assault", crime.withdraw_assault),
			SETTING("crime.withdraw", crime.withdraw),
			SETTING("crime.withdraw_known", crime.withdraw_known),
			SETTING("crime.found_stranger", crime.found_stranger),
			SETTING("crime.found_unseen", crime.found_unseen),
			SETTING("crime.case_days", crime.case_days),
			SETTING("crime.held_from", crime.held_from),
			SETTING("crime.held_to", crime.held_to),
			SETTING("crime.punished", crime.punished),
			SETTING("crime.prison", crime.prison),
			SETTING("crime.fine", crime.fine),
			SETTING("crime.rule_noticed", crime.rule_noticed),
			SETTING("crime.rule_fined", crime.rule_fined),
			SETTING("crime.rule_minutes", crime.rule_minutes),
			SETTING("crime.rule_fine", crime.rule_fine),
			SETTING("crime.rule_fairness", crime.rule_fairness),
			SETTING("crime.reports_by_approval", crime.reports_by_approval),
			SETTING("crime.deterrence", crime.deterrence),
			SETTING("crime.station_spread", crime.station_spread),
			SETTING("crime.casework_time", crime.casework_time),
			SETTING("prison.on", crime.prison_on),
			LIST_SETTING("prison.sentence", crime.prison_sentence), // in the order of crime.rates
			SETTING("prison.sentence_arson", crime.prison_sentence_arson),
			SETTING("prison.sentence_injury", crime.prison_sentence_injury),
			SETTING("prison.speed", crime.prison_speed),
			SETTING("prison.shortest", crime.prison_shortest),
			SETTING("prison.job_lost", crime.prison_job_lost),
			SETTING("prison.places", crime.prison_places),
			SETTING("prison.outsiders", crime.prison_outsiders),
			SETTING("prison.staff", crime.prison_staff),
			SETTING("prison.start_infected", crime.prison_start_infected),
			SETTING("prison.cell", crime.prison_cell),
			SETTING("prison.spread", crime.prison_spread),
			SETTING("prison.airing", crime.prison_airing),
			SETTING("prison.close", crime.prison_close),
			SETTING("prison.age_from", crime.prison_age_from),
			SETTING("prison.age_to", crime.prison_age_to),
			SETTING("prison.pay_after", crime.prison_pay_after),
			SETTING("data.population_pyramid", population_pyramid),
			SETTING("data.population_race_dist", population_race_dist),
			SETTING("data.adult_medical", adult_medical_data),
			SETTING("data.child_medical", child_medical_data),
		};
		return all;
	}
}

const uint32_t age_bands::LOWEST_AGE[age_bands::COUNT] = { 0, 5, 18, 50, 65 };
const uint32_t age_bands::HIGHEST_AGE[age_bands::COUNT] = { 4, 17, 49, 64, 99 };

uint32_t town_size(uint32_t people)
{
	return (uint32_t)std::lround(std::sqrt(people * 8.0));
}

bool find_disease(const std::string& name, disease_profile& disease)
{
	if (name == "covid")
	{
		disease = disease_profile();
		return true;
	}
	if (name == "flu")
	{
		// Assumed values for seasonal flu, not yet checked against data: latent for 1 to 2 days, infectious for about
		// 5 days, and an R0 of about 1.3 in a town as crowded as the default one.
		disease = disease_profile();
		disease.name = "Seasonal flu";
		disease.infection_chance = 0.00016;
		disease.latent_min = 1440;
		disease.latent_max = 2880;
		disease.infectious_mean = 7200;
		disease.infectious_sd = 1440;
		disease.immunity_time = 365 * 1440;
		return true;
	}
	return false;
}

// A name has to fit on one line, because scripts are read a line at a time.
static std::string check_name(const std::string& name)
{
	if (name.size() > 1000) return "One of the names is longer than 1,000 characters.";
	for (unsigned char c : name) if (c < 32) return "A name cannot contain line breaks or tabs.";
	return "";
}

std::string check_scenario(const scenario& town)
{
	auto between = [](double value, double low, double high) { return value >= low && value <= high; }; // false for NaN
	auto on_grid = [&town](uint32_t x, uint32_t y) { return x < town.grid_size && y < town.grid_size; };

	if (!between(town.people, MIN_PEOPLE, MAX_PEOPLE)) return "The town needs between 10 and 10 million people.";
	if (!between(town.days, 1, MAX_DAYS)) return "The run needs to last between 1 day and 100 years.";
	if (!between(town.grid_size, 2, MAX_GRID)) return "The grid needs to be between 2 and 10,000 squares wide.";
	if (!between(town.metres_per_square, 1u, 10000u)) return "A square of the grid needs to be between 1 and 10,000 metres across.";

	double total = 0;
	for (double share : town.ages.percentage)
	{
		if (!between(share, 0, 100)) return "Each age band needs between 0 and 100 per cent of the people.";
		total += share;
	}
	if (std::abs(total - 100) > 0.01) return "The age bands add up to " + show(total) + " per cent instead of 100.";

	std::string government_problem = check_government(town.government);
	if (!government_problem.empty()) return government_problem;

	std::string approval_problem = check_approval(town.approval, town.money);
	if (!approval_problem.empty()) return approval_problem;

	std::string budget_problem = check_budget(town.budget);
	if (!budget_problem.empty()) return budget_problem;

	for (double share : { town.life.work_share, town.life.work_share_over_65 })
	{
		if (!between(share, 0, 1)) return "The share who want work needs to be between 0 and 1.";
	}

	std::string benefit_problem = check_benefits(town.benefits);
	if (!benefit_problem.empty()) return benefit_problem;

	std::string crime_problem = check_crime(town.crime);
	if (!crime_problem.empty()) return crime_problem;

	const disease_profile& disease = town.disease;
	if (!between(disease.infection_radius, 0, MAX_GRID)) return "The infection radius needs to be between 0 and 10,000 metres.";
	if (!between(disease.infection_chance, 0, 1)) return "The infection chance needs to be between 0 and 1.";
	for (const by_age* chances : { &disease.hospital_chance, &disease.death_chance })
	{
		for (double chance : chances->chance)
		{
			if (!between(chance, 0, 1)) return "Each chance of needing a bed or of dying needs to be between 0 and 1.";
		}
	}
	if (!between(disease.death_without_care, 0, 1000)) return "The extra risk without care needs to be between 0 and 1,000.";
	if (!between(disease.hospital_spread, 0, 1)) return "How much an inpatient spreads needs to be between 0 and 1.";
	if (!between(disease.isolation_spread, 0, 1)) return "How much someone keeping apart spreads needs to be between 0 and 1.";
	if (!between(disease.outside_the_home, 0, 1000)) return "The scaling outside the home needs to be between 0 and 1,000.";
	if (!between(town.meet_ups, 0, 1)) return "The chance of asking friends along needs to be between 0 and 1.";
	if (town.travel.pause_every == 1) return "People who pause one minute in every one never get anywhere. Pausing needs to be every 2 minutes or more, or 0 for never.";
	if (!between(town.travel.pause_every, 0, MINUTES_IN_DAY)) return "The time between pauses needs to be a day or less.";
	if (!between(disease.admitted_after, 0, 1)) return "When someone is taken in needs to be between 0 and 1.";
	if (!between(disease.indoor_multiplier, 0, 1000)) return "The indoor multiplier needs to be between 0 and 1,000.";
	if (!between(disease.outdoor_multiplier, 0, 1000)) return "The outdoor multiplier needs to be between 0 and 1,000.";
	if (!between(disease.immunity_loss_chance, 0, 1)) return "The chance of losing immunity needs to be between 0 and 1.";
	if (disease.latent_min > disease.latent_max) return "The shortest latent period is longer than the longest one.";
	for (uint32_t time : { disease.latent_max, disease.infectious_mean, disease.infectious_sd, disease.immunity_time })
	{
		if (time > MAX_MINUTES) return "One of the disease's times is longer than 100 years.";
	}

	for (double share : { town.cars.owned, town.cars.second_car, town.cars.drivers, town.cars.family_lifts, town.cars.friend_lifts })
	{
		if (!between(share, 0, 1)) return "Each share or chance to do with cars needs to be between 0 and 1.";
	}
	if (!between(town.cars.seats, 1, 9)) return "A car needs between 1 and 9 seats.";
	if (!between(town.cars.speed, 1, 200)) return "Cars need to go at between 1 and 200 kilometres an hour.";
	if (!between(town.cars.furthest_walk, 0, MINUTES_IN_DAY)) return "The furthest walk needs to be a day or less.";
	if (!between(town.parking.drives, 0, 1)) return "The share of houses with a drive needs to be between 0 and 1.";
	for (double spaces : { (double)town.parking.drive_spaces, town.parking.kerb, town.parking.kerb_on_roads, (double)town.parking.kerb_without_roads,
		town.parking.at_work, town.parking.at_school, town.parking.at_hospital, town.parking.at_venues })
	{
		if (!between(spaces, 0, 1000)) return "Each number of parking spaces needs to be between 0 and 1,000.";
	}
	if (!between(town.parking.home_walk, 0, 60) || !between(town.parking.furthest_walk, 0, 60)) return "The walk from a parking space needs to be an hour or less.";
	if (!between(town.parking.tries, 1, 100)) return "People need to try between 1 and 100 places to park.";
	if (!between(town.cars.out_of_their_way, 0, MINUTES_IN_DAY)) return "The time spent on a lift needs to be a day or less.";

	for (auto* text : { &town.name, &disease.name, &town.population_pyramid, &town.population_race_dist, &town.adult_medical_data, &town.child_medical_data })
	{
		std::string problem = check_name(*text);
		if (!problem.empty()) return problem;
	}

	// What is on each square: the first building there, or nothing for a station. Only homes can share one, and only
	// plain ones, so that "homes" can write them down again.
	std::unordered_map<uint64_t, const scenario_building*> used;
	auto plain_home = [](const scenario_building& one)
	{
		return one.type == building_type::HOUSE && one.size == building_size::MEDIUM && one.staff == 0 && one.opens == 0 && one.closes == 0;
	};
	for (auto& building : town.buildings)
	{
		if (building.type >= building_type::COUNT || building.size >= building_size::COUNT) return "A building has an unknown type or size.";
		if (building.type == building_type::PRISON) return "A prison is not put on the map: a town with police has one anyway (see prison.on).";
		if (!on_grid(building.x, building.y)) return "A building is outside the town.";
		auto [there, alone] = used.emplace(((uint64_t)building.x << 32) | building.y, &building);
		if (!alone)
		{
			if (there->second->type != building_type::HOUSE || building.type != building_type::HOUSE)
				return "Two things are on the same square. Only homes can share a square.";
			if (!plain_home(*there->second) || !plain_home(building)) return "Homes that share a square cannot have staff, hours or a size of their own.";
		}
		if (building.beds > 0 && building.type != building_type::HOSPITAL) return "Only a hospital has beds.";
		if (building.opens > MINUTES_IN_DAY || building.closes > MINUTES_IN_DAY) return "A building opens or closes after the end of the day.";
	}
	for (auto& station : town.stations)
	{
		if (!on_grid(station.x, station.y)) return "A station is outside the town.";
		if (!used.emplace(((uint64_t)station.x << 32) | station.y, nullptr).second) return "Two things are on the same square.";
		if (station.types.empty() || station.types.size() > (size_t)transport_type::COUNT) return "A station needs between one and four types of transport.";
		for (auto type : station.types) if (type >= transport_type::COUNT) return "A station has an unknown type of transport.";
	}
	std::unordered_set<std::string> names;
	for (auto& line : town.lines)
	{
		if (line.name.empty()) return "A line needs a name.";
		if (!names.insert(line.name).second) return "There are two lines called " + line.name + ".";
		std::string problem = check_name(line.name);
		if (!problem.empty()) return problem;
		if (line.type >= transport_type::COUNT) return "A line has an unknown type of transport.";
		for (auto stop : line.stops)
		{
			if (stop >= town.stations.size()) return "The line " + line.name + " stops at a station that does not exist.";
			bool served = false;
			for (auto type : town.stations[stop].types) if (type == line.type) served = true;
			if (!served) return "The line " + line.name + " stops at a station without its type of transport.";
		}
	}
	names.clear();
	for (auto& road : town.roads)
	{
		if (road.name.empty()) return "A road needs a name.";
		if (!names.insert(road.name).second) return "There are two roads called " + road.name + ".";
		std::string problem = check_name(road.name);
		if (!problem.empty()) return problem;
		if (road.type >= road_type::COUNT) return "A road has an unknown type.";
		if (!road.on_foot && !road.by_car && !road.by_bus) return "Nobody may use the road " + road.name + ".";
		if (road.speed != 0 && !between(road.speed, 1, 200)) return "The speed along a road needs to be between 1 and 200 kilometres an hour, or 0 for no limit.";
		if (road.points.size() < 2) return "A road needs to go from one square to another.";
		for (size_t i = 0; i < road.points.size(); i++)
		{
			if (!on_grid(road.points[i].x, road.points[i].y)) return "The road " + road.name + " goes outside the town.";
			if (i == 0) continue;
			const road_point& from = road.points[i - 1], & to = road.points[i];
			if (from == to) return "The road " + road.name + " goes from a square to itself.";
			if (from.x != to.x && from.y != to.y) return "Each part of a road goes straight across or up. Lay a slanting one as steps.";
		}
	}
	std::unordered_set<uint64_t> with_doors;
	for (auto& door : town.doors)
	{
		uint64_t key = ((uint64_t)door.building.x << 32) | door.building.y;
		if (!used.count(key)) return "There is a door with no building or station.";
		if (!with_doors.insert(key).second) return "A building has two doors.";
		if (road_at(town, door.onto, road_user::FOOT) == nullptr) return "A door needs to open onto a road that people can walk along.";
	}
	std::set<std::pair<uint32_t, uint32_t>> parks;
	for (auto& park : town.car_parks)
	{
		if (!on_grid(park.where.x, park.where.y)) return "A car park is outside the town.";
		if (!parks.insert({ park.where.x, park.where.y }).second) return "There are two car parks on the same square.";
		if (!between(park.spaces, 0, 100000)) return "A car park needs to have 100,000 spaces or fewer.";
	}
	std::set<std::pair<std::string, uint32_t>> changed;
	for (auto& change : town.changes)
	{
		if (change.type >= change_type::COUNT) return "A change to the town is of an unknown kind.";
		if (!names.count(change.road)) return "There is no road called " + change.road + " to close or reopen.";
		if (!changed.insert({ change.road, change.minute }).second) return "The road " + change.road + " closes or reopens twice in the same minute.";
	}
	for (auto& slowdown : town.slowdowns)
	{
		auto road = std::find_if(town.roads.begin(), town.roads.end(), [&](auto& road) { return road.name == slowdown.road; });
		if (road == town.roads.end()) return "There is no road called " + slowdown.road + " to slow down.";
		if (!between(slowdown.speed, SLOWEST_SHARE, 1)) return "A slowdown leaves a share of the usual speed between 0.01 and 1. To stop a road altogether, close it.";
		if (slowdown.ends <= slowdown.starts) return "The slowdown of " + slowdown.road + " needs to end after it starts.";
		if (slowdown.part >= slowed_part::COUNT) return "A slowdown is of an unknown part of a road.";
		uint32_t begins, ends;
		if (slowdown.part != slowed_part::WHOLE_ROAD && !part_of_road(*road, slowdown.from, slowdown.to, begins, ends))
		{
			return "The slowdown of " + slowdown.road + " needs to go from one junction of it to another. Add a junction where there is none.";
		}
	}
	return "";
}

std::string save_scenario(const scenario& town, const std::string& filepath)
{
	std::string problem = check_scenario(town);
	if (!problem.empty()) return problem;

	writer body;
	for (auto& section : SECTIONS)
	{
		writer contents;
		section.write(contents, town);
		if (contents.bytes.empty()) continue; // nothing to say, and whoever reads the file will use the usual values
		body.section(section.tag, contents);
	}
	writer file;
	file.bytes = MAGIC;
	file.number(FORMAT_VERSION);
	file.number((uint16_t)0);
	file.number((uint32_t)body.bytes.size());
	file.number((uint32_t)0);
	file.bytes += body.bytes;
	writer sum;
	sum.number(checksum(file.bytes));
	file.bytes.replace(CHECKSUM_AT, 4, sum.bytes);

	// Write a new file and then swap it in, so that a failed save never spoils the old one.
	std::string temporary = filepath + ".saving";
	std::error_code error;
	{
		std::ofstream out(temporary, std::ios::binary);
		out.write(file.bytes.data(), (std::streamsize)file.bytes.size());
		out.close();
		if (!out)
		{
			std::filesystem::remove(temporary, error);
			return "The file " + filepath + " could not be written.";
		}
	}
	std::filesystem::rename(temporary, filepath, error);
	if (error)
	{
		std::string reason = error.message();
		std::filesystem::remove(temporary, error);
		return "The file " + filepath + " could not be replaced: " + reason + ".";
	}
	return "";
}

std::string load_scenario(scenario& town, const std::string& filepath)
{
	std::ifstream in(filepath, std::ios::binary);
	if (!in) return "The file " + filepath + " could not be opened.";
	std::string bytes{ std::istreambuf_iterator<char>(in), {} };

	if (bytes.rfind("Tile_Size", 0) == 0) return "This scenario was made by the older version of CovidSim, which this one cannot open.";
	if (bytes.size() < HEADER_SIZE || bytes.compare(0, MAGIC.size(), MAGIC) != 0) return "This is not a CovidSim scenario.";

	try
	{
		reader header(bytes, MAGIC.size(), HEADER_SIZE);
		uint16_t version = header.number<uint16_t>();
		header.skip(2);
		uint32_t length = header.number<uint32_t>();
		uint32_t expected = header.number<uint32_t>();
		if (length != bytes.size() - HEADER_SIZE || expected != checksum(bytes)) return "This scenario is damaged or incomplete.";
		if (version > FORMAT_VERSION) return "This scenario was made by a newer version of CovidSim. Update CovidSim to open it.";

		scenario loaded;
		reader body(bytes, HEADER_SIZE, bytes.size());
		while (body.left() > 0)
		{
			std::string tag = body.tag();
			reader contents = body.part(body.number<uint32_t>());
			// sections this version does not know are left out, so that small additions do not break older programs
			for (auto& section : SECTIONS) if (section.tag == tag) section.read(contents, loaded);
		}
		std::string problem = check_scenario(loaded);
		if (!problem.empty()) return problem;
		town = loaded;
		return "";
	}
	catch (const std::runtime_error& problem)
	{
		return std::string("This scenario cannot be read: ") + problem.what() + ".";
	}
}

bool open_to_the_sky(building_type type)
{
	return type == building_type::PARK || type == building_type::PLAYGROUND
		|| type == building_type::SPORTS_GROUND || type == building_type::NATURE_RESERVE;
}

std::string describe_scenario(const scenario& town)
{
	std::string text;
	for (auto& setting : settings()) text += setting.name + " = " + setting.get(town) + "\n";
	return text;
}

std::string change_scenario(scenario& town, const std::string& name, const std::string& value)
{
	if (name == "disease")
	{
		return find_disease(value, town.disease) ? "" : "There is no ready-made disease called " + value + ". Try covid or flu.";
	}
	for (auto& setting : settings())
	{
		if (setting.name != name) continue;
		return setting.set(town, value) ? "" : value + " is not a number that " + name + " can use.";
	}
	return "There is no setting called " + name + ".";
}
