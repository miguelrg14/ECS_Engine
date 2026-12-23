// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "core/Input_Map.hpp"
#include "editor/Workspace.hpp"

#include <string>
#include <vector>

namespace engine
{

    /// The settings of the game: its name, the scene it starts with, its window, and what the
    /// keys do. They are written to project.json as soon as they change.
    class Project_View
    {
        using Bindings = std::vector< Binding >;

        Editor_Services & services;
        Workspace       & workspace;

        std::string saved;                              // what the file has
        std::string failed;                             // the last text that could not be written

        // Waiting for a key, for one of the lists of an action.

        std::string              listening;             // name of the action, or empty
        Bindings Input_Action::* listening_list = nullptr;

    public:

        Project_View (Editor_Services & given_services, Workspace & given_workspace);

        void draw (bool & open);

    private:

        void draw_game     ();
        void draw_window   ();
        void draw_controls ();
        void draw_layers   ();
        void draw_bindings (Input_Action & action, const char * label, Bindings Input_Action::* list);
        void draw_listener ();

        void save_changes  ();
    };

}
