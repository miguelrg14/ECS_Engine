// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

// The part of Workspace that says what the editor can be asked to do, and with which keys.

#include "editor/Workspace.hpp"

#include "Asset_Browser.hpp"
#include "Curve_Editor.hpp"
#include "Hierarchy_View.hpp"
#include "First_Steps_View.hpp"
#include "Script_Help_View.hpp"
#include "Material_View.hpp"
#include "Notices.hpp"
#include "Palette_View.hpp"
#include "Theme_Library.hpp"
#include "Widgets.hpp"
#include "components/Mesh_Renderer.hpp"
#include "core/Kernel.hpp"
#include "ecs/Registry.hpp"
#include "editor/Actions.hpp"
#include "editor/Editor.hpp"
#include "resources/Resource_Manager.hpp"
#include "scene/Scene.hpp"
#include "systems/Debug_UI_System.hpp"
#include "systems/Render_System.hpp"

#include <imgui_internal.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <iterator>
#include <utility>
#include <vector>

namespace engine
{

    namespace
    {

        /// "Play in the whole window" is "play_in_the_whole_window".
        std::string to_id (std::string name)
        {
            for (char & letter : name) letter = letter == ' ' ? '_' : char(std::tolower (std::uint8_t(letter)));

            return name;
        }

        /// A key that is down, not counting the modifiers, the mouse and the gamepad.
        bool is_any_key_down ()
        {
            for (int key = ImGuiKey_NamedKey_BEGIN; key < ImGuiKey_GamepadStart; ++key)
            {
                if (key >= ImGuiKey_LeftCtrl && key <= ImGuiKey_RightSuper) continue;

                if (ImGui::IsKeyDown (ImGuiKey(key))) return true;
            }

            return false;
        }

    }

