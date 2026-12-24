// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "editor/Actions.hpp"
#include "editor/Theme.hpp"
#include "editor/Workspace.hpp"

#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <vector>

#include <glm/vec3.hpp>

namespace engine
{

    class Theme_Library;

    /// The window where the editor is made to the taste of the user: how it looks, a theme of one's
    /// own, the keys and the places of the windows. The pages are at the left.
    class Preferences_View
    {
    public:

        enum class Page { appearance, theme, keys, layouts, code, count };

    private:

        Editor_Services & services;
        Workspace       & workspace;
        Theme_Library   & themes;

        Page  page        = Page::appearance;
        bool  is_open     = false;
        bool  wants_focus = false;
        char  query[64] {};                                 // of the search, over every page

        float size_shown  = 100.f;                          // of the slider, applied when it is released

        // The theme that is being made.

        std::optional< Theme > draft;
        std::string based_on;                               // the theme in use when the draft was started
        std::string original;                               // the own theme that saving replaces, or empty
        bool        is_dirty      = false;
        bool        is_previewed  = false;                  // the editor has its colours
        bool        is_toned_down = false;                  // it could not be read, and what is shown is fixed
        bool        makes_light   = false;
        glm::vec3   seed { 0.61f, 0.48f, 1.f };
        char        theme_name[64] {};

        // A new key.

        std::string capturing;                              // the id of the action
        Keys        asked_keys = 0;                         // they are of another one: waiting for an answer
        std::string refused;                                // why the last ones could not be used

        char layout_name[48] {};

        std::mt19937 random { std::random_device {} () };

    public:

        Preferences_View (Editor_Services & given_services, Workspace & given_workspace, Theme_Library & given_themes)
        :
            services (given_services), workspace (given_workspace), themes (given_themes)
        {
        }

        void open (Page wanted = Page::appearance);
        void draw ();

    private:

        void draw_header     ();
        void draw_sidebar    ();
        void draw_appearance ();
        void draw_theme      ();
        void draw_keys       ();
        void draw_layouts    ();
        void draw_code       ();
        void draw_search     ();
        void draw_capture    ();

        void draw_theme_cards (std::string_view filter);
        void draw_shape       (std::string_view filter);
        void draw_key_rows    (std::string_view filter);
        void draw_own_layouts (std::string_view filter);
        void draw_code_editor (std::string_view filter);

        void start_draft   ();
        void change_draft  (const Theme & theme);
        void inspire       (bool from_seed);
        void show_preview  ();
        void stop_preview  ();

        /// The colours of the gradient, from two to eight. True when they change.
        bool draw_stops (std::vector< glm::vec3 > & stops);

        void save_draft    ();
        void delete_draft  ();
        void export_draft  ();
        void import_theme  ();
    };

}
