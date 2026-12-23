// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "editor/Asset_List.hpp"
#include "editor/Workspace.hpp"

#include <optional>
#include <string>
#include <vector>

#include <imgui.h>

namespace engine
{

    /// The files of the assets folder and the materials, as images.
    ///
    /// They are dragged to a field of the inspector, to the hierarchy or to the scene. A click shows them
    /// in the inspector. A double click opens a scene, plays a sound, or places a prefab or a model.
    class Asset_Browser
    {
        Editor_Services & services;
        Workspace       & workspace;
        Thumbnails      & thumbnails;

        std::vector< Asset > files;
        double               next_scan = 0.0;

        std::optional< Asset_Type > shown;                  // empty: every type
        std::optional< Asset >      selected;
        unsigned                    selections = 0;         // of entities, when the asset was selected
        float                       cell       = 5.6f;      // size of the images, in heights of the text
        char                        filter  [64] {};
        char                        new_name[64] {};

    public:

        Asset_Browser (Editor_Services & given_services, Workspace & given_workspace, Thumbnails & given_thumbnails)
        :
            services  (given_services  ),
            workspace (given_workspace ),
            thumbnails(given_thumbnails)
        {
        }

        void draw (bool & open);

        /// False again as soon as an entity is selected.
        bool has_selected () const;

        void select       (const Asset & asset);

        /// The selected one, for the inspector.
        void draw_details ();

    private:

        std::vector< Asset > gather_assets ();

        void draw_types   (const std::vector< Asset > & assets);
        void draw_bar     ();
        void draw_grid    (const std::vector< Asset > & assets);
        void draw_cell    (const Asset & asset, float size);
        void draw_picture (const Asset & asset, const ImVec2 & corner, float size);
        void draw_context (const Asset & asset);
        void activate     (const Asset & asset);
    };

}
