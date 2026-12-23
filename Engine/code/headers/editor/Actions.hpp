// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "editor/Icons.hpp"
#include "editor/Theme.hpp"

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

/// Everything the editor can be asked to do, in one list: menus, tooltips, the keyboard and the
/// command palette read it, so a key that changes is changed everywhere.
namespace engine
{

    /// Keys with their modifiers, as Dear ImGui keeps them (ImGuiKeyChord). 0 is none.
    using Keys = int;

    /// "Ctrl+Shift+S". Empty if the text is not a chord. Upper or lower case.
    std::optional< Keys > keys_from_text (std::string_view text);
    std::string           to_text        (Keys keys);

    /// False for what the editor, ImGui or Windows need: Escape, arrows, Enter, Tab, Space alone, Alt+F4, modifiers alone.
    bool can_be_assigned    (Keys keys);

    /// Keys that a text field does not want for itself.
    bool works_while_typing (Keys keys);

    struct Action
    {
        std::string id;                                 // "edit.undo": it is what the file of keys has
        std::string name;
        std::string group;
        Icon        icon = Icon::empty;
        Tint        tint = Tint::violet;
        std::string default_keys;
        bool        repeats = false;
        bool        always  = false;                    // also while playing, typing or with the tools hidden
        bool        in_values = false;                  // also with the popup of a value open, such as a curve
        std::function< void () > run;
        std::function< bool () > can_run;               // empty: always
        std::function< bool () > is_on;                 // empty: it is not something that is on or off
        Keys        keys = 0;                           // set by Actions
    };

    /// What decides if a key is for an action. Filled by Workspace; the tests fill it by hand.
    struct Key_Moment
    {
        int  modifiers = 0;                             // ImGuiMod_...
        bool playing = false, hidden = false, typing = false, flying = false, popup = false, modal = false;
        bool any_down = false;                          // a key that is not a modifier
        bool value_popup = false;                       // the popup of a value is open and nothing in it is held
        std::function< bool (int key, bool repeats) > is_pressed;
    };

    class Actions
    {
        std::vector< Action >                list;
        std::map< std::string, std::string > changes;   // id -> keys as text, "" for none; also of actions that do not exist now
        std::vector< std::string >           queue;     // ids, for the next frame
        bool paused = false, waits_release = false, changed = false;

    public:

        /// Replaces the one with that id, and applies its change of keys.
        void add          (Action action);

        /// For the lists that are made again: own themes and layouts.
        void remove_group (std::string_view group);

        const std::vector< Action > & get_all () const { return list; }

        const Action * find    (std::string_view id) const;
        bool           can_run (std::string_view id) const;
        bool           run     (std::string_view id);                   // false if it does not exist or cannot
        void           run_later (std::string id);
        std::string    get_keys (std::string_view id) const;            // "Ctrl+S", or empty
        std::string    get_help (std::string_view id, std::string_view text = {}) const;     // "Save (Ctrl+S)"

        /// Returns the name of the action that had them, or empty.
        std::string    set_keys   (std::string_view id, Keys keys);
        void           reset      (std::string_view id);
        void           reset_all  ();
        bool           is_changed (std::string_view id) const;
        std::vector< const Action * > find_conflicts (const Action & action) const;

        /// Every frame while a new key is being asked for. Then nothing runs until all keys are released.
        void pause () { paused = true; }

        std::vector< std::string > find_pressed (const Key_Moment & moment);
        void update (const Key_Moment & moment);                        // the queue and then the keys

        std::string to_text   () const;                                 // only the changes
        void        from_text (const std::string & text);               // throws if it is not JSON; a wrong line is a warning
        bool take_changed () { return std::exchange (changed, false); }

    private:

        Action * find_action (std::string_view id);
        Keys     get_wanted  (const Action & action) const;             // the change, or the default
        void     take        (Keys keys, std::string_view except);
        bool     is_winner   (const Action & action) const;
    };

}
