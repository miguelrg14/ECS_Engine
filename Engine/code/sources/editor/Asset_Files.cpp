// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "editor/Asset_Files.hpp"

#include "../scene/Json_Archive.hpp"
#include "core/Log.hpp"
#include "core/Platform.hpp"
#include "resources/Asset_Paths.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <map>
#include <stdexcept>
#include <system_error>
#include <tuple>
#include <utility>

namespace engine
{

    namespace fs = std::filesystem;

    namespace
    {

        /// Windows does not tell capitals apart. Only the ones of English: enough to compare names.
        std::string lower (std::string text)
        {
            for (char & c : text) if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
            return text;
        }

        std::string read_all (const fs::path & file)
        {
            std::ifstream input (file, std::ios::binary);
            return { std::istreambuf_iterator< char >(input), std::istreambuf_iterator< char >() };
        }

        /// "a%20b" is "a b".
        std::string decode_uri (const std::string & uri)
        {
            const auto digit = [] (char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; };

            std::string text;

            for (std::size_t i = 0; i < uri.size (); ++i)
            {
                if (uri[i] == '%' && i + 2 < uri.size () && digit (uri[i + 1]) >= 0 && digit (uri[i + 2]) >= 0)
                {
                    text += char(digit (uri[i + 1]) * 16 + digit (uri[i + 2]));
                    i += 2;
                }
                else text += uri[i];
            }

            return text;
        }

        bool is_same_file (const fs::path & a, const fs::path & b)
        {
            std::error_code error;
            return fs::equivalent (a, b, error) && !error;
        }

        /// Why that file cannot be at that place of the assets, or empty.
        std::string find_place_problem (const fs::path & from, const std::string & to)
        {
            const Asset_Type type      = asset_type_of (to);
            const std::string extension = lower (platform::to_utf8 (from.extension ()));

            if (extension == ".json")
            {
                if (type != Asset_Type::scene && type != Asset_Type::prefab && type != Asset_Type::animation) return "scenes only go to scenes/, prefabs to prefabs/ and animations to animations/";
                if (!Json::accept (read_all (from)))                         return "it is not a valid JSON file";
                return {};
            }

            if (type == Asset_Type::other)                                        return "the engine does not use this type";
            if (type == Asset_Type::shader && !to.starts_with ("shaders/"))       return "shaders only go to shaders/";

            return {};
        }

        /// Adds the files of a .gltf and of everything inside a folder to a plan.
        struct Planner
        {
            const std::string & root;
            Copy_Plan           plan;
            std::set< std::string > taken;                      // what is going to exist, in small letters

            fs::path place (const std::string & path) const { return platform::from_utf8 (root + path); }

            void add (const fs::path & from, const std::string & wanted, const std::string & group)
            {
                Copy_Plan::Item item { from, wanted, false, group };

                // Two with the same name in one go: the second one takes another.
                if (taken.contains (lower (wanted))) item.to = find_free_path (root, wanted, taken);
                else
                {
                    std::error_code error;
                    item.exists = fs::exists (place (wanted), error);
                }

                taken.insert (lower (item.to));
                plan.items.push_back (std::move(item));
            }

            /// Why the files of a .gltf cannot be copied, or empty.
            static std::string check_companions (const fs::path & file, std::vector< std::string > & companions)
            {
                try
                {
                    companions = find_companions (file);
                }
                catch (const std::exception & exception)
                {
                    return exception.what ();
                }

                std::error_code error;

                for (const std::string & companion : companions)
                {
                    if (!fs::is_regular_file (file.parent_path () / platform::from_utf8 (companion), error)) return "it needs " + companion + ", which is not there";
                }

                return {};
            }

            void add_file (const fs::path & from, const std::string & folder, bool is_duplicate)
            {
                const std::string name = platform::to_utf8 (from.filename ());
                std::string       to   = join_path (folder, name);

                const auto refuse = [&] (const std::string & why) { plan.problems.push_back (name + ": " + why); };

                if (const std::string why = find_place_problem (from, to); !why.empty ()) return refuse (why);

                std::vector< std::string > companions;

                if (const std::string why = check_companions (from, companions); !why.empty ()) return refuse (why);

                if (companions.empty ())
                {
                    add (from, is_duplicate ? find_free_path (root, to, taken) : to, {});
                    return;
                }

                // With its files it goes to a folder of its own, which can be moved later.

                std::string group = join_path (folder, platform::to_utf8 (from.stem ()));

                if (is_duplicate || taken.contains (lower (group))) group = find_free_path (root, group, taken);

                taken.insert (lower (group));

                add (from, join_path (group, name), group);

                for (const std::string & companion : companions) add (from.parent_path () / platform::from_utf8 (companion), join_path (group, companion), group);
            }

