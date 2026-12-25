#pragma once

// Plain test program: each TEST registers itself, and main() in tests.cpp runs them all.
#include <chrono>
#include <fstream>
#include <map>
#include <filesystem>
#include <functional>
#include <iostream>
#include <string>
#include <vector>

namespace harness
{
	struct Test { std::string name; std::function<void()> body; };
	inline std::vector<Test>& tests() { static std::vector<Test> all; return all; }
	inline int failures = 0;

	struct Register { Register(const char* name, std::function<void()> body) { tests().push_back({ name, body }); } };

	inline std::string temp_file(const std::string& name) { return (std::filesystem::temp_directory_path() / name).string(); }

	template<typename A, typename B>
	void check_equal(const A& actual, const B& expected, const char* what, int line)
	{
		if (!(actual == expected))
		{
			failures++;
			std::cout << "    line " << line << ": " << what << " was " << actual << ", expected " << expected << "\n";
		}
	}
}

#define JOIN_(a, b) a##b
#define JOIN(a, b) JOIN_(a, b)
#define TEST(name) static void JOIN(test_, __LINE__)(); static harness::Register JOIN(reg_, __LINE__)(name, JOIN(test_, __LINE__)); static void JOIN(test_, __LINE__)()
#define CHECK_EQUAL(actual, expected) harness::check_equal((actual), (expected), #actual, __LINE__)
#define CHECK(condition) harness::check_equal(static_cast<bool>(condition), true, #condition, __LINE__)

namespace harness
{
	using Results = std::map<std::string, std::vector<long long>>;

	// Runs the real program in its own folder and reads back what it saved.
	inline Results run_program(const std::string& name, const std::string& options)
	{
		namespace fs = std::filesystem;
		fs::path start = fs::current_path();
		fs::path folder = fs::temp_directory_path() / ("covidsim_test_" + name);
		fs::remove_all(folder);
		fs::create_directories(folder);
		fs::current_path(folder);
		std::string command = std::string("\"") + COVIDSIM_EXE + "\" " + options;
#ifdef _WIN32
		command = "\"" + command + " > run.txt\"";
#else
		command = "timeout 60 " + command + " > run.txt";
#endif
		CHECK_EQUAL(std::system(command.c_str()), 0);

		Results results;
		if (fs::exists("Output"))
		{
			for (auto& entry : fs::recursive_directory_iterator("Output"))
			{
				if (entry.path().extension() != ".CVO") continue;
				std::ifstream file(entry.path());
				long long number;
				auto& column = results[entry.path().stem().string()];
				while (file >> number) column.push_back(number);
			}
		}
		fs::current_path(start);
		fs::remove_all(folder);
		return results;
	}
}
