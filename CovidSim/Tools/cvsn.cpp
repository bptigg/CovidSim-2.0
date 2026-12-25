// The command-line scenario editor. It makes, shows and changes .cvsn files, by typing or from a script.
#include <filesystem>
#include <iostream>
#include <string>

#include "Editor.h"
#include "EditorCommands.h"

#ifdef _WIN32
#include <io.h>
#include <cstdio>
#else
#include <unistd.h>
#endif

namespace
{
	const char* const USAGE =
		"cvsn edit   town.cvsn                     edit by typing commands; type help for a list\n"
		"cvsn edit   town.cvsn < commands.txt      edit from a script, stopping at the first mistake\n"
		"cvsn map    town.cvsn                     draw the town in letters\n"
		"cvsn show   town.cvsn                     print the settings and what is in the town\n"
		"cvsn script town.cvsn                     print the commands that would rebuild it\n"
		"cvsn new    town.cvsn [setting=value ...] make a scenario; disease=covid and disease=flu are ready-made\n"
		"cvsn set    town.cvsn setting=value ...   change its settings\n";

	int fail(const std::string& problem)
	{
		std::cerr << problem << std::endl;
		return 1;
	}

	bool typing()
	{
#ifdef _WIN32
		return _isatty(_fileno(stdin)) != 0;
#else
		return isatty(STDIN_FILENO) != 0;
#endif
	}

	int edit(const std::string& filepath)
	{
		scenario_editor editor;
		if (std::filesystem::exists(filepath))
		{
			std::string problem = editor.open(filepath);
			if (!problem.empty()) return fail(problem);
		}
		else editor.start(scenario(), filepath);

		bool person = typing();
		if (person) std::cout << editor.town().name << ". Type help for the commands, and quit to leave." << std::endl;

		bool warned = false;
		std::string command;
		for (int number = 1; (person && std::cout << "> " << std::flush), std::getline(std::cin, command); number++)
		{
			size_t first = command.find_first_not_of(" \t\r"), last = command.find_last_not_of(" \t\r");
			std::string word = first == std::string::npos ? "" : command.substr(first, last - first + 1);
			if (word == "quit" || word == "exit")
			{
				if (!person || warned || !editor.unsaved()) break;
				std::cout << "There are changes you have not saved. Type save to keep them, or quit again to lose them." << std::endl;
				warned = true;
				continue;
			}
			warned = false;

			std::string problem = run_command(editor, command, std::cout);
			std::cout << std::flush;
			if (problem.empty()) continue;
			if (!person) return fail("Stopped at line " + std::to_string(number) + ": " + problem);
			std::cout << problem << std::endl;
		}
		if (editor.unsaved() && !warned) return fail("The changes were not saved. Finish with the save command to keep them.");
		return 0;
	}
}

int main(int argc, char* argv[])
{
	std::string command = argc > 1 ? argv[1] : "";
	bool settings = command == "new" || command == "set";
	bool known = settings || command == "edit" || command == "map" || command == "show" || command == "script";
	if (!known || argc < 3 || (!settings && argc > 3) || (command == "set" && argc == 3)) return fail(USAGE);
	std::string filepath = argv[2];

	if (command == "edit") return edit(filepath);

	scenario_editor editor;
	if (command != "new")
	{
		std::string problem = editor.open(filepath);
		if (!problem.empty()) return fail(problem);
	}
	if (command == "script")
	{
		std::cout << write_script(editor.town());
		return 0;
	}
	if (command == "map" || command == "show")
	{
		std::string problem = run_command(editor, command, std::cout);
		return problem.empty() ? 0 : fail(problem);
	}

	// all the changes are made together, so that they are only checked once they are complete
	scenario town = editor.town();
	bool grid_given = false;
	for (int i = 3; i < argc; i++)
	{
		std::string change = argv[i];
		size_t equals = change.find('=');
		if (equals == std::string::npos) return fail("Write each change as setting=value, not " + change + ".");
		std::string problem = change_scenario(town, change.substr(0, equals), change.substr(equals + 1));
		if (!problem.empty()) return fail(problem);
		if (change.substr(0, equals) == "grid_size") grid_given = true;
	}
	// a new town is as crowded as the default one unless a size was asked for
	if (command == "new" && !grid_given) town.grid_size = town_size(town.people);

	std::string problem = save_scenario(town, filepath);
	if (!problem.empty()) return fail(problem);
	std::cout << "Saved " << filepath << std::endl;
	return 0;
}