            void add_folder (const fs::path & from, const std::string & folder, bool is_duplicate)
            {
                const std::string name = platform::to_utf8 (from.filename ());
                std::string       to   = join_path (folder, name);

                if (is_duplicate || taken.contains (lower (to))) to = find_free_path (root, to, taken);

                std::vector< fs::path > folders, files;
                std::error_code         error;

                for (fs::recursive_directory_iterator entry (from, fs::directory_options::skip_permission_denied, error), end; !error && entry != end; entry.increment (error))
                {
                    std::error_code entry_error;

                    if (entry->is_directory (entry_error)) folders.push_back (entry->path ());
                    else if (entry->is_regular_file (entry_error)) files.push_back (entry->path ());
                }

                if (error) plan.problems.push_back (name + ": not all of it can be read");

                std::ranges::sort (folders);
                std::ranges::sort (files);

                const auto target = [&] (const fs::path & path) { return join_path (to, platform::to_utf8 (path.lexically_relative (from))); };

                // What a .gltf names goes with it, whatever its type is.

                std::set< fs::path > companions, refused;

                for (const fs::path & file : files)
                {
                    std::vector< std::string > names;

                    if (const std::string why = check_companions (file, names); !why.empty ())
                    {
                        plan.problems.push_back (platform::to_utf8 (file.filename ()) + ": " + why);
                        refused.insert (file);
                    }
                    else for (const std::string & companion : names) companions.insert ((file.parent_path () / platform::from_utf8 (companion)).lexically_normal ());
                }

                plan.folders.push_back (to);
                taken.insert (lower (to));

                for (const fs::path & path : folders) plan.folders.push_back (target (path));

                for (const fs::path & file : files)
                {
                    if (refused.contains (file)) continue;

                    const std::string destination = target (file);

                    if (!companions.contains (file.lexically_normal ()))
                    {
                        if (const std::string why = find_place_problem (file, destination); !why.empty ())
                        {
                            plan.problems.push_back (platform::to_utf8 (file.filename ()) + ": " + why);
                            continue;
                        }
                    }

                    add (file, destination, {});
                }
            }
        };

    }

    std::string parent_of (const std::string & path)
    {
        const std::size_t slash = path.find_last_of ('/');
        return slash == std::string::npos ? "" : path.substr (0, slash);
    }

    std::string file_of (const std::string & path) { return path.substr (path.find_last_of ('/') + 1); }

    std::string make_script_text (const std::string & name)
    {
        // The name of the table: the letters and numbers of the file, starting with a capital.
        std::string table;

        for (const char each : name) if (std::isalnum (static_cast< unsigned char >(each)) || each == '_') table += each;

        if (table.empty () || std::isdigit (static_cast< unsigned char >(table.front ()))) table = "Script" + table;

        table.front () = char(std::toupper (static_cast< unsigned char >(table.front ())));

        return "-- " + name + ". Help: in the editor, Help > Script help.\r\n"
               "\r\n"
               "local " + table + " = script ()\r\n"
               "\r\n"
               + table + ".speed = 1                  -- a field: it is in the inspector\r\n"
               "\r\n"
               "function " + table + ":on_create ()     -- once, when the game starts\r\n"
               "end\r\n"
               "\r\n"
               "function " + table + ":on_update (dt)   -- every frame; dt is the seconds since the last one\r\n"
               "    self.transform:turn (vec3 (0, 1, 0), 45 * self.speed * dt)\r\n"
               "end\r\n"
               "\r\n"
               "-- function " + table + ":on_trigger_enter (other)   -- also on_collision, on_click...\r\n"
               "-- end\r\n"
               "\r\n"
               "-- function " + table + ":on_reload ()   -- saved while playing: ask here again for self:every, self:on...\r\n"
               "-- end\r\n";
    }

    std::string join_path (const std::string & folder, const std::string & name) { return folder.empty () ? name : folder + "/" + name; }

    std::vector< Asset_Entry > list_entries (const std::string & root)
    {
        std::vector< Asset_Entry > entries;
        std::error_code            error;
        const fs::path             folder = platform::from_utf8 (root);

        for (fs::recursive_directory_iterator entry (folder, fs::directory_options::skip_permission_denied, error), end; !error && entry != end; entry.increment (error))
        {
            std::error_code entry_error;
            Asset_Entry     made;

            made.path      = platform::to_utf8 (entry->path ().lexically_relative (folder));
            made.is_folder = entry->is_directory (entry_error);
            made.time      = entry->last_write_time (entry_error);

            if (!made.is_folder)
            {
                made.type = asset_type_of (made.path);
                made.size = entry->file_size (entry_error);
                if (entry_error) made.size = 0;
            }

            entries.push_back (std::move(made));
        }

        std::ranges::sort (entries, {}, &Asset_Entry::path);

        return entries;
    }