    void Workspace::add_actions ()
    {
        Editor & editor = services.editor;
        Gizmo  & gizmo  = editor.get_gizmo ();

        const auto add = [this] (const char * id, const char * group, std::string name, Icon icon, Tint tint, const char * keys,
                                 std::function< void () > run, std::function< bool () > can_run = {}, std::function< bool () > is_on = {})
        {
            Action action;

            action.id           = id;
            action.name         = std::move(name);
            action.group        = group;
            action.icon         = icon;
            action.tint         = tint;
            action.default_keys = keys;
            action.repeats      = action.id == "edit.undo" || action.id == "edit.redo";
            action.in_values    = action.repeats;
            action.always       = action.id == "view.full" || action.id == "game.play" || action.id == "game.pause";
            action.run          = std::move(run);
            action.can_run      = std::move(can_run);
            action.is_on        = std::move(is_on);

            services.actions.add (std::move(action));
        };

        const auto editing = [&editor]       { return editor.get_mode () == Editor::Mode::editing; };
        const auto paused  = [&editor]       { return editor.get_mode () == Editor::Mode::paused; };
        const auto some    = [this]          { return services.registry.valid (services.debug_ui.get_selected ()); };

        // With the file explorer focused, the keys that copy and delete are for the files.
        const auto in_assets    = [this] { return asset_browser->is_focused (); };
        const auto in_files     = [this] { return asset_browser->is_focused () && asset_browser->has_chosen (); };
        const auto can_remove   = [this, some] { return asset_browser->is_focused () ? asset_browser->has_chosen () : some (); };

        // Game.

        add ("view.full", "Game", "Show or hide the tools", Icon::expand, Tint::green, "F1", [this, editing]
        {
            services.debug_ui.set_visible (!services.debug_ui.is_visible () || editing ());
        });
        add ("game.play",      "Game", "Play or stop",             Icon::play,   Tint::green,  "F2", [&editor] { editor.toggle_play  (); });
        add ("game.pause",     "Game", "Pause or continue",        Icon::pause,  Tint::yellow, "F3", [&editor] { editor.toggle_pause (); }, [editing] { return !editing (); });
        add ("game.step",      "Game", "One frame",                Icon::step,   Tint::yellow, "",   [this]    { services.kernel.step_simulation (); }, paused);
        add ("game.play_full", "Game", "Play in the whole window", Icon::expand, Tint::teal,   "",   [this]    { play_full (); });

        // Edit.

        add ("edit.undo",       "Edit", "Undo",                 Icon::undo,   Tint::orange, "Ctrl+Z", [&editor] { editor.undo (); },            [&editor] { return editor.can_undo (); });
        add ("edit.redo",       "Edit", "Redo",                 Icon::redo,   Tint::orange, "Ctrl+Y", [&editor] { editor.redo (); },            [&editor] { return editor.can_redo (); });
        add ("edit.cut",        "Edit", "Cut files",            Icon::pencil, Tint::orange, "Ctrl+X", [this]    { asset_browser->cut   (); },     in_files);
        add ("edit.copy",       "Edit", "Copy files",           Icon::copy,   Tint::teal,   "Ctrl+C", [this]    { asset_browser->copy  (); },     in_files);
        add ("edit.paste",      "Edit", "Paste files",          Icon::plus,   Tint::green,  "Ctrl+V", [this]    { asset_browser->paste (); },     [this] { return asset_browser->is_focused () && asset_browser->can_paste (); });
        add ("edit.duplicate",  "Edit", "Duplicate",            Icon::copy,   Tint::blue,   "Ctrl+D", [this, &editor, in_assets] { if (in_assets ()) asset_browser->duplicate (); else editor.duplicate (); }, can_remove);
        add ("edit.group",      "Edit", "Group",                Icon::folder, Tint::yellow, "Ctrl+G", [&editor] { editor.group (); },           some);
        add ("edit.focus",      "Edit", "Look at the selected", Icon::target, Tint::yellow, "F",      [&editor] { editor.focus (); },           some);
        add ("edit.new_folder", "Edit", "New folder",           Icon::folder, Tint::yellow, "",       [&editor] { editor.create_folder (); });
        add ("edit.leave_folder", "Edit", "Take out of its folder", Icon::folder, Tint::orange, "",   [&editor] { editor.put_in_folder (editor.get_selected_roots (), null_entity); }, some);
        add ("edit.show_all",   "Edit", "Show and unlock every folder", Icon::eye, Tint::teal, "",    [&editor] { editor.show_all_folders (); });
        add ("edit.select_all", "Edit", "Select all",           Icon::expand, Tint::teal,   "Ctrl+A", [this, &editor, in_assets] { if (in_assets ()) asset_browser->choose_all (); else editor.select_all (); });
        add ("edit.delete",     "Edit", "Delete",               Icon::trash,  Tint::red,    "Del",    [this, &editor, in_assets] { if (in_assets ()) asset_browser->remove (); else editor.remove_selected (); }, can_remove);

        // Materials.

        const auto selected_material = [this]
        {
            const Entity selected = services.debug_ui.get_selected ();

            const Mesh_Renderer * renderer = services.registry.valid (selected) ? services.registry.try_get< Mesh_Renderer >(selected) : nullptr;

            return renderer && renderer->material ? services.resources.name_of (*renderer->material) : std::string{};
        };

        const auto has_shown = [this, editing] { return editing () && is_open (Panel::material) && !material_view->get_shown ().empty (); };

        add ("material.edit",      "Material", "Edit the material of the selected", Icon::material, Tint::pink, "",
             [this, selected_material] { show_material (selected_material ()); }, [selected_material] { return !selected_material ().empty (); });
        add ("material.duplicate", "Material", "Duplicate the material",            Icon::copy,     Tint::blue, "", [this] { material_view->duplicate (); }, has_shown);
        add ("material.delete",    "Material", "Delete the material...",            Icon::trash,    Tint::red,  "", [this] { material_view->ask_removal ({ material_view->get_shown () }); }, has_shown);

        // File explorer. The panel is opened if it is closed.

        const auto explorer = [&] (const char * id, std::string name, Icon icon, Tint tint, void (Asset_Browser::* what) (), std::function< bool () > can_run = {})
        {
            add (id, "Assets", std::move(name), icon, tint, "", [this, what] { focus (Panel::assets); (asset_browser.get ()->*what) (); }, std::move(can_run));
        };

        explorer ("assets.new_folder",      "New folder in the assets",     Icon::folder, Tint::yellow, &Asset_Browser::new_folder,      editing);
        explorer ("assets.new_scene",       "New scene in the assets",      Icon::scene,  Tint::orange, &Asset_Browser::new_scene,       editing);
        explorer ("assets.new_material",    "New material",                 Icon::material, Tint::pink, &Asset_Browser::new_material,    editing);
        explorer ("assets.add_files",       "Add files to the assets...",   Icon::plus,   Tint::green,  &Asset_Browser::add_files,       editing);
        explorer ("assets.back",            "Previous folder",              Icon::left,   Tint::blue,   &Asset_Browser::go_back);
        explorer ("assets.forward",         "Next folder",                  Icon::right,  Tint::blue,   &Asset_Browser::go_forward);
        explorer ("assets.up",              "Folder above",                 Icon::up,     Tint::blue,   &Asset_Browser::go_up);
        explorer ("assets.favourite",       "Favourite folder",             Icon::star,   Tint::yellow, &Asset_Browser::toggle_favourite);
        explorer ("assets.show_in_windows", "Show the folder in Windows",   Icon::folder, Tint::teal,   &Asset_Browser::show_in_windows);
        explorer ("assets.refresh",         "Look for new files",           Icon::redo,   Tint::teal,   &Asset_Browser::refresh);

        // Tools.

        const auto mode = [&] (const char * id, const char * name, Icon icon, Tint tint, const char * keys, Gizmo::Mode value)
        {
            add (id, "Tools", name, icon, tint, keys, [&gizmo, value] { gizmo.mode = value; }, {}, [&gizmo, value] { return gizmo.mode == value; });
        };

        mode ("tool.move",   "Move tool",   Icon::move,   Tint::orange, "W", Gizmo::Mode::move);
        mode ("tool.rotate", "Rotate tool", Icon::rotate, Tint::green,  "E", Gizmo::Mode::rotate);
        mode ("tool.scale",  "Scale tool",  Icon::scale,  Tint::blue,   "R", Gizmo::Mode::scale);

        add ("tool.local", "Tools", "Axes of the object", Icon::axes,   Tint::teal, "", [&gizmo] { gizmo.local = !gizmo.local; }, {}, [&gizmo] { return gizmo.local; });
        add ("tool.snap",  "Tools", "Move in steps",      Icon::magnet, Tint::pink, "", [&gizmo] { gizmo.snaps = !gizmo.snaps; }, {}, [&gizmo] { return gizmo.snaps; });

        // File.

        add ("file.save",    "File", "Save",             Icon::save, Tint::blue, "Ctrl+S", [this] { save (); }, editing);
        add ("file.save_as", "File", "Save scene as...", Icon::save, Tint::teal, "",       [this]
        {
            asks_name = true;
            std::snprintf (new_name, sizeof(new_name), "%s", std::filesystem::path(services.scene.get_path ()).stem ().string ().c_str ());
        }, editing);
        add ("file.new_scene",    "File", "New scene",        Icon::plus,   Tint::green,  "Ctrl+N", [this] { new_scene    (); });
        add ("file.new_project",  "File", "New project...",   Icon::plus,   Tint::pink,   "",       [this] { new_project  (); });
        add ("file.open_project", "File", "Open project...",  Icon::assets, Tint::violet, "",       [this] { open_project (); });
        add ("file.build",        "File", "Build game...",    Icon::play,   Tint::green,  "",       [this] { build_game   (); });
        add ("file.quit",         "File", "Close the editor", Icon::close,  Tint::red,    "",       [this] { quit         (); });

        // View.

        add ("view.palette", "View", "Command palette", Icon::search, Tint::violet, "Ctrl+P", [this] { palette->open (); complete_step (First_Step::palette); });
        add ("view.preferences", "View", "Preferences", Icon::palette, Tint::pink, "Ctrl+Comma", [this] { open_preferences (); });
        add ("view.keys",  "View", "Keys and mouse", Icon::info, Tint::teal, "", [this] { shows_keys  = true; });
        add ("view.first_steps", "View", "First steps", Icon::star, Tint::yellow, "", [this] { first_steps_view->open (); });
        add ("view.about", "View", "About",          Icon::cube, Tint::pink, "", [this] { shows_about = true; });
        add ("view.script_help", "View", "Script help", Icon::script, Tint::teal, "", [this] { script_help_view->open (); });

        const auto show = [&] (const char * id, const char * name, Icon icon, Tint tint, bool & value)
        {
            add (id, "View", name, icon, tint, "", [&value] { value = !value; }, {}, [&value] { return value; });
        };

        show ("show.names",     "Show names",     Icon::tag,  Tint::yellow, editor.get_show_labels ());
        show ("show.interface", "Show interface", Icon::eye,  Tint::violet, editor.get_show_ui ());
        show ("show.colliders", "Show colliders", Icon::body, Tint::green,  services.debug_ui.get_show_colliders ());

        // The filters of the hierarchy, in the order of Object_Kind.
        static constexpr struct { const char * id, * name; Icon icon; Tint tint; } only[] =
        {
            { "show.only_lights",    "Only lights",    Icon::light,  Tint::yellow },
            { "show.only_cameras",   "Only cameras",   Icon::camera, Tint::violet },
            { "show.only_physics",   "Only physics",   Icon::body,   Tint::red    },
            { "show.only_interface", "Only interface", Icon::layout, Tint::pink   },
        };

        for (std::size_t i = 0; i < std::size (only); ++i)
        {
            add (only[i].id, "View", only[i].name, only[i].icon, only[i].tint, "",
                 [this, i] { bool & value = hierarchy_view->get_filters ()[i]; value = !value; }, {},
                 [this, i] { return hierarchy_view->get_filters ()[i]; });
        }

        add ("show.wireframe", "View", "Wireframe", Icon::globe, Tint::teal, "",
             [this] { services.render_system.set_wireframe (!services.render_system.is_wireframe ()); }, {},
             [this] { return services.render_system.is_wireframe (); });

        // Windows, layouts and themes.

        for (std::size_t i = 0; i < std::size_t(Panel::count); ++i)
        {
            const Panel       panel = Panel(i);
            const std::string id    = "panel." + to_id (to_text (panel));

            add (id.c_str (), "Panels", std::string(to_text (panel)) + " panel", icon_of (panel), tint_of (panel), "",
                 [this, panel] { toggle_panel (panel); }, {}, [this, panel] { return is_open (panel); });
        }

        for (std::size_t i = 0; i < std::size_t(Layout::count); ++i)
        {
            const Layout      layout = Layout(i);
            const std::string id     = "layout." + to_id (to_text (layout));

            add (id.c_str (), "Layouts", std::string(to_text (layout)) + " layout", Icon::layout, Tint(i % tint_count), "", [this, layout] { set_layout (layout); });
        }

        for (std::size_t i = 0; i < get_themes ().size (); ++i)
        {
            const std::string name = get_themes ()[i].name;
            const std::string id   = "theme." + to_id (name);

            add (id.c_str (), "Themes", "Theme: " + name, Icon::palette, Tint(i % tint_count), "",
                 [this, name] { set_theme (name); }, {}, [this, name] { return preferences.theme == name; });
        }

        // Create.

        for (const Create_Item & create : get_create_items ())
        {
            const std::string id     = std::string("create.") + create.id;
            const auto        object = create.object;

            add (id.c_str (), "Create", "Create " + to_id (create.name), create.icon, create.tint, "", [&editor, object] { editor.create (object); });
        }
    }

