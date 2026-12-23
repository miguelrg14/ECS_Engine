// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "Material_Preview.hpp"
#include "ecs/Entity.hpp"

#include <string>
#include <vector>

namespace engine
{

    class Thumbnails;

    /// The window of one material of the library: its preview, its values in cards and who uses it.
    class Material_View
    {
        /// What the small window that asks for a name is for.
        enum class Naming { none, create, rename };

        Editor_Services & services;
        Workspace       & workspace;
        Thumbnails      & thumbnails;
        Material_Preview  preview;

        std::string shown;                                  // the material of the window

        std::vector< std::string > files;                   // that use it
        std::string                files_of;
        double                     files_until = 0.0;       // read again then

        Naming naming      = Naming::none;
        bool   opens_name  = false;
        char   new_name[64] {};

        std::vector< std::string > removing;                // the materials of the dialog that deletes
        std::vector< std::string > removing_users;          // files that have them
        std::string                replacement;
        bool                       opens_removal = false;

    public:

        Material_View (Editor_Services & given_services, Workspace & given_workspace, Thumbnails & given_thumbnails)
        :
            services  (given_services  ),
            workspace (given_workspace ),
            thumbnails(given_thumbnails)
        {
        }

        void draw (bool & open);

        /// Opens the window with that material.
        void show (const std::string & name);

        const std::string & get_shown () const { return shown; }

        void duplicate   ();
        void ask_removal (std::vector< std::string > names);

        /// Also with the window closed: the asset browser asks to delete too.
        void draw_dialogs ();

    private:

        void draw_header  (const std::vector< std::string > & names, bool editing);
        void draw_preview (Material & material, float width, float height);
        void draw_values  (Material & material);
        void draw_users   (const Material & material);

        void ask_name            (Naming purpose);
        void draw_name_dialog    ();
        void draw_removal_dialog ();

        /// The one of the selected object, or empty.
        std::string find_selected_material () const;
    };

}
