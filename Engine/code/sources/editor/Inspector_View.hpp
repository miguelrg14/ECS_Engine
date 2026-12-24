// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "ecs/Registry.hpp"
#include "editor/Workspace.hpp"
#include "scene/Type_Registry.hpp"

#include <functional>
#include <string>
#include <vector>

namespace engine
{

    class Ui_Archive;

    struct Material;

    /// What is selected, with all its values: an entity with its components and scripts, or an asset.
    ///
    /// Any registered type can be edited, because its `reflect` function says which fields it has. The
    /// ones that need something more (a slider with limits, a button) have an editor of their own.
    class Inspector_View
    {
        Editor_Services & services;
        Asset_Browser   & assets;
        Thumbnails      & thumbnails;

        std::vector< Entity > others;               // the rest of what is selected: they change with it
        char filter[64] {};                         // of the menu that adds components
        std::vector< std::string > script_files;    // of the same menu: read when it opens

        std::function< void (const std::string & file, int line) > open_code;

    public:

        Inspector_View (Editor_Services & given_services, Asset_Browser & given_assets, Thumbnails & given_thumbnails,
                        std::function< void (const std::string &, int) > given_open_code)
        :
            services  (given_services  ),
            assets    (given_assets    ),
            thumbnails(given_thumbnails),
            open_code (std::move(given_open_code))
        {
        }

        void draw (bool & open);

    private:

        void draw_entity       (Entity entity);
        void draw_header       (Entity entity);
        void draw_prefab       (Entity entity);
        void draw_components   (Entity entity);
        void draw_scripts      (Entity entity);
        void draw_add_menu     (Entity entity);

        /// False if the type has no editor of its own.
        bool draw_ui_editor  (Entity entity, const std::string & type);
        bool draw_own_editor   (Entity entity, const std::string & type);
    };

    /// To everything that is selected. What the menu of the inspector and the command palette do.
    void add_component (Editor_Services & services, const Type_Registry::Component_Type & type);
    void add_script    (Editor_Services & services, const Type_Registry::Script_Type    & type);

    /// The script of a file, to those objects.
    void add_script_file (Editor_Services & services, const std::string & file, const std::vector< Entity > & entities);

    /// The values of a material. It is shared by everything that uses it.
    void draw_material (Editor_Services & services, Thumbnails & thumbnails, Material & material);

    /// Its parts, which the window of the material puts in cards.
    void draw_material_colour  (Ui_Archive & archive, Material & material);
    void draw_material_relief  (Ui_Archive & archive, Material & material);
    void draw_material_surface (Ui_Archive & archive, Material & material);
    void draw_material_light   (Ui_Archive & archive, Material & material);

}
