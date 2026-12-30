#include "EditorCommands.h"

#include "Roads.h"

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <functional>
#include <map>
#include <stdexcept>
#include <unordered_map>

namespace
{
	// Thrown while reading a command, and turned into run_command's answer.
	struct mistake : std::runtime_error { using std::runtime_error::runtime_error; };

	// Splits on spaces. "Quotes" keep words together, \ keeps the next character as it is, and # starts a comment.
	std::vector<std::string> split(const std::string& command)
	{
		std::vector<std::string> words;
		size_t i = 0;
		auto space = [](char c) { return c == ' ' || c == '\t' || c == '\r'; };
		while (true)
		{
			while (i < command.size() && space(command[i])) i++;
			if (i == command.size() || command[i] == '#') return words;
			std::string word;
			bool quoted = false;
			for (; i < command.size() && (quoted || !space(command[i])); i++)
			{
				if (command[i] == '"') quoted = !quoted;
				else if (command[i] == '\\' && i + 1 < command.size()) word += command[++i];
				else word += command[i];
			}
			if (quoted) throw mistake("A \" is missing its partner.");
			words.push_back(word);
		}
	}

	std::string quote(const std::string& text)
	{
		std::string quoted = "\"";
		for (char c : text)
		{
			if (c == '"' || c == '\\') quoted += '\\';
			quoted += c;
		}
		return quoted + "\"";
	}

