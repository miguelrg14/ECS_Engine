// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace engine::platform
{

    /// Where this program is.
    std::filesystem::path get_executable ();

    /// The folder of what belongs to the user: GENESIS_USER, or %APPDATA%/Genesis Engine.
    std::filesystem::path get_user_folder ();

    /// Starts another program and does not wait for it. False if it could not start.
    bool launch (const std::filesystem::path & executable, const std::vector< std::string > & arguments, const std::filesystem::path & working_folder);

    /// What opens a file of code, at a line (0: none).
    struct Code_Command
    {
        std::filesystem::path      program;
        std::vector< std::string > arguments;
    };

    /// With the program of the user (empty: VS Code if it is there, or the notepad). VS Code also opens the
    /// folder of the project. It does not start anything.
    Code_Command find_code_command (const std::string & editor, const std::filesystem::path & file, int line, const std::filesystem::path & project);

    /// The line that Windows receives: the program and each argument between quotes.
    std::wstring make_command_line (const std::filesystem::path & program, const std::vector< std::string > & arguments);

    /// Starts it. False if it could not, or if the program is not an .exe: a .bat would run through a
    /// shell, which would read the path as orders. The "open" action of Windows is never used.
    bool open_code (const std::string & editor, const std::filesystem::path & file, int line, const std::filesystem::path & project);

    /// The window of the system to choose a folder. Empty if the user cancels.
    std::optional< std::filesystem::path > pick_folder (const std::string & title);

    /// The window of the system to choose files with those extensions (".png"). Empty if the user cancels.
    std::vector< std::filesystem::path > pick_files (const std::string & title, const std::string & kind, const std::vector< std::string > & extensions);

    /// The same for only one file.
    std::optional< std::filesystem::path > pick_file_to_open (const std::string & title, const std::string & kind, const std::string & extension);

    /// The window of the system to choose where to write a file, with a name to start from. It asks before replacing.
    std::optional< std::filesystem::path > pick_file_to_save (const std::string & title, const std::string & name, const std::string & kind, const std::string & extension);

    /// A path as the shell of Windows understands it: absolute, with backslashes and without one at the end
    /// (but the one of a drive). It does not take a relative one, nor always one with '/'.
    std::wstring shell_path (const std::filesystem::path & path);

    /// Opens the file explorer in the folder of a file, with it selected. A warning if Windows says no.
    void show_file (const std::filesystem::path & file);

    /// Opens a folder in the file explorer. A warning if Windows says no.
    void show_folder (const std::filesystem::path & folder);

    /// Sends a file or a folder to the recycle bin. False if it could not.
    bool recycle (const std::filesystem::path & path);

    std::string           to_utf8   (const std::filesystem::path & path);
    std::filesystem::path from_utf8 (const std::string & text);

}
