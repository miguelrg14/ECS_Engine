// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "editor/Preferences.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <stdexcept>

namespace engine
{

    namespace
    {

        /// Leaves the value as it is if the file does not have it or has something else there.
        template< typename T >
        void read (const nlohmann::json & file, const char * name, T & value)
        {
            try
            {
                if (file.contains (name)) value = file.at (name).get< T >();
            }
            catch (const nlohmann::json::exception & ) {}
        }

    }

    std::string Preferences::to_text () const
    {
        const nlohmann::json file
        {
            { "look",            look            },
            { "theme",           theme           },
            { "scale",           scale           },
            { "corners",         corners         },
            { "spacing",         spacing         },
            { "less_motion",     less_motion     },
            { "code_editor",     code_editor     },
            { "saw_first_steps", saw_first_steps },
            { "first_steps",     first_steps     },
            { "recent_projects", recent_projects },
            { "recent_choices",  recent_choices  },
            { "favourite_folders",    favourite_folders    },
            { "asset_sort",           asset_sort           },
            { "asset_sort_backwards", asset_sort_backwards },
            { "asset_column",         asset_column         },
        };

        return file.dump (4, ' ', false, nlohmann::json::error_handler_t::replace);
    }

    Preferences Preferences::from_text (const std::string & text)
    {
        const nlohmann::json file = nlohmann::json::parse (text);

        if (!file.is_object ()) throw std::runtime_error ("The preferences are not an object");

        Preferences preferences;

        read (file, "theme",           preferences.theme);
        read (file, "scale",           preferences.scale);
        read (file, "corners",         preferences.corners);
        read (file, "spacing",         preferences.spacing);
        read (file, "less_motion",     preferences.less_motion);
        read (file, "code_editor",     preferences.code_editor);
        read (file, "saw_first_steps", preferences.saw_first_steps);
        read (file, "first_steps",     preferences.first_steps);
        read (file, "recent_projects", preferences.recent_projects);
        read (file, "recent_choices",  preferences.recent_choices);
        read (file, "favourite_folders",    preferences.favourite_folders);
        read (file, "asset_sort",           preferences.asset_sort);
        read (file, "asset_sort_backwards", preferences.asset_sort_backwards);
        read (file, "asset_column",         preferences.asset_column);

        // Every file of before says "Genesis", which was there without anybody choosing it.
        if (!file.contains ("look") && preferences.theme == "Genesis") preferences.theme = "Reef";

        if (preferences.asset_column != "types") preferences.asset_column = "folders";

        preferences.scale   = std::clamp (preferences.scale,   0.7f, 2.f);
        preferences.corners = std::clamp (preferences.corners, 0.f,  1.6f);
        preferences.spacing = std::clamp (preferences.spacing, 0.7f, 1.4f);

        if (preferences.recent_projects.size () > most_projects) preferences.recent_projects.resize (most_projects);
        if (preferences.recent_choices .size () > most_choices ) preferences.recent_choices .resize (most_choices);

        return preferences;
    }

    void put_first (std::vector< std::string > & list, const std::string & text, std::size_t most)
    {
        std::erase (list, text);
        list.insert (list.begin (), text);

        if (list.size () > most) list.resize (most);
    }

}