	uint32_t to_number(const std::string& text, int base = 10)
	{
		uint32_t value = 0;
		auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value, base);
		if (error != std::errc() || end != text.data() + text.size()) throw mistake(quote(text) + " is not a number that can be used here.");
		return value;
	}

	template<typename T> T to_type(const std::string& text)
	{
		T type{};
		if (find_type(text, type)) return type;
		std::string choices;
		for (int i = 0; i < (int)T::COUNT; i++) choices += (i ? ", " : "") + type_name((T)i);
		throw mistake(quote(text) + " is not one of: " + choices + ".");
	}

	uint32_t to_minutes(const std::string& text) // 09:30
	{
		size_t colon = text.find(':');
		if (colon == std::string::npos) throw mistake("Write times like 09:30, not " + quote(text) + ".");
		uint32_t hours = to_number(text.substr(0, colon)), minutes = to_number(text.substr(colon + 1));
		if (hours > 24 || minutes > 59 || hours * 60 + minutes > 1440) throw mistake(quote(text) + " is not a time of day.");
		return hours * 60 + minutes;
	}
	std::string from_minutes(uint32_t minutes)
	{
		char buffer[32];
		std::snprintf(buffer, sizeof(buffer), "%02u:%02u", (unsigned)(minutes / 60), (unsigned)(minutes % 60));
		return buffer;
	}

	// The words of a command, taken one at a time.
	class arguments
	{
		std::vector<std::string> m_words;
		size_t m_next = 1;
		std::string m_usage;
	public:
		arguments(const std::vector<std::string>& words, const std::string& usage) : m_words(words), m_usage(usage) {}

		bool more() const { return m_next < m_words.size(); }
		std::string word()
		{
			if (!more()) throw mistake("Something is missing. Use: " + m_usage);
			return m_words[m_next++];
		}
		uint32_t number() { return to_number(word()); }
		void done() const
		{
			if (more()) throw mistake("There is something extra: " + quote(m_words[m_next]) + ". Use: " + m_usage);
		}
		uint32_t moment() // a day, of which the first is 1, and a time
		{
			uint32_t day = number();
			if (day < 1 || day > 100000) throw mistake("The first day of a run is day 1.");
			return (day - 1) * 1440 + to_minutes(word());
		}
		place_details details()
		{
			place_details details;
			while (more())
			{
				std::string text = word();
				size_t equals = text.find('=');
				std::string name = text.substr(0, equals), value = equals == std::string::npos ? "" : text.substr(equals + 1);
				if (equals == std::string::npos && text == "garden") details.garden = true;
				else if (equals == std::string::npos) details.size = to_type<building_size>(text);
				else if (name == "garden") details.garden = value == "yes" || value == "true" || value == "1";
				else if (name == "size") details.size = to_type<building_size>(value);
				else if (name == "staff") details.staff = to_number(value);
				else if (name == "capacity") details.capacity = to_number(value);
				else if (name == "beds") details.beds = to_number(value);
				else if (name == "hours")
				{
					size_t dash = value.find('-');
					if (dash == std::string::npos) throw mistake("Write opening hours like hours=09:00-17:30.");
					details.opens = to_minutes(value.substr(0, dash));
					details.closes = to_minutes(value.substr(dash + 1));
				}
				else throw mistake("There is no detail called " + quote(name) + ". Use: " + m_usage);
			}
			return details;
		}
	};

	std::string hours(const scenario_building& building)
	{
		return from_minutes(building.opens) + "-" + from_minutes(building.closes);
	}

	std::string colour(const scenario_line& line)
	{
		char buffer[8];
		std::snprintf(buffer, sizeof(buffer), "%02x%02x%02x", line.red, line.green, line.blue);
		return buffer;
	}

	std::string types(const scenario_station& station)
	{
		std::string text;
		for (auto type : station.types) text += (text.empty() ? "" : ",") + type_name(type);
		return text;
	}

	std::string users(const scenario_road& road)
	{
		std::string text;
		for (int i = 0; i < (int)road_user::COUNT; i++) if (road.lets((road_user)i)) text += (text.empty() ? "" : ",") + type_name((road_user)i);
		return text;
	}

	std::string number(double value)
	{
		char buffer[64];
		return std::string(buffer, std::to_chars(buffer, buffer + sizeof(buffer), value).ptr);
	}

	double to_speed(const std::string& text)
	{
		double value = 0;
		auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
		if (error != std::errc() || end != text.data() + text.size()) throw mistake(quote(text) + " is not a speed in kilometres an hour.");
		return value;
	}

	double to_share(const std::string& text)
	{
		double value = 0;
		auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
		if (error != std::errc() || end != text.data() + text.size()) throw mistake(quote(text) + " is not a share of the usual speed, such as 0.5 for half of it.");
		return value;
	}

	void list_roads(const scenario& town, std::ostream& out)
	{
		if (town.roads.empty()) out << "There are no roads, so people cross open ground.\n";
		for (auto& road : town.roads)
		{
			out << road.name << " (" << type_name(road.type) << ", for " << users(road);
			if (road.speed > 0) out << ", up to " << number(road.speed) << " km/h";
			out << ")\n  ";
			for (size_t i = 0; i < road.points.size(); i++) out << (i ? ", " : "") << road.points[i].x << " " << road.points[i].y;
			out << "\n";
		}
	}

	// When a change happens, as it is typed: the day, of which the first is 1, and the time.
	std::string moment(uint32_t minute) { return std::to_string(minute / 1440 + 1) + " " + from_minutes(minute % 1440); }

	const char* command_for(change_type type) { return type == change_type::ROAD_CLOSES ? "close-road" : "reopen-road"; }

	void list_changes(const scenario& town, std::ostream& out)
	{
		if (town.changes.empty()) out << (town.slowdowns.empty() ? "Nothing changes during a run.\n" : "No road closes or reopens during a run.\n");
		if (!town.slowdowns.empty()) out << "Some roads are slowed down: type slowdowns to list them.\n";
		for (size_t i = 0; i < town.changes.size(); i++)
		{
			const scenario_change& change = town.changes[i];
			out << i + 1 << ". Day " << moment(change.minute) << ": " << change.road << (change.type == change_type::ROAD_CLOSES ? " closes" : " reopens") << "\n";
		}
	}

	void list_slowdowns(const scenario& town, std::ostream& out)
	{
		if (town.slowdowns.empty()) out << "No road is slowed down during a run.\n";
		for (size_t i = 0; i < town.slowdowns.size(); i++)
		{
			const scenario_slowdown& one = town.slowdowns[i];
			std::string from = std::to_string(one.from.x) + " " + std::to_string(one.from.y), to = std::to_string(one.to.x) + " " + std::to_string(one.to.y);
			out << i + 1 << ". Day " << moment(one.starts) << " to day " << moment(one.ends) << ": " << one.road << " goes at " << number(one.speed) << " of its usual speed, "
				<< (one.part == slowed_part::WHOLE_ROAD ? "all along it" : one.part == slowed_part::ONE_WAY ? "from " + from + " to " + to + " only" : "between " + from + " and " + to) << "\n";
		}
	}

	// Which road each door is on, for one square or for them all.
	void show_doors(const scenario& town, std::ostream& out, const road_point* only = nullptr)
	{
		auto doors = list_doors(town);
		if (doors.empty() && !only) out << "There are no doors onto a road that people can walk along.\n";
		for (auto& door : doors)
		{
			if (only && !(*only == door.building)) continue;
			out << door.what << " " << door.building.x << " " << door.building.y << " opens onto " << door.road << " at " << door.onto.x << " " << door.onto.y
				<< (door.chosen ? " (chosen)" : "") << "\n";
		}
	}

	void show_junctions(const scenario& town, std::ostream& out)
	{
		auto junctions = list_junctions(town);
		if (junctions.empty()) out << "There are no roads, and so no junctions.\n";
		for (auto& junction : junctions)
		{
			out << junction.where.x << " " << junction.where.y << ": ";
			for (size_t i = 0; i < junction.roads.size(); i++) out << (i ? ", " : "") << junction.roads[i];
			out << "\n";
		}
	}

	// The details that road and change-road have in common: who it is for, how fast, and where it goes, which takes the
	// place of where it went. False if the word is none of these.
	bool road_detail(scenario_road& road, const std::string& word, const std::function<uint32_t()>& next_number, bool& moved)
	{
		if (word.rfind("speed=", 0) == 0) road.speed = to_speed(word.substr(6));
		else if (word.rfind("for=", 0) == 0)
		{
			std::string list = word.substr(4) + ",";
			road.on_foot = road.by_car = road.by_bus = false;
			for (size_t from = 0, comma; (comma = list.find(',', from)) != std::string::npos; from = comma + 1)
			{
				road_user who = to_type<road_user>(list.substr(from, comma - from));
				(who == road_user::FOOT ? road.on_foot : who == road_user::CAR ? road.by_car : road.by_bus) = true;
			}
		}
		else if (word.find('=') != std::string::npos) return false;
		else
		{
			if (!moved) road.points.clear();
			moved = true;
			uint32_t x = to_number(word);
			road.points.push_back({ x, next_number() });
		}
		return true;
	}

	void look(const scenario& town, uint32_t x, uint32_t y, std::ostream& out)
	{
		bool built = false;
		for (auto& building : town.buildings)
		{
			if (building.x != x || building.y != y) continue;
			out << type_name(building.type) << ", " << type_name(building.size) << ", capacity " << building.capacity << ", staff " << building.staff
				<< (building.beds > 0 ? ", beds " + std::to_string(building.beds) : "")
				<< (building.opens == building.closes ? ", always open" : ", open " + hours(building)) << "\n";
			built = true; // other homes may share the square
		}
		if (built) return;
		for (size_t i = 0; i < town.stations.size(); i++)
		{
			auto& station = town.stations[i];
			if (station.x != x || station.y != y) continue;
			out << "station for " << types(station) << ", capacity " << station.capacity << ", staff " << station.staff << "\n";
			for (auto& line : town.lines) if (std::count(line.stops.begin(), line.stops.end(), i)) out << "  line " << line.name << "\n";
			return;
		}
		out << "empty\n";
	}

	void list_lines(const scenario& town, std::ostream& out)
	{
		if (town.lines.empty()) out << "There are no transport lines.\n";
		for (auto& line : town.lines)
		{
			out << line.name << " (" << type_name(line.type) << ", colour " << colour(line) << (line.loop ? ", loop" : "") << ")\n";
			for (size_t i = 0; i < line.stops.size(); i++)
			{
				auto& station = town.stations[line.stops[i]];
				out << "  " << i + 1 << ". " << station.x << " " << station.y << "\n";
			}
		}
	}

	void summary(const scenario& town, std::ostream& out)
	{
		out << describe_scenario(town) << "\n" << town.buildings.size() << " buildings, " << town.stations.size() << " stations, " << town.lines.size() << " transport lines";
		if (!town.roads.empty()) out << ", " << town.roads.size() << (town.roads.size() == 1 ? " road" : " roads");
		if (!town.changes.empty()) out << ", " << town.changes.size() << (town.changes.size() == 1 ? " change during a run" : " changes during a run");
		if (!town.slowdowns.empty()) out << ", " << town.slowdowns.size() << (town.slowdowns.size() == 1 ? " slowdown" : " slowdowns");
		out << "\n";
		std::map<building_type, size_t> counts;
		for (auto& building : town.buildings) counts[building.type]++;
		for (auto& [type, count] : counts) out << "  " << count << " x " << type_name(type) << "\n";
	}

	const char BUILDING_LETTERS[] = "hw+npscuk\"fritomgbda:yevPJ";
	const char STATION_LETTERS[] = "BLRT";
	static_assert(sizeof(BUILDING_LETTERS) - 1 == (size_t)building_type::COUNT);
	static_assert((int)building_type::PRISON + 1 == (int)building_type::COUNT); // it is last, so lists of what can be placed stop at it
	static_assert(sizeof(STATION_LETTERS) - 1 == (size_t)transport_type::COUNT);

	uint32_t squares_per_letter(area where, uint32_t max_width) { return (where.x2 - where.x1) / std::max(max_width, 1u) + 1; }

	// Which of two things to show when they share a letter's worth of map
	int importance(building_type type)
	{
		if (type == building_type::WALKING) return 1;
		if (type == building_type::HOUSE) return 2;
		if (type == building_type::GENERIC_WORK) return 4;
		return type == building_type::HOSPITAL || type == building_type::POLICE ? 6 : 5;
	}
	const int LINE_IMPORTANCE = 3, STATION_IMPORTANCE = 7;

	struct canvas
	{
		area where;
		uint32_t scale;
		int width, height;
		std::vector<char> letters;
		std::vector<int> ranks;

		canvas(area shown, uint32_t squares) : where(shown), scale(squares),
			width((shown.x2 - shown.x1) / squares + 1), height((shown.y2 - shown.y1) / squares + 1),
			letters((size_t)width * height, '.'), ranks((size_t)width * height, 0) {}

		int column(uint32_t x) const { return floor_divide((int)x - (int)where.x1); }
		int row(uint32_t y) const { return floor_divide((int)y - (int)where.y1); }
		int floor_divide(int value) const { int by = (int)scale; return value >= 0 ? value / by : -((by - 1 - value) / by); }

		void put(int column, int row, char letter, int rank)
		{
			if (column < 0 || row < 0 || column >= width || row >= height) return;
			size_t at = (size_t)row * width + column;
			if (rank == LINE_IMPORTANCE && ranks[at] == rank && letters[at] != letter) letter = '#'; // two lines cross
			if (rank < ranks[at]) return;
			letters[at] = letter;
			ranks[at] = rank;
		}

		// A straight line of - | / and \ between two stations, not covering either
		void connect(int x, int y, int end_x, int end_y)
		{
			int across = std::abs(end_x - x), up = std::abs(end_y - y);
			int step_x = end_x > x ? 1 : -1, step_y = end_y > y ? 1 : -1;
			int error = across - up;
			while (x != end_x || y != end_y)
			{
				bool moves_x = 2 * error > -up, moves_y = 2 * error < across;
				if (moves_x) { error -= up; x += step_x; }
				if (moves_y) { error += across; y += step_y; }
				if (x == end_x && y == end_y) return;
				put(x, y, !moves_y ? '-' : !moves_x ? '|' : step_x == step_y ? '/' : '\\', LINE_IMPORTANCE);
			}
		}
	};

	const std::vector<std::pair<std::string, std::string>>& usages()
	{
		static const std::vector<std::pair<std::string, std::string>> all = {
			{ "place", "place <type> <x> <y> [size] [garden] [staff=N] [capacity=N] [beds=N] [hours=09:00-17:30]" },
			{ "fill", "fill <type> <x1> <y1> <x2> <y2> [size] [garden] [staff=N] [capacity=N] [beds=N] [hours=09:00-17:30]" },
			{ "homes", "homes <x> <y> <3,2,1,4> [garden]" },
			{ "change", "change <x> <y> [size=large] [garden=yes] [staff=N] [capacity=N] [beds=N] [hours=09:00-17:30]" },
			{ "clear", "clear <x> <y> [x2 y2]" },
			{ "station", "station <x> <y> <transport>[,transport...] [staff=N] [capacity=N]" },
			{ "line", "line <name> <transport> [colour=ff8000] [loop]" },
			{ "stop", "stop <line> <x> <y> [position]" },
			{ "remove-stop", "remove-stop <line> <position>" },
			{ "remove-line", "remove-line <line>" },
			{ "rename-line", "rename-line <line> <new name>" },
			{ "loop", "loop <line> on|off" },
			{ "road", "road <name> road|street|footpath <x1> <y1> <x2> <y2> [x3 y3 ...] [for=foot,car,bus] [speed=30]" },
			{ "change-road", "change-road <road> [name=...] [type=street] [for=foot,car,bus] [speed=30] [x1 y1 x2 y2 ...]" },
			{ "remove-road", "remove-road <road>" },
			{ "close-road", "close-road <road> <day> <time>" },
			{ "reopen-road", "reopen-road <road> <day> <time>" },
			{ "remove-change", "remove-change <number>" },
			{ "changes", "changes" },
			{ "slow-road", "slow-road <road> <share of usual speed> <day> <time> <last day> <time> [x1 y1 x2 y2 [both]]" },
			{ "remove-slowdown", "remove-slowdown <number>" },
			{ "slowdowns", "slowdowns" },
			{ "junctions", "junctions" },
			{ "add-junction", "add-junction <road> <x> <y>" },
			{ "move-junction", "move-junction <x> <y> <new x> <new y>" },
			{ "remove-junction", "remove-junction <x> <y>" },
			{ "roads", "roads" },
			{ "door", "door <x> <y> <road x> <road y>" },
			{ "remove-door", "remove-door <x> <y>" },
			{ "doors", "doors" },
			{ "car-park", "car-park <x> <y> spaces=N" },
			{ "remove-car-park", "remove-car-park <x> <y>" },
			{ "car-parks", "car-parks" },
			{ "cut-off", "cut-off" },
			{ "set", "set <setting> <value>" },
			{ "disease", "disease covid|flu" },
			{ "map", "map [x1 y1 x2 y2]" },
			{ "key", "key" },
			{ "look", "look <x> <y>" },
			{ "lines", "lines" },
			{ "show", "show" },
			{ "undo", "undo" },
			{ "redo", "redo" },
			{ "save", "save [file]" },
			{ "help", "help" },
		};
		return all;
	}

	std::vector<std::pair<char, std::string>> key_entries()
	{
		std::vector<std::pair<char, std::string>> entries;
		for (int i = 0; i < (int)building_type::PRISON; i++) entries.push_back({ BUILDING_LETTERS[i], type_name((building_type)i) });
		for (int i = 0; i < (int)transport_type::COUNT; i++) entries.push_back({ STATION_LETTERS[i], type_name((transport_type)i) + " station" });
		entries.push_back({ 'X', "station with several types of transport" });
		entries.push_back({ '#', "transport lines crossing" });
		entries.push_back({ '=', "road or street" });
		entries.push_back({ ',', "footpath" });
		return entries;
	}

	std::string run(scenario_editor& editor, const std::vector<std::string>& words, std::ostream& out)
	{
		const std::string& command = words[0];
		auto usage = std::find_if(usages().begin(), usages().end(), [&](auto& entry) { return entry.first == command; });
		if (usage == usages().end()) return "There is no command called " + quote(command) + ". Type help for a list.";
		arguments in(words, usage->second);
		const scenario& town = editor.town();

		if (command == "place")
		{
			auto type = to_type<building_type>(in.word());
			uint32_t x = in.number(), y = in.number();
			return editor.place(type, x, y, in.details());
		}
		if (command == "fill")
		{
			auto type = to_type<building_type>(in.word());
			area where{};
			for (auto* corner : { &where.x1, &where.y1, &where.x2, &where.y2 }) *corner = in.number();
			return editor.fill(type, where, in.details());
		}
		if (command == "homes")
		{
			uint32_t x = in.number(), y = in.number();
			std::string list = in.word() + ",";
			std::vector<uint32_t> capacities;
			for (size_t from = 0, comma; (comma = list.find(',', from)) != std::string::npos; from = comma + 1) capacities.push_back(to_number(list.substr(from, comma - from)));
			bool garden = false;
			if (in.more())
			{
				if (in.word() != "garden") return "Use: " + usage->second;
				garden = true;
			}
			in.done();
			return editor.add_homes(x, y, capacities, garden);
		}
		if (command == "change")
		{
			uint32_t x = in.number(), y = in.number();
			if (!in.more()) in.word();
			return editor.change(x, y, in.details());
		}
		if (command == "clear")
		{
			area where{};
			where.x1 = where.x2 = in.number();
			where.y1 = where.y2 = in.number();
			if (in.more()) { where.x2 = in.number(); where.y2 = in.number(); }
			in.done();
			return editor.clear(where);
		}
		if (command == "station")
		{
			uint32_t x = in.number(), y = in.number();
			std::string list = in.word() + ",";
			std::vector<transport_type> all;
			for (size_t from = 0, comma; (comma = list.find(',', from)) != std::string::npos; from = comma + 1) all.push_back(to_type<transport_type>(list.substr(from, comma - from)));
			return editor.place_station(x, y, all, in.details());
		}
		if (command == "line")
		{
			scenario_line line;
			line.name = in.word();
			line.type = to_type<transport_type>(in.word());
			while (in.more())
			{
				std::string word = in.word();
				if (word == "loop") line.loop = true;
				else if (word.rfind("colour=", 0) == 0 && word.size() == 13)
				{
					uint32_t value = to_number(word.substr(7), 16);
					line.red = (uint8_t)(value >> 16);
					line.green = (uint8_t)(value >> 8);
					line.blue = (uint8_t)value;
				}
				else return "Use: " + usage->second;
			}
			return editor.add_line(line);
		}
		if (command == "stop")
		{
			std::string line = in.word();
			uint32_t x = in.number(), y = in.number();
			std::optional<size_t> position;
			if (in.more()) position = in.number();
			in.done();
			return editor.add_stop(line, x, y, position);
		}
		if (command == "remove-stop")
		{
			std::string line = in.word();
			uint32_t position = in.number();
			in.done();
			return editor.remove_stop(line, position);
		}
		if (command == "remove-line")
		{
			std::string line = in.word();
			in.done();
			return editor.remove_line(line);
		}
		if (command == "rename-line")
		{
			std::string line = in.word(), name = in.word();
			in.done();
			return editor.rename_line(line, name);
		}
		if (command == "loop")
		{
			std::string line = in.word(), state = in.word();
			in.done();
			if (state != "on" && state != "off") return "Use: " + usage->second;
			return editor.set_loop(line, state == "on");
		}
		if (command == "road")
		{
			std::string name = in.word();
			scenario_road road = usual_road(to_type<road_type>(in.word()));
			road.name = name;
			bool moved = false;
			while (in.more())
			{
				if (!road_detail(road, in.word(), [&] { return in.number(); }, moved)) return "Use: " + usage->second;
			}
			return editor.add_road(road);
		}
		if (command == "change-road")
		{
			std::string name = in.word();
			auto old = std::find_if(town.roads.begin(), town.roads.end(), [&](auto& road) { return road.name == name; });
			if (old == town.roads.end()) return "There is no road called " + name + ".";
			scenario_road road = *old;
			bool moved = false;
			if (!in.more()) in.word();
			while (in.more())
			{
				std::string word = in.word();
				if (word.rfind("name=", 0) == 0) road.name = word.substr(5);
				else if (word.rfind("type=", 0) == 0) road.type = to_type<road_type>(word.substr(5));
				else if (!road_detail(road, word, [&] { return in.number(); }, moved)) return "Use: " + usage->second;
			}
			return editor.change_road(name, road);
		}
		if (command == "add-junction")
		{
			std::string road = in.word();
			road_point where;
			where.x = in.number();
			where.y = in.number();
			in.done();
			return editor.add_junction(road, where);
		}
		if (command == "move-junction")
		{
			road_point from, to;
			for (auto* part : { &from.x, &from.y, &to.x, &to.y }) *part = in.number();
			in.done();
			return editor.move_junction(from, to);
		}
		if (command == "remove-junction")
		{
			road_point where;
			where.x = in.number();
			where.y = in.number();
			in.done();
			return editor.remove_junction(where);
		}
		if (command == "remove-road")
		{
			std::string road = in.word();
			in.done();
			return editor.remove_road(road);
		}
		if (command == "close-road" || command == "reopen-road")
		{
			scenario_change change;
			change.type = command == "close-road" ? change_type::ROAD_CLOSES : change_type::ROAD_REOPENS;
			change.road = in.word();
			change.minute = in.moment();
			in.done();
			return editor.add_change(change);
		}
		if (command == "slow-road")
		{
			scenario_slowdown slowdown;
			slowdown.road = in.word();
			slowdown.speed = to_share(in.word());
			slowdown.starts = in.moment();
			slowdown.ends = in.moment();
			if (in.more())
			{
				slowdown.part = slowed_part::ONE_WAY;
				for (auto* part : { &slowdown.from.x, &slowdown.from.y, &slowdown.to.x, &slowdown.to.y }) *part = in.number();
				if (in.more())
				{
					if (in.word() != "both") return "Use: " + usage->second;
					slowdown.part = slowed_part::BOTH_WAYS;
				}
			}
			in.done();
			return editor.add_slowdown(slowdown);
		}
		if (command == "remove-slowdown")
		{
			uint32_t position = in.number();
			in.done();
			return editor.remove_slowdown(position);
		}
		if (command == "remove-change")
		{
			uint32_t position = in.number();
			in.done();
			return editor.remove_change(position);
		}
		if (command == "car-park")
		{
			road_point where;
			where.x = in.number();
			where.y = in.number();
			std::string spaces = in.word();
			if (spaces.rfind("spaces=", 0) != 0) throw mistake("Say how many cars it is for, such as spaces=20.");
			in.done();
			return editor.set_car_park(where, to_number(spaces.substr(7)));
		}
		if (command == "remove-car-park")
		{
			road_point where;
			where.x = in.number();
			where.y = in.number();
			in.done();
			return editor.remove_car_park(where);
		}
		if (command == "door")
		{
			road_point building, onto;
			for (auto* part : { &building.x, &building.y, &onto.x, &onto.y }) *part = in.number();
			in.done();
			return editor.choose_door(building, onto);
		}
		if (command == "remove-door")
		{
			road_point building;
			building.x = in.number();
			building.y = in.number();
			in.done();
			return editor.remove_door(building);
		}
		if (command == "set")
		{
			std::string name = in.word(), value = in.word();
			in.done();
			return editor.set(name, value);
		}
		if (command == "disease")
		{
			std::string name = in.word();
			in.done();
			return editor.set("disease", name);
		}
		if (command == "map")
		{
			area where{ 0, 0, town.grid_size - 1, town.grid_size - 1 };
			if (in.more())
			{
				for (auto* corner : { &where.x1, &where.y1, &where.x2, &where.y2 }) *corner = in.number();
				if (where.x1 > where.x2) std::swap(where.x1, where.x2);
				if (where.y1 > where.y2) std::swap(where.y1, where.y2);
				if (where.x2 >= town.grid_size || where.y2 >= town.grid_size) return "Part of that area is outside the town.";
			}
			in.done();
			const uint32_t WIDTH = 72;
			std::string map = draw_map(town, where, WIDTH);
			out << map;
			uint32_t scale = squares_per_letter(where, WIDTH);
			if (scale > 1) out << "Each letter covers " << scale << " x " << scale << " squares.\n";
			std::string used;
			for (auto& [letter, meaning] : key_entries()) if (map.find(letter) != std::string::npos) used += (used.empty() ? "" : ", ") + std::string(1, letter) + " " + meaning;
			if (!used.empty()) out << used << "\n";
			return "";
		}
		if (command == "look")
		{
			uint32_t x = in.number(), y = in.number();
			in.done();
			if (x >= town.grid_size || y >= town.grid_size) return "That square is outside the town.";
			look(town, x, y, out);
			road_point here{ x, y };
			show_doors(town, out, &here);
			return "";
		}
		if (command == "save")
		{
			std::string filepath = in.more() ? in.word() : editor.filepath();
			in.done();
			if (filepath.empty()) return "Give the file a name, for example: save town.cvsn";
			std::string problem = editor.save(filepath);
			if (problem.empty()) out << "Saved " << filepath << "\n";
			return problem;
		}

		in.done();
		if (command == "key") out << map_key();
		if (command == "lines") list_lines(town, out);
		if (command == "junctions") show_junctions(town, out);
		if (command == "roads") list_roads(town, out);
		if (command == "doors") show_doors(town, out);
		if (command == "changes") list_changes(town, out);
		if (command == "slowdowns") list_slowdowns(town, out);
		if (command == "car-parks")
		{
			for (auto& park : town.car_parks) out << park.where.x << " " << park.where.y << ": " << park.spaces << (park.spaces == 1 ? " space\n" : " spaces\n");
			if (town.car_parks.empty()) out << "Every place has the usual number of parking spaces.\n";
		}
		if (command == "cut-off")
		{
			auto problems = cut_off_places(town);
			for (auto& problem : problems) out << problem << "\n";
			if (problems.empty()) out << (town.roads.empty() ? "There are no roads, so people cross open ground.\n" : "Nowhere is cut off.\n");
		}
		if (command == "show") summary(town, out);
		if (command == "help") out << command_help();
		if (command == "undo") return editor.undo();
		if (command == "redo") return editor.redo();
		return "";
	}
}

