// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "resources/Asset_Paths.hpp"

#include "../scene/Json_Archive.hpp"
#include "core/Log.hpp"
#include "core/Platform.hpp"
#include "editor/Asset_Files.hpp"
#include "editor/Asset_List.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace engine
{

    namespace fs = std::filesystem;

    namespace
    {

        fs::path to_path (const std::string & text) { return platform::from_utf8 (text); }

        std::string read_text (const fs::path & path)
        {
            std::ifstream      file (path, std::ios::binary);
            std::ostringstream content;
            content << file.rdbuf ();
            return content.str ();
        }

        void write_text (const fs::path & path, const std::string & text)
        {
            std::ofstream file (path, std::ios::binary);
            file << text;
            if (!file) log_error ("Assets: cannot write '%s'", platform::to_utf8 (path).c_str ());
        }

        std::string get_file_name (const std::string & path) { return path.substr (path.find_last_of ('/') + 1); }

        void replace_all (std::string & text, const std::string & old_part, const std::string & new_part)
        {
            for (std::size_t at = text.find (old_part); at != std::string::npos; at = text.find (old_part, at + new_part.size ())) text.replace (at, old_part.size (), new_part);
        }

        /// The text as it is inside a JSON, without the last quote.
        std::string open_quote (const std::string & text)
        {
            std::string quoted = Json(text).dump ();
            quoted.pop_back ();
            return quoted;
        }

        /// The folders whose name says what is inside.
        bool is_fixed (const std::string & path) { return path == "scenes" || path == "prefabs" || path == "animations" || path == "shaders"; }

        bool is_valid_path (const std::string & path)
        {
            const bool has_bad_part = path.empty () || path.front () == '/' || path.back () == '/' || path.find ("//") != std::string::npos || path.find ("..") != std::string::npos;

            return !has_bad_part && path.find_first_of ("\\:*?\"<>|") == std::string::npos;
        }

        /// A .gltf can have its geometry and its images in other files, next to it.
        bool needs_other_files (const fs::path & file)
        {
            try                             { return !find_companions (file).empty (); }
            catch (const std::exception & ) { return true; }
        }

    }

    std::string follow_move (const std::string & path, const std::string & from, const std::string & to)
    {
        if (path == from) return to;

        return path.starts_with (from + "/") ? to + path.substr (from.size ()) : path;
    }

    std::string change_paths (std::string text, const std::string & from, const std::string & to, bool is_folder)
    {
        const char * const end = is_folder ? "/" : "\"";

        replace_all (text, open_quote (from) + end, open_quote (to) + end);

        return text;
    }

    std::string change_material_name (const std::string & text, const std::string & from, const std::string & to)
    {
        const std::string quoted = Json(from).dump (), replacement = Json(to).dump ();

        std::string result;
        std::size_t done = 0;

        for (std::size_t at = text.find (quoted); at != std::string::npos; at = text.find (quoted, at + quoted.size ()))
        {
            // Backwards: the colon, and the name of the field between quotes.

            const std::size_t colon = at == 0 ? std::string::npos : text.find_last_not_of (" \t\r\n", at - 1);
            if (colon == std::string::npos || colon == 0 || text[colon] != ':') continue;

            const std::size_t last = text.find_last_not_of (" \t\r\n", colon - 1);
            if (last == std::string::npos || last == 0 || text[last] != '"') continue;

            const std::size_t first = text.rfind ('"', last - 1);
            if (first == std::string::npos || text.substr (first, last - first).find ("material") == std::string::npos) continue;

            result.append (text, done, at - done).append (replacement);
            done = at + quoted.size ();
        }

        return result.append (text, done);
    }

    std::string remove_from_library (const std::string & library, const std::string & name, const std::string & replacement, const std::string & current)
    {
        Json result = Json::parse (library);

        result.erase (name);

        if (!result.contains (replacement))
        {
            const Json other = Json::parse (current);
            if (other.contains (replacement)) result[replacement] = other[replacement];
        }

        return to_pretty_text (result);
    }

    std::vector< std::string > list_folders (const std::string & assets_folder)
    {
        std::vector< std::string > folders;
        std::error_code            error;
        const fs::path             root = to_path (assets_folder);

        for (fs::recursive_directory_iterator entry (root, fs::directory_options::skip_permission_denied, error), end; !error && entry != end; entry.increment (error))
        {
            std::error_code entry_error;
            if (!entry->is_directory (entry_error)) continue;

            const std::u8string text = entry->path ().lexically_relative (root).generic_u8string ();
            folders.emplace_back (text.begin (), text.end ());
        }

        std::ranges::sort (folders);

        return folders;
    }

    Asset_Paths::Asset_Paths (std::string assets_folder)
    :
        root(std::move(assets_folder))
    {
        const fs::path file = to_path (root + file_name);

        std::error_code error;
        if (!fs::exists (file, error)) return;

        try
        {
            const Json json = Json::parse (read_text (file));

            if (json.contains ("files"))     json["files"]    .get_to (files);
            if (json.contains ("materials")) json["materials"].get_to (materials);
        }
        catch (const Json::exception & exception)
        {
            log_error ("Assets: %s: %s", file_name, exception.what ());
        }
    }

    std::string Asset_Paths::find (const std::string & path)
    {
        std::error_code error;

        if (path.empty () || fs::exists (to_path (root + path), error)) return path;

        for (const auto & [old_path, new_path] : files) if (old_path == path && fs::exists (to_path (root + new_path), error)) return new_path;

        if (const auto known = found.find (path); known != found.end () && fs::exists (to_path (root + known->second), error)) return known->second;

        // Moved with the file explorer. If there are several with that name, it cannot be known which one it is.

        std::vector< std::string > options;

        for (const Asset & asset : list_assets (root)) if (get_file_name (asset.path) == get_file_name (path)) options.push_back (asset.path);

        if (options.size () != 1) return path;

        log_warning ("Assets: %s is now %s. Save the scene to keep the new path", path.c_str (), options.front ().c_str ());

        return found[path] = options.front ();
    }

    std::string Asset_Paths::find_material (const std::string & name) const
    {
        const auto entry = materials.find (name);
        return entry != materials.end () ? entry->second : "";
    }

    std::vector< std::string > Asset_Paths::list_json_files () const
    {
        std::vector< std::string > list;

        for (const Asset & asset : list_assets (root)) if (asset.path.ends_with (".json") && asset.path != file_name) list.push_back (root + asset.path);

        // The project says which is the first scene. Its file is next to the assets.

        const fs::path  project = to_path (root).parent_path ().parent_path () / "project.json";
        std::error_code error;
        if (fs::exists (project, error)) list.push_back (platform::to_utf8 (project));

        return list;
    }

    std::vector< std::string > Asset_Paths::find_users (const std::string & path) const
    {
        std::error_code   error;
        const bool        is_folder = fs::is_directory (to_path (root + path), error);
        const std::string part      = open_quote (path) + (is_folder ? "/" : "\"");

        std::vector< std::string > users;

        for (const std::string & file : list_json_files ())
        {
            if (read_text (to_path (file)).find (part) != std::string::npos) users.push_back (file.starts_with (root) ? file.substr (root.size ()) : file);
        }

        return users;
    }

    std::vector< std::string > Asset_Paths::find_material_users (const std::string & name) const
    {
        std::vector< std::string > users;

        for (const std::string & file : list_json_files ())
        {
            const std::string text = read_text (to_path (file));

            if (change_material_name (text, name, "") != text) users.push_back (file.starts_with (root) ? file.substr (root.size ()) : file);
        }

        return users;
    }

    std::string Asset_Paths::plan_move (const std::string & from, const std::string & to, std::vector< std::pair< std::string, std::string > > & moves) const
    {
        if (!is_valid_path (to)) return "Assets: '" + to + "' is not a valid name";

        const fs::path  source = to_path (root + from), destination = to_path (root + to);
        std::error_code error;

        if (from.empty () || !fs::exists (source, error)) return "Assets: there is no " + from;

        const bool is_folder = fs::is_directory (source, error);

        // The same name with other capitals is the same file in Windows, and that is fine.
        if (fs::exists (destination, error) && !fs::equivalent (source, destination, error)) return "Assets: " + to + " already exists";

        if (is_folder)
        {
            if (is_fixed (from))              return "Assets: the folder " + from + " needs that name";
            if (to.starts_with (from + "/"))  return "Assets: a folder cannot be inside itself";

            for (const Asset & asset : list_assets (root)) if (asset.path.starts_with (from + "/")) moves.emplace_back (asset.path, to + asset.path.substr (from.size ()));
        }
        else
        {
            if (source.extension () != destination.extension ()) return "Assets: " + from + " needs its extension";
            if (needs_other_files (source))                      return "Assets: " + from + " uses other files next to it: move its folder";

            moves.emplace_back (from, to);
        }

        for (const auto & [old_path, new_path] : moves)
        {
            const Asset_Type type = asset_type_of (old_path);

            if (type == Asset_Type::shader || (type == Asset_Type::other && !is_folder)) return "Assets: " + old_path + " has to stay where it is";
            if (type != asset_type_of (new_path))
            {
                return std::string("Assets: ") + (type == Asset_Type::scene     ? "a scene has to be in scenes/"
                                                : type == Asset_Type::animation ? "an animation has to be in animations/"
                                                :                                 "a prefab has to be in prefabs/");
            }
        }

        return {};
    }

    std::string Asset_Paths::find_problem (const std::string & from, const std::string & to) const
    {
        std::vector< std::pair< std::string, std::string > > moves;

        return plan_move (from, to, moves);
    }

    void Asset_Paths::move (const std::string & from, const std::string & to)
    {
        std::vector< std::pair< std::string, std::string > > moves;

        if (const std::string problem = plan_move (from, to, moves); !problem.empty ()) throw std::runtime_error (problem);

        const fs::path source = to_path (root + from), destination = to_path (root + to);
        const bool     is_folder = fs::is_directory (source);

        fs::create_directories (destination.parent_path ());
        fs::rename             (source, destination);

        for (const std::string & file : list_json_files ())
        {
            const std::string text = read_text (to_path (file)), changed = change_paths (text, from, to, is_folder);
            if (changed != text) write_text (to_path (file), changed);
        }

        for (const auto & [old_path, new_path] : moves)
        {
            for (auto & [older, present] : files) if (present == old_path) present = new_path;

            files[old_path] = new_path;
            files.erase (new_path);                     // it is a real one again
        }

        save ();

        log_info ("Assets: %s is now %s", from.c_str (), to.c_str ());
    }

    void Asset_Paths::rename_material (const std::string & from, const std::string & to)
    {
        for (const std::string & file : list_json_files ())
        {
            const std::string text = read_text (to_path (file)), changed = change_material_name (text, from, to);
            if (changed != text) write_text (to_path (file), changed);
        }

        for (auto & [older, present] : materials) if (present == from) present = to;

        materials[from] = to;
        materials.erase (to);
        save ();
    }

    void Asset_Paths::save () const
    {
        Json json = Json::object ();
        json["files"]     = files;
        json["materials"] = materials;

        write_text (to_path (root + file_name), to_pretty_text (json));
    }

}
