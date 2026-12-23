// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "editor/Actions.hpp"

#include "core/Log.hpp"

#include <imgui.h>                                      // only for the numbers of the keys

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <exception>

namespace engine
{

    namespace
    {

        struct Key_Name { int key; std::string name; };

        // An own table: the names of ImGui are not meant to be saved.

        const std::vector< Key_Name > & key_names ()
        {
            static const std::vector< Key_Name > names = []
            {
                std::vector< Key_Name > all
                {
                    { ImGuiKey_Delete,       "Del"          }, { ImGuiKey_Insert,       "Insert"      }, { ImGuiKey_Home,       "Home"      },
                    { ImGuiKey_End,          "End"          }, { ImGuiKey_PageUp,       "PgUp"        }, { ImGuiKey_PageDown,   "PgDn"      },
                    { ImGuiKey_LeftArrow,    "Left"         }, { ImGuiKey_RightArrow,   "Right"       }, { ImGuiKey_UpArrow,    "Up"        },
                    { ImGuiKey_DownArrow,    "Down"         }, { ImGuiKey_Enter,        "Enter"       }, { ImGuiKey_Escape,     "Escape"    },
                    { ImGuiKey_Tab,          "Tab"          }, { ImGuiKey_Space,        "Space"       }, { ImGuiKey_Backspace,  "Backspace" },
                    { ImGuiKey_Comma,        "Comma"        }, { ImGuiKey_Period,       "Period"      }, { ImGuiKey_Minus,      "Minus"     },
                    { ImGuiKey_Equal,        "Equal"        }, { ImGuiKey_Slash,        "Slash"       }, { ImGuiKey_Backslash,  "Backslash" },
                    { ImGuiKey_Semicolon,    "Semicolon"    }, { ImGuiKey_Apostrophe,   "Apostrophe"  }, { ImGuiKey_LeftBracket, "LeftBracket" },
                    { ImGuiKey_RightBracket, "RightBracket" }, { ImGuiKey_KeypadEnter,  "NumEnter"    }, { ImGuiKey_KeypadAdd,  "NumAdd"    },
                    { ImGuiKey_KeypadSubtract, "NumSubtract" }, { ImGuiKey_KeypadMultiply, "NumMultiply" }, { ImGuiKey_KeypadDivide, "NumDivide" },
                    { ImGuiKey_KeypadDecimal,  "NumDecimal"  }, { ImGuiKey_Pause,        "Pause"       },
                };

                for (int i = 0; i < 26; ++i) all.push_back ({ ImGuiKey_A       + i, std::string(1, char('A' + i)) });
                for (int i = 0; i < 10; ++i) all.push_back ({ ImGuiKey_0       + i, std::string(1, char('0' + i)) });
                for (int i = 0; i < 10; ++i) all.push_back ({ ImGuiKey_Keypad0 + i, "Num" + std::to_string (i)    });
                for (int i = 0; i < 24; ++i) all.push_back ({ ImGuiKey_F1      + i, "F"   + std::to_string (i + 1) });

                return all;
            } ();

            return names;
        }

        struct Modifier { int bit; std::string_view prefix; };

        constexpr Modifier modifiers[] { { ImGuiMod_Ctrl, "Ctrl+" }, { ImGuiMod_Shift, "Shift+" }, { ImGuiMod_Alt, "Alt+" } };

        bool starts_with (std::string_view text, std::string_view start)
        {
            return text.size () >= start.size () && std::equal (start.begin (), start.end (), text.begin (),
                   [] (char a, char b) { return std::tolower (std::uint8_t(a)) == std::tolower (std::uint8_t(b)); });
        }

        bool is_function_key (int key) { return key >= ImGuiKey_F1 && key <= ImGuiKey_F24; }

    }

    std::optional< Keys > keys_from_text (std::string_view text)
    {
        Keys keys = 0;

        for (bool found = true; found;)
        {
            found = false;

            for (const Modifier & modifier : modifiers)
            {
                if (!starts_with (text, modifier.prefix)) continue;

                keys |= modifier.bit;
                text.remove_prefix (modifier.prefix.size ());
                found = true;
            }
        }

        for (const Key_Name & each : key_names ())
        {
            if (text.size () == each.name.size () && starts_with (text, each.name)) return keys | each.key;
        }

        return std::nullopt;
    }

    std::string to_text (Keys keys)
    {
        for (const Key_Name & each : key_names ())
        {
            if (each.key != (keys & ~ImGuiMod_Mask_)) continue;

            std::string text;

            for (const Modifier & modifier : modifiers) if (keys & modifier.bit) text += modifier.prefix;

            return text + each.name;
        }

        return {};
    }