std::string run_command(scenario_editor& editor, const std::string& command, std::ostream& out)
{
	try
	{
		std::vector<std::string> words = split(command);
		return words.empty() ? "" : run(editor, words, out);
	}
	catch (const mistake& problem)
	{
		return problem.what();
	}
}

std::string command_help()
{
	std::string text;
	for (auto& [name, usage] : usages()) text += "  " + usage + "\n";
	text += "\nPut names with spaces in \"quotes\". Square 0 0 is at the bottom left.\n\nBuildings:";
	for (int i = 0; i < (int)building_type::PRISON; i++) text += (i % 7 == 0 ? "\n  " : ", ") + type_name((building_type)i);
	text += "\nTransport:\n  bus, light-rail, rapid-transit, train\nSizes:\n  small, medium, large\n";
	return text;
}

std::string write_script(const scenario& town)
{
	std::string script;
	auto say = [&script](const std::string& command) { script += command + "\n"; };

	// Every setting, written as "name = value". The shorter end of each range is lowered first and set last, so that it is
	// never longer than the longest on the way.
	const std::string lows[] = { "disease.latent_min", "crime.hurt_from", "crime.bed_from", "crime.no_car_from", "crime.shut_from",
		"crime.held_from", "crime.prison",
		"prison.age_from", "benefits.savings_from", "benefits.claw_from" };
	for (const std::string& low : lows) say("set " + low + " 0");
	std::vector<std::string> last;
	std::string settings = describe_scenario(town);
	for (size_t from = 0, end; (end = settings.find('\n', from)) != std::string::npos; from = end + 1)
	{
		std::string line = settings.substr(from, end - from);
		size_t equals = line.find(" = ");
		std::string name = line.substr(0, equals);
		std::string command = "set " + name + " " + quote(line.substr(equals + 3));
		if (std::find(std::begin(lows), std::end(lows), name) != std::end(lows)) last.push_back(command);
		else say(command);
	}
	for (const std::string& command : last) say(command);

	auto& list = town.buildings;
	auto key = [](uint32_t x, uint32_t y) { return ((uint64_t)x << 32) | y; };
	std::unordered_map<uint64_t, size_t> on_square;
	for (auto& building : list) on_square[key(building.x, building.y)]++;
	auto shared = [&](uint32_t x, uint32_t y) { auto found = on_square.find(key(x, y)); return found != on_square.end() && found->second > 1; };
	for (size_t i = 0; i < list.size();)
	{
		if (shared(list[i].x, list[i].y))
		{
			//homes that share a square: those listed one after another go in one command
			uint32_t x = list[i].x, y = list[i].y;
			bool garden = list[i].garden;
			std::string holds;
			for (; i < list.size() && list[i].x == x && list[i].y == y && list[i].garden == garden; i++)
			{
				holds += (holds.empty() ? "" : ",") + std::to_string(list[i].capacity);
			}
			say("homes " + std::to_string(x) + " " + std::to_string(y) + " " + holds + (garden ? " garden" : ""));
			continue;
		}
		// blocks of matching buildings, in the order fill would have made them, become one command
		auto matches = [&](size_t at, uint32_t x, uint32_t y)
		{
			if (at >= list.size() || shared(x, y)) return false; // fill would replace every home on a shared square
			scenario_building expected = list[i];
			expected.x = x;
			expected.y = y;
			return list[at] == expected;
		};
		uint32_t x = list[i].x, y = list[i].y, width = 1, height = 1;
		while (matches(i + width, x + width, y)) width++;
		auto row_matches = [&](uint32_t row)
		{
			for (uint32_t column = 0; column < width; column++) if (!matches(i + (size_t)row * width + column, x + column, y + row)) return false;
			return true;
		};
		while (row_matches(height)) height++;

		std::string details = " " + type_name(list[i].size) + (list[i].garden ? " garden" : "")
			+ " staff=" + std::to_string(list[i].staff) + " capacity=" + std::to_string(list[i].capacity);
		if (list[i].type == building_type::HOSPITAL) details += " beds=" + std::to_string(list[i].beds);
		if (list[i].opens != 0 || list[i].closes != 0) details += " hours=" + hours(list[i]);
		std::string corner = std::to_string(x) + " " + std::to_string(y);
		if (width == 1 && height == 1) say("place " + type_name(list[i].type) + " " + corner + details);
		else say("fill " + type_name(list[i].type) + " " + corner + " " + std::to_string(x + width - 1) + " " + std::to_string(y + height - 1) + details);
		i += (size_t)width * height;
	}
	for (auto& station : town.stations)
	{
		say("station " + std::to_string(station.x) + " " + std::to_string(station.y) + " " + types(station) + " staff=" + std::to_string(station.staff) + " capacity=" + std::to_string(station.capacity));
	}
	for (auto& line : town.lines)
	{
		say("line " + quote(line.name) + " " + type_name(line.type) + " colour=" + colour(line) + (line.loop ? " loop" : ""));
		for (auto stop : line.stops) say("stop " + quote(line.name) + " " + std::to_string(town.stations[stop].x) + " " + std::to_string(town.stations[stop].y));
	}
	for (auto& road : town.roads)
	{
		std::string command = "road " + quote(road.name) + " " + type_name(road.type);
		for (auto& point : road.points) command += " " + std::to_string(point.x) + " " + std::to_string(point.y);
		say(command + " for=" + users(road) + " speed=" + number(road.speed));
	}
	for (auto& door : town.doors)
	{
		say("door " + std::to_string(door.building.x) + " " + std::to_string(door.building.y) + " " + std::to_string(door.onto.x) + " " + std::to_string(door.onto.y));
	}
	for (auto& park : town.car_parks) say("car-park " + std::to_string(park.where.x) + " " + std::to_string(park.where.y) + " spaces=" + std::to_string(park.spaces));
	for (auto& change : town.changes) say(command_for(change.type) + (" " + quote(change.road)) + " " + moment(change.minute));
	for (auto& slowdown : town.slowdowns)
	{
		std::string command = "slow-road " + quote(slowdown.road) + " " + number(slowdown.speed) + " " + moment(slowdown.starts) + " " + moment(slowdown.ends);
		if (slowdown.part != slowed_part::WHOLE_ROAD) for (uint32_t part : { slowdown.from.x, slowdown.from.y, slowdown.to.x, slowdown.to.y }) command += " " + std::to_string(part);
		say(command + (slowdown.part == slowed_part::BOTH_WAYS ? " both" : ""));
	}
	return script;
}

