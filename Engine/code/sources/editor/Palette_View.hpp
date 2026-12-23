// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "Fuzzy_Search.hpp"
#include "ecs/Registry.hpp"
#include "editor/Asset_List.hpp"
#include "editor/Workspace.hpp"

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace engine
{

    /// A field that searches in everything: what can be done, what is in the scene and in the assets.
    /// It is moved through with the keyboard.
    class Palette_View
    {
    public:

        enum class Kind { everything, commands, objects, assets, count };

    private:

        enum class Source { action, component, script, object, asset };

        struct Entry
        {
            Source      source;
            std::string name;
            std::string detail;                     // the group, or the path
            std::string id;                         // of the action
            Icon        icon;
            Tint        tint;
            std::size_t type   = 0;                 // of the component or the script
            Entity      entity = null_entity;
            Asset       asset;
        };

        struct Result
        {
            std::size_t entry;
            Match       match;
        };

        static constexpr std::size_t most_results = 100;

        Editor_Services & services;
        Workspace       & workspace;

        std::vector< Entry >  entries;              // gathered when it opens
        std::vector< Result > results;
        std::function< void () > chosen;            // what is not an action, for the next frame

        char        query[96] {};
        std::string searched;                       // the query of the results
        Kind        kind        = Kind::everything;
        std::size_t selected    = 0;
        bool        wants_open  = false;
        bool        takes_focus = false;
        bool        scrolls     = false;            // to show the selected row

    public:

        Palette_View (Editor_Services & given_services, Workspace & given_workspace) : services (given_services), workspace (given_workspace) {}

        /// Only marks it: draw opens the popup.
        void open () { wants_open = true; }

        void draw ();

        /// At the point of the frame where the actions run.
        void run_chosen ();

    private:

        void gather  ();
        void search  ();
        bool choose  (const Entry & entry);          // false if it cannot be done now

        void draw_field  ();
        void draw_tabs   ();
        void draw_list   ();
        void draw_row    (std::size_t index, float height);
        void draw_footer ();

        static std::string get_recent_key (const Entry & entry);
    };

}