    bool can_be_assigned (Keys keys)
    {
        const int key = keys & ~ImGuiMod_Mask_;

        if (to_text (keys).empty () || (keys & ImGuiMod_Super)) return false;

        switch (key)
        {
            case ImGuiKey_Escape:
            case ImGuiKey_Enter:     case ImGuiKey_KeypadEnter:
            case ImGuiKey_Tab:
            case ImGuiKey_LeftArrow: case ImGuiKey_RightArrow: case ImGuiKey_UpArrow: case ImGuiKey_DownArrow:
                return false;

            case ImGuiKey_Space: return (keys & (ImGuiMod_Ctrl | ImGuiMod_Alt)) != 0;
            case ImGuiKey_F4:    return (keys & ImGuiMod_Mask_) != ImGuiMod_Alt;
            default:             return true;
        }
    }

    bool works_while_typing (Keys keys)
    {
        const int key = keys & ~ImGuiMod_Mask_;

        if (is_function_key (key)) return true;

        // Ctrl with Alt is AltGr, which writes characters.
        if (!(keys & ImGuiMod_Ctrl) || (keys & (ImGuiMod_Alt | ImGuiMod_Super))) return false;

        switch (key)
        {
            case ImGuiKey_A: case ImGuiKey_C: case ImGuiKey_V: case ImGuiKey_X: case ImGuiKey_Y: case ImGuiKey_Z:
            case ImGuiKey_LeftArrow: case ImGuiKey_RightArrow: case ImGuiKey_UpArrow: case ImGuiKey_DownArrow:
            case ImGuiKey_Home:  case ImGuiKey_End:         case ImGuiKey_Backspace: case ImGuiKey_Delete:
            case ImGuiKey_Enter: case ImGuiKey_KeypadEnter: case ImGuiKey_Insert:
                return false;

            default: return true;
        }
    }

    // ------------------------------------------------------------------------
    // The list

    Action * Actions::find_action (std::string_view id)
    {
        const auto found = std::ranges::find (list, id, &Action::id);

        return found == list.end () ? nullptr : &*found;
    }

    const Action * Actions::find (std::string_view id) const
    {
        const auto found = std::ranges::find (list, id, &Action::id);

        return found == list.end () ? nullptr : &*found;
    }

    Keys Actions::get_wanted (const Action & action) const
    {
        const auto change = changes.find (action.id);

        return keys_from_text (change == changes.end () ? action.default_keys : change->second).value_or (0);
    }

    void Actions::add (Action action)
    {
        action.keys = get_wanted (action);

        if (Action * const old = find_action (action.id)) *old = std::move(action);
        else                                              list.push_back (std::move(action));
    }

    void Actions::remove_group (std::string_view group)
    {
        std::erase_if (list, [group] (const Action & action) { return action.group == group; });
    }

    bool Actions::can_run (std::string_view id) const
    {
        const Action * const action = find (id);

        return action && (!action->can_run || action->can_run ());
    }

    bool Actions::run (std::string_view id)
    {
        const Action * const action = find (id);

        if (!action) return false;

        // Copies: what runs may remove its own action.
        const auto check    = action->can_run;
        const auto function = action->run;
        const auto name     = action->name;

        try
        {
            if (check && !check ()) return false;
            if (function) function ();
        }
        catch (const std::exception & exception)
        {
            log_error ("%s: %s", name.c_str (), exception.what ());
        }

        return true;
    }

    void Actions::run_later (std::string id) { queue.push_back (std::move(id)); }

    std::string Actions::get_keys (std::string_view id) const
    {
        const Action * const action = find (id);

        std::string text = action ? engine::to_text (action->keys) : std::string{};

        // The signs, as they are on the keys.
        for (const auto & [name, sign] : { std::pair< std::string_view, const char * >{ "Comma", "," }, { "Period", "." } })
        {
            if (text.ends_with (name)) text.replace (text.size () - name.size (), name.size (), sign);
        }

        return text;
    }

    std::string Actions::get_help (std::string_view id, std::string_view text) const
    {
        const Action * const action = find (id);

        std::string       help = !text.empty () ? std::string(text) : action ? action->name : std::string{};
        const std::string keys = get_keys (id);

        if (!keys.empty ()) help += " (" + keys + ")";

        return help;
    }

    // ------------------------------------------------------------------------
    // Changing keys

    void Actions::take (Keys keys, std::string_view except)
    {
        if (!keys) return;

        for (Action & other : list)
        {
            if (other.id == except || other.keys != keys) continue;

            if (keys_from_text (other.default_keys)) changes[other.id] = "";
            else                                     changes.erase (other.id);

            other.keys = 0;
        }
    }

