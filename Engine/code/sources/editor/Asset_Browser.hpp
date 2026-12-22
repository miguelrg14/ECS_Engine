// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "editor/Asset_List.hpp"

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <imgui.h>

namespace engine
{

    class Audio;
    class Editor;
    class Resource_Manager;
    class Thumbnails;

    /// The files of the assets folder and the materials, as images.
    ///
    /// They are dragged to a field of the inspector or to the scene. A double click opens a scene,
    /// plays a sound, or places a prefab or a model in front of the camera.
    class Asset_Browser
    {
        Resource_Manager & resources;
        Audio            & audio;
        Editor           & editor;

        std::unique_ptr< Thumbnails > thumbnails;           // created the first time they are needed
        std::vector< Asset >          files;
        double                        next_scan = 0.0;

        std::optional< Asset_Type > shown;                  // empty: every type
        std::optional< Asset >      selected;
        char                        filter  [64] {};
        char                        new_name[64] {};
        std::string                 scene_to_open;          // waiting for an answer

    public:

        Asset_Browser (Resource_Manager & resources, Audio & audio, Editor & editor);
       ~Asset_Browser ();

        void draw ();

    private:

        void draw_types   (const std::vector< Asset > & assets);
        void draw_grid    (const std::vector< Asset > & assets);
        void draw_cell    (const Asset & asset, float size);
        void draw_picture (const Asset & asset, const ImVec2 & corner, float size);
        void draw_details ();
        void draw_popups  ();
        void activate     (const Asset & asset);
    };

}