std::string draw_map(const scenario& town, area where, uint32_t max_width)
{
	canvas map(where, squares_per_letter(where, max_width));

	for (bool footpaths : { true, false }) // so that a street shows where a path meets it
	{
		for (auto& road : town.roads)
		{
			if ((road.type == road_type::FOOTPATH) != footpaths) continue;
			for_each_square(road, [&](uint32_t x, uint32_t y) { map.put(map.column(x), map.row(y), footpaths ? ',' : '=', 0); });
		}
	}
	for (auto& building : town.buildings) map.put(map.column(building.x), map.row(building.y), BUILDING_LETTERS[(size_t)building.type], importance(building.type));
	for (auto& line : town.lines)
	{
		size_t links = line.stops.size() < 2 ? 0 : line.stops.size() - (line.loop ? 0 : 1);
		for (size_t i = 0; i < links; i++)
		{
			auto& from = town.stations[line.stops[i]];
			auto& to = town.stations[line.stops[(i + 1) % line.stops.size()]];
			map.connect(map.column(from.x), map.row(from.y), map.column(to.x), map.row(to.y));
		}
	}
	for (auto& station : town.stations) map.put(map.column(station.x), map.row(station.y), station.types.size() > 1 ? 'X' : STATION_LETTERS[(size_t)station.types[0]], STATION_IMPORTANCE);

	std::string text;
	size_t margin = std::to_string(where.y2).size();
	for (int row = map.height - 1; row >= 0; row--)
	{
		std::string label = std::to_string(where.y1 + row * map.scale);
		text += std::string(margin - label.size(), ' ') + label + " " + std::string(&map.letters[(size_t)row * map.width], map.width) + "\n";
	}
	std::string bottom(margin + 1, ' ');
	int spacing = std::to_string(where.x2).size() < 4 ? 5 : 10;
	for (int column = 0; column < map.width; column += spacing)
	{
		bottom.resize(margin + 1 + column, ' ');
		bottom += std::to_string(where.x1 + column * map.scale);
	}
	return text + bottom + "\n";
}

std::string map_key()
{
	std::string text = "  . empty\n";
	for (auto& [letter, meaning] : key_entries()) text += "  " + std::string(1, letter) + " " + meaning + "\n";
	return text + "  - | / \\ transport lines\n";
}