    void sort_entries (std::vector< Asset_Entry > & entries, Asset_Sort sort, bool backwards)
    {
        const auto before = [sort] (const Asset_Entry & a, const Asset_Entry & b)
        {
            if (sort == Asset_Sort::type && a.type != b.type) return a.type < b.type;
            if (sort == Asset_Sort::date && a.time != b.time) return a.time > b.time;
            if (sort == Asset_Sort::size && a.size != b.size) return a.size > b.size;

            const std::string first = lower (file_of (a.path)), second = lower (file_of (b.path));

            return std::tie (first, a.path) < std::tie (second, b.path);
        };

        std::ranges::sort (entries, [&] (const Asset_Entry & a, const Asset_Entry & b)
        {
            if (a.is_folder != b.is_folder) return a.is_folder;

            return backwards ? before (b, a) : before (a, b);
        });
    }

    std::string find_name_problem (std::string_view name)
    {
        if (name.empty ()) return "Write a name";

        for (const char c : name)
        {
            if (std::uint8_t(c) < 32 || std::string_view("/\\:*?\"<>|").find (c) != std::string_view::npos) return "A name cannot have / \\ : * ? \" < > |";
        }

        if (name.back () == '.' || name.back () == ' ') return "A name cannot end in a dot or a space";
        if (name.front () == ' ')                       return "A name cannot start with a space";

        // Devices of Windows, with any extension.

        std::string base = lower (std::string(name.substr (0, name.find ('.'))));
        while (!base.empty () && base.back () == ' ') base.pop_back ();

        const bool is_port = base.size () == 4 && (base.starts_with ("com") || base.starts_with ("lpt")) && base[3] >= '1' && base[3] <= '9';

        if (base == "con" || base == "prn" || base == "aux" || base == "nul" || is_port) return "Windows keeps that name for itself";

        return {};
    }

    std::string find_free_path (const std::string & root, const std::string & path, const std::set< std::string > & taken)
    {
        std::error_code error;

        const auto is_free = [&] (const std::string & candidate) { return !taken.contains (lower (candidate)) && !fs::exists (platform::from_utf8 (root + candidate), error); };

        if (is_free (path)) return path;

        const std::string folder = parent_of (path);
        std::string       name   = file_of (path), extension;

        // A folder has no extension, whatever dots it has.
        const std::size_t dot = name.find_last_of ('.');

        if (dot != std::string::npos && dot > 0 && !fs::is_directory (platform::from_utf8 (root + path), error))
        {
            extension = name.substr (dot);
            name.erase (dot);
        }

        // "wood 2" goes on with "wood 3".
        const std::size_t space = name.find_last_of (' ');

        if (space != std::string::npos && space > 0 && space + 1 < name.size () && name.find_first_not_of ("0123456789", space + 1) == std::string::npos) name.erase (space);

        for (int i = 2;; ++i)
        {
            const std::string candidate = join_path (folder, name + " " + std::to_string (i) + extension);

            if (is_free (candidate)) return candidate;
        }
    }

    std::vector< std::string > find_companions (const fs::path & file)
    {
        std::vector< std::string > companions;

        if (lower (platform::to_utf8 (file.extension ())) != ".gltf") return companions;

        const Json json = Json::parse (read_all (file), nullptr, false);

        for (const char * const list : { "buffers", "images" })
        {
            if (!json.is_object () || !json.contains (list) || !json[list].is_array ()) continue;

            for (const Json & item : json[list])
            {
                if (!item.is_object () || !item.contains ("uri") || !item["uri"].is_string ()) continue;

                const std::string uri = item["uri"].get< std::string >();

                if (uri.empty () || uri.starts_with ("data:")) continue;

                const std::string name = decode_uri (uri);
                const fs::path    path = platform::from_utf8 (name).lexically_normal ();

                if (path.has_root_path () || name.find (':') != std::string::npos || path.empty () || *path.begin () == "..")
                {
                    throw std::runtime_error ("it names a file outside its folder: " + name);
                }

                const std::string clean = platform::to_utf8 (path);

                if (std::ranges::find (companions, clean) == companions.end ()) companions.push_back (clean);
            }
        }

        return companions;
    }

    bool Copy_Plan::has_conflicts () const { return std::ranges::any_of (items, &Item::exists); }

