#pragma once

// Plain test program: each TEST registers itself, and main() in tests.cpp runs them all.
#include <chrono>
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
