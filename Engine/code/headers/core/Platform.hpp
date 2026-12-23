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

    /// The window of the system to choose a folder. Empty if the user cancels.
    std::optional< std::filesystem::path > pick_folder (const std::string & title);

    /// The window of the system to choose files with those extensions (".png"). Empty if the user cancels.
    std::vector< std::filesystem::path > pick_files (const std::string & title, const std::string & kind, const std::vector< std::string > & extensions);

    /// The same for only one file.
    std::optional< std::filesystem::path > pick_file_to_open (const std::string & title, const std::string & kind, const std::string & extension);

    /// The window of the system to choose where to write a file, with a name to start from. It asks before replacing.
    std::optional< std::filesystem::path > pick_file_to_save (const std::string & title, const std::string & name, const std::string & kind, const std::string & extension);

    /// Opens the file explorer in the folder of a file, with it selected.
    void show_file (const std::filesystem::path & file);

    /// Opens a folder in the file explorer.
    void show_folder (const std::filesystem::path & folder);

    /// Sends a file or a folder to the recycle bin. False if it could not.
    bool recycle (const std::filesystem::path & path);

    std::string           to_utf8   (const std::filesystem::path & path);
    std::filesystem::path from_utf8 (const std::string & text);

}