    Copy_Plan plan_copy (const std::string & root, const std::vector< fs::path > & from, const std::string & folder)
    {
        Planner planner { root, {}, {} };

        // What goes with a .gltf of the same go is not copied again on its own.

        std::set< fs::path > companions;

        for (const fs::path & file : from)
        {
            try
            {
                for (const std::string & companion : find_companions (file)) companions.insert ((file.parent_path () / platform::from_utf8 (companion)).lexically_normal ());
            }
            catch (const std::exception & ) {}                  // said when its turn comes
        }

        for (const fs::path & path : from)
        {
            std::error_code error;

            if (companions.contains (path.lexically_normal ())) continue;

            const std::string name      = platform::to_utf8 (path.filename ());
            const fs::path    there     = platform::from_utf8 (root + join_path (folder, name));
            const bool        is_itself = is_same_file (path, there);       // copied where it is: a duplicate

            if (fs::is_directory (path, error))
            {
                // A folder that would be copied inside itself has no end.

                bool is_inside = false;

                for (fs::path above = platform::from_utf8 (root + folder);; above = above.parent_path ())
                {
                    if (is_same_file (path, above)) is_inside = true;
                    if (is_inside || above == above.parent_path ()) break;
                }

                if (is_inside) planner.plan.problems.push_back (name + ": a folder cannot be copied inside itself");
                else           planner.add_folder (path, folder, is_itself);
            }
            else if (fs::is_regular_file (path, error))
            {
                // The .gltf of a group is already in its folder.
                planner.add_file (path, folder, is_itself);
            }
            else planner.plan.problems.push_back (name + ": it is not there");
        }

        return std::move(planner.plan);
    }

    std::vector< std::string > run_copy (const std::string & root, const Copy_Plan & plan, On_Conflict answer,
                                         const std::function< bool (const fs::path &) > & recycle)
    {
        const auto place = [&root] (const std::string & path) { return platform::from_utf8 (root + path); };

        std::vector< std::string > made;
        std::error_code            error;
        std::set< std::string >    taken;

        for (const Copy_Plan::Item & item : plan.items) taken.insert (lower (item.to));

        // A group with one that exists takes another folder whole, or is left whole.

        std::map< std::string, std::string > groups;            // the folder it had to the one it takes
        std::set< std::string >              left;

        for (const Copy_Plan::Item & item : plan.items)
        {
            if (item.group.empty () || !item.exists || groups.contains (item.group)) continue;

            if (answer == On_Conflict::keep_both)
            {
                groups[item.group] = find_free_path (root, item.group, taken);
                taken.insert (lower (groups[item.group]));
            }
            else if (answer != On_Conflict::replace) left.insert (item.group);
        }

        for (const std::string & folder : plan.folders) fs::create_directories (place (folder), error);

        for (const Copy_Plan::Item & item : plan.items)
        {
            if (left.contains (item.group)) continue;

            std::string to = item.to;

            if (const auto group = groups.find (item.group); group != groups.end ()) to = group->second + to.substr (item.group.size ());
            else if (item.exists)
            {
                if (answer == On_Conflict::keep_both) { to = find_free_path (root, to, taken); taken.insert (lower (to)); }
                else if (answer == On_Conflict::replace)
                {
                    // Never the file that is being copied.
                    if (is_same_file (item.from, place (to)) || fs::is_directory (place (to), error) || !recycle (place (to))) continue;
                }
                else continue;
            }

            fs::create_directories (place (to).parent_path (), error);

            std::error_code copy_error;

            if (fs::copy_file (item.from, place (to), fs::copy_options::none, copy_error)) made.push_back (to);
            else log_warning ("Assets: %s could not be copied", to.c_str ());
        }

        return made;
    }

    void Folder_History::visit (const std::string & folder)
    {
        if (folder == current ()) return;

        visited.resize (place + 1);
        visited.push_back (folder);
        ++place;
    }

    const std::string & Folder_History::go_back ()
    {
        if (can_go_back ()) --place;
        return current ();
    }

    const std::string & Folder_History::go_forward ()
    {
        if (can_go_forward ()) ++place;
        return current ();
    }

    void Folder_History::follow (const std::string & from, const std::string & to)
    {
        for (std::string & folder : visited) folder = follow_move (folder, from, to);
    }

    void Folder_History::keep (const std::function< bool (const std::string &) > & exists)
    {
        std::vector< std::string > kept;
        std::size_t                at = 0;

        for (std::size_t i = 0; i < visited.size (); ++i)
        {
            const bool is_there = visited[i].empty () || exists (visited[i]);

            // The same one twice in a row would be a step that does nothing.
            if (is_there && (kept.empty () || kept.back () != visited[i])) kept.push_back (visited[i]);

            if (i == place) at = kept.empty () ? 0 : kept.size () - 1;
        }

        if (kept.empty ()) kept.push_back ("");

        visited = std::move(kept);
        place   = at;
    }

}