    void Workspace::refresh_own_actions ()
    {
        services.actions.remove_group ("Your themes");

        const auto & all = themes->get_all ();

        for (std::size_t i = get_themes ().size (); i < all.size (); ++i)
        {
            const std::string name = all[i].name;

            Action action;

            action.id    = "own_theme." + name;
            action.name  = "Theme: " + name;
            action.group = "Your themes";
            action.icon  = Icon::palette;
            action.tint  = Tint(i % tint_count);
            action.run   = [this, name] { set_theme (name); };
            action.is_on = [this, name] { return preferences.theme == name; };

            services.actions.add (std::move(action));
        }

        services.actions.remove_group ("Your layouts");

        for (std::size_t i = 0; i < own_layouts.size (); ++i)
        {
            const std::string name = own_layouts[i];

            Action action;

            action.id    = "own_layout." + name;
            action.name  = name + " layout";
            action.group = "Your layouts";
            action.icon  = Icon::star;
            action.tint  = Tint(i % tint_count);
            action.run   = [this, name] { load_layout (name); };

            services.actions.add (std::move(action));
        }
    }

    Key_Moment Workspace::read_moment () const
    {
        const ImGuiIO & io = ImGui::GetIO ();

        Key_Moment moment;

        moment.modifiers = io.KeyMods & ImGuiMod_Mask_;
        moment.playing   = services.editor.get_mode () == Editor::Mode::playing;
        moment.hidden    = !services.debug_ui.is_visible ();
        moment.typing    = io.WantTextInput;
        moment.flying    = services.editor.is_flying ();
        moment.popup     = ImGui::IsPopupOpen (nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
        moment.modal     = ImGui::GetTopMostPopupModal () != nullptr;
        moment.any_down  = is_any_key_down ();
        moment.value_popup = ui::is_value_popup_open () && !ImGui::IsAnyItemActive ();

        moment.is_pressed = [] (int key, bool repeats)
        {
            if (!ImGui::IsKeyPressed (ImGuiKey(key), repeats)) return false;

            // Or releasing Alt would go to the menus.
            if (ImGui::GetIO ().KeyAlt) ImGui::SetKeyOwner (ImGuiMod_Alt, ImHashStr ("actions"));

            return true;
        };

        return moment;
    }

    void Workspace::run_actions (float delta_time)
    {
        if (services.debug_ui.is_locked ()) return;

        palette->run_chosen ();                                             // then the actions, the ones chosen in it first
        services.actions.update (read_moment ());

        if (services.actions.take_changed ())
        {
            keys_changed = true;
            save_timer   = 1.f;
        }

        if (save_timer > 0.f && (save_timer -= delta_time) <= 0.f) flush_preferences ();

        if (notices) notices->update (delta_time);

        read_log (services.debug_ui.is_visible ());
    }

    void Workspace::item (const char * id, const char * label, const char * system_keys)
    {
        const Action * const action = services.actions.find (id);

        if (!action) return;

        const std::string keys = services.actions.get_keys (id);
        const bool        on   = action->is_on && action->is_on ();

        if (ui::menu_item (action->icon, action->tint, label ? label : action->name.c_str (), keys.empty () ? system_keys : keys.c_str (), on, services.actions.can_run (id)))
        {
            services.actions.run (id);
        }
    }

    void Workspace::draw_keys ()
    {
        if (!shows_keys) return;

        ImGui::SetNextWindowSize ({ ui::em () * 32.f, ui::em () * 34.f }, ImGuiCond_Appearing);
        ImGui::SetNextWindowPos  (ImGui::GetMainViewport ()->GetCenter (), ImGuiCond_Appearing, { 0.5f, 0.5f });

        if (ui::begin_panel ("Keys and mouse", Icon::info, Tint::teal, &shows_keys, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings))
        {
            using Lines = std::vector< std::pair< std::string, std::string > >;

            const auto group = [] (const char * title, const Lines & lines)
            {
                ImGui::SeparatorText (title);

                if (!ImGui::BeginTable (title, 2)) return;

                ImGui::TableSetupColumn ("key",  ImGuiTableColumnFlags_WidthFixed, ui::em () * 11.f);
                ImGui::TableSetupColumn ("what", ImGuiTableColumnFlags_WidthStretch);

                for (const auto & [key, what] : lines)
                {
                    ImGui::TableNextColumn ();
                    ImGui::TextColored     (ui::color4 (Tint::yellow), "%s", key.c_str ());
                    ImGui::TableNextColumn ();
                    ImGui::TextUnformatted (what.c_str ());
                }

                ImGui::EndTable ();
            };

            // The keys, from the actions that have some, by their groups.

            std::vector< std::string > groups;

            for (const Action & action : services.actions.get_all ())
            {
                if (action.keys && std::ranges::find (groups, action.group) == groups.end ()) groups.push_back (action.group);
            }

            for (const std::string & name : groups)
            {
                Lines lines;

                for (const Action & action : services.actions.get_all ())
                {
                    if (action.keys && action.group == name) lines.push_back ({ services.actions.get_keys (action.id), action.name });
                }

                group (name.c_str (), lines);
            }

            // What the mouse does, and the keys that belong to one window.

            group ("Camera", { { "Right button", "Look around" }, { "+ W A S D", "Fly" }, { "+ E, Q", "Up, down" }, { "+ Shift", "Faster" }, { "Wheel", "Closer, further" }, { "Compass", "Look from one side" } });
            group ("Objects", { { "Click", "Select" }, { "Drag, or Ctrl+click", "Select several" }, { "Ctrl while dragging", "In steps, or without them" } });
            group ("Hierarchy", { { "Arrows", "Move, fold and unfold" }, { "Enter", "Rename" }, { "Double click", "Look at it" }, { "Shift+click", "Select from one to another" }, { "Drag", "Put inside another one" } });
            group ("Windows", { { "Drag a tab", "Move it, dock it or take it out" }, { "Key left of 1", "Console" }, { "Double click a value", "Write it" } });
        }

        ui::end_panel ();
    }

}