    std::string Actions::set_keys (std::string_view id, Keys keys)
    {
        Action * const action = find_action (id);

        if (!action) return {};

        std::string had;

        for (const Action & other : list) if (keys && other.id != id && other.keys == keys) { had = other.name; break; }

        take (keys, id);

        if (keys == keys_from_text (action->default_keys).value_or (0)) changes.erase (action->id);
        else                                                            changes[action->id] = engine::to_text (keys);

        action->keys = keys;
        changed      = true;

        return had;
    }

    void Actions::reset (std::string_view id)
    {
        Action * const action = find_action (id);

        if (!action || !changes.erase (action->id)) return;

        action->keys = get_wanted (*action);
        take (action->keys, id);
        changed = true;
    }

    void Actions::reset_all ()
    {
        changed |= !changes.empty ();
        changes.clear ();

        for (Action & action : list) action.keys = get_wanted (action);
    }

    bool Actions::is_changed (std::string_view id) const { return changes.contains (std::string(id)); }

    std::vector< const Action * > Actions::find_conflicts (const Action & action) const
    {
        std::vector< const Action * > others;

        for (const Action & other : list) if (action.keys && other.keys == action.keys && other.id != action.id) others.push_back (&other);

        return others;
    }

    /// Of two actions with the same keys, the one that the user changed; else the first.
    bool Actions::is_winner (const Action & action) const
    {
        const Action * winner = nullptr;

        for (const Action & other : list)
        {
            if (other.keys != action.keys) continue;

            if (changes.contains (other.id)) return &other == &action;
            if (!winner) winner = &other;
        }

        return winner == &action;
    }

    // ------------------------------------------------------------------------
    // Running

    std::vector< std::string > Actions::find_pressed (const Key_Moment & moment)
    {
        if (paused)
        {
            paused        = false;
            waits_release = true;
            return {};
        }

        // A captured chord that repeats would run on the next frames.
        if (waits_release)
        {
            if (moment.any_down) return {};
            waits_release = false;
        }

        if (moment.modal) return {};

        std::vector< std::string > pressed;

        for (const Action & action : list)
        {
            if (!action.keys || (action.keys & ImGuiMod_Mask_) != moment.modifiers) continue;

            // Undo and redo also work in the editor of a value, which is a popup.
            const bool stopped = moment.popup && !(action.in_values && moment.value_popup);

            if (!action.always && (moment.playing || moment.hidden || moment.typing || stopped)) continue;

            if (moment.typing && !works_while_typing (action.keys)) continue;

            const int key = action.keys & ~ImGuiMod_Mask_;

            // Single keys fly the camera.
            if (moment.flying && !(action.keys & (ImGuiMod_Ctrl | ImGuiMod_Alt)) && !is_function_key (key)) continue;

            if (!moment.is_pressed || !moment.is_pressed (key, action.repeats)) continue;

            if (is_winner (action) && (!action.can_run || action.can_run ())) pressed.push_back (action.id);
        }

        return pressed;
    }

    void Actions::update (const Key_Moment & moment)
    {
        // All of them first: running one can change the list.
        std::vector< std::string > ids = std::exchange (queue, {});

        for (std::string & id : find_pressed (moment)) ids.push_back (std::move(id));

        for (const std::string & id : ids) run (id);
    }

    // ------------------------------------------------------------------------
    // The file

    std::string Actions::to_text () const
    {
        nlohmann::json keys = nlohmann::json::object ();

        for (const auto & [id, text] : changes) keys[id] = text;

        return nlohmann::json{ { "keys", keys } }.dump (4, ' ', false, nlohmann::json::error_handler_t::replace);
    }

    void Actions::from_text (const std::string & text)
    {
        const nlohmann::json file = nlohmann::json::parse (text);

        changes.clear ();

        if (file.is_object () && file.contains ("keys") && file["keys"].is_object ())
        {
            for (const auto & [id, value] : file["keys"].items ())
            {
                if (value.is_string ())
                {
                    const std::string wanted = value.get< std::string >();

                    if (wanted.empty ()) { changes[id] = ""; continue; }

                    const std::optional< Keys > keys = keys_from_text (wanted);

                    if (keys && can_be_assigned (*keys)) { changes[id] = engine::to_text (*keys); continue; }
                }

                log_warning ("Keys: the ones of \"%s\" cannot be used", id.c_str ());
            }
        }
        else log_warning ("Keys: the file has no list of keys");

        for (Action & action : list) action.keys = get_wanted (action);
    }

}
