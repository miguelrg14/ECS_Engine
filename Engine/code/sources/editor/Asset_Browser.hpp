// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "editor/Asset_Files.hpp"
#include "editor/Asset_List.hpp"
#include "editor/Editor.hpp"
#include "editor/Workspace.hpp"

#include <map>
#include <optional>
#include <string>
#include <utility>
#include <unordered_set>
#include <vector>

#include <imgui.h>

namespace engine
{

    /// The explorer of the assets folder and the materials, with images.
    ///
    /// Folders are opened with a double click and there is a way back. What is chosen can be cut, copied,
    /// pasted, renamed and deleted, and files of Windows can be added or dropped. A right click shows what
    /// can be done, on a file, on a folder or on the empty space. Files are dragged to a field of the
    /// inspector, to the hierarchy or to the scene. A double click opens a scene, plays a sound, or places
    /// a prefab or a model. It is in two files: this class draws the window in Asset_Browser.cpp, and what
    /// the menus and dialogs do is in Asset_Browser_Menus.cpp.
    class Asset_Browser
    {
        /// Something that can be chosen: a file, a folder or a material.
        struct Item
        {
            std::string path;
            Asset_Type  type      = Asset_Type::other;
            bool        is_folder = false;

            bool operator == (const Item & other) const = default;

            bool is_material () const { return !is_folder && type == Asset_Type::material; }
        };

        /// What the small window that asks for a name is for.
        struct Name_Question
        {
            enum class Purpose { new_folder, new_scene, new_material, new_script, rename };

            Purpose     purpose = Purpose::new_folder;
            std::string folder;                             // where it is made
            Item        target;                             // the one that is renamed, or the material that is copied
        };

        /// What is going to be deleted.
        struct Removal
        {
            std::vector< Item >        items;
            std::vector< std::string > users;
            std::vector< std::string > only_its;            // files next to a .gltf that only it names
            std::vector< std::string > refused;
            std::size_t                files     = 0;
            bool                       with_its  = true;
        };

        /// A copy or a move that waits because something has to be said first.
        struct Transfer
        {
            std::optional< Copy_Plan > copy;                // or else these moves
            Editor::Moves              moves;
            std::vector< std::string > conflicts;           // names that are already there
            std::vector< std::string > problems;            // what is left out, and why
            std::vector< std::string > sources;             // files of Windows, for the notices
        };

        /// Where a folder was drawn, for what is dropped from Windows.
        struct Folder_Place { ImVec2 from, to; std::string path; };

        Editor_Services & services;
        Workspace       & workspace;
        Thumbnails      & thumbnails;

        std::vector< Asset_Entry > entries;                 // every folder and file, sorted by path
        std::unordered_set< std::uint64_t > known;          // to tell what is new
        std::vector< std::string > material_list;
        double                     next_scan = 0.0;

        Folder_History              history;
        std::optional< Asset_Type > shown;                  // only this type, in a flat list
        bool                        everything = false;     // every file, in a flat list
        std::optional< Asset >      selected;               // the one in the inspector
        unsigned                    selections = 0;         // of entities, when the asset was selected
        std::vector< Item >         chosen;
        std::optional< Item >       anchor;                 // where Shift+click starts
        std::vector< Item >         visible;                // the cells, in the order they are drawn
        std::vector< Item >         clipboard;
        bool                        clipboard_cuts = false;
        float                       cell       = 5.6f;      // size of the images, in heights of the text
        char                        filter  [64] {};
        char                        new_name[64] {};

        std::optional< Name_Question > question;
        std::optional< Removal       > removal;
        std::optional< Transfer      > transfer;
        std::optional< std::pair< std::vector< std::string >, std::string > > dropped;   // files and folder
        bool                           wants_files = false;
        const char                   * next_popup  = nullptr;   // it is opened outside the menu that asks for it

        std::vector< Folder_Place > places;
        int                         drawn_frame = -10;
        bool                        focused     = false;

        std::vector< std::string > users;                   // of the one in the inspector
        std::string                users_of;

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

        /// What a double click does: open, play or place.
        void activate (const Asset & asset);

        // For the actions of the editor.

        /// What the last frame said: the keys that copy and delete are for the files.
        bool is_focused () const;
        bool has_chosen () const { return !chosen.empty (); }
        bool can_paste  () const { return !clipboard.empty (); }

        void cut              ();
        void copy             ();
        void paste            ();
        void duplicate        ();
        void remove           ();
        void choose_all       ();
        void new_folder       ();
        void new_scene        ();
        void new_script       ();
        void new_material     ();
        void add_files        ();
        void go_back          ();
        void go_forward       ();
        void go_up            ();
        void toggle_favourite ();
        void show_in_windows  ();
        void refresh          ();

        /// Files of Windows dropped on a point of the desktop: to the folder under it, or to the open one.
        void drop_files (std::vector< std::string > files, const glm::vec2 & point);

    private:

        const std::string & folder () const { return history.current (); }

        void scan      ();
        void scan_soon () { next_scan = 0.0; }

        /// Opens a folder, as when it is double clicked.
        void go (const std::string & path);
        void folder_changed ();

        bool is_flat    () const { return shown || everything || filter[0]; }
        bool is_chosen  (const Item & item) const;
        bool can_change () const;                           // nothing is moved or deleted while playing
        std::string get_root () const;

        std::vector< Asset_Entry > gather_cells () const;

        // The window (Asset_Browser.cpp).

        std::ptrdiff_t files_of_type (Asset_Type type) const;
        void show_type    (std::optional< Asset_Type > type);      // in a flat list; without one, every file
        void draw_types   ();
        void draw_folders ();
        void draw_left    ();
        void draw_bar     ();
        void draw_path    (float width);
        void draw_grid    ();
        void draw_cell    (const Asset_Entry & entry, float size);
        void draw_picture (const Asset & asset, const ImVec2 & corner, float size);
        void handle_keys  ();
        void click        (const Item & item);
        void remember_place (const std::string & path);
        void drop_on_folder (const std::string & target);

        // Menus, dialogs and what they do (Asset_Browser_Menus.cpp).

        void draw_folder_menu (std::string path, bool of_space = false);         // on the empty space of the open folder
        void draw_item_menu   (const Item & item);
        void draw_chosen_menu ();
        void draw_sort_menu   ();
        void draw_add_menu    ();
        void draw_popups      ();
        void draw_name_popup  ();
        void draw_removal     ();
        void draw_transfer    ();

        std::string find_answer_problem () const;
        void        answer_name ();
        void        ask_name    (Name_Question::Purpose purpose, const std::string & where, const Item & target = {});

        void start_transfer  (const std::vector< Item > & items, const std::string & target, bool moves);
        void start_adding    (std::vector< std::string > files, const std::string & target);
        void finish_transfer (On_Conflict answer);
        void follow          (const Editor::Moves & done);
        void start_removal   (std::vector< Item > items);
        void finish_removal  ();

        std::vector< Item > without_nested (const std::vector< Item > & items) const;

        std::vector< std::string > & favourites ();
        bool is_favourite (const std::string & path);
        void flip_favourite (const std::string & path);
        void set_sort (const std::string & sort, bool backwards);
    };

}
