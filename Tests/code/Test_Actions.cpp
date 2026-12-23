// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Test_Framework.hpp"

// Private parts of the editor.
#include "../../Engine/code/sources/editor/Fuzzy_Search.hpp"

#include <editor/Actions.hpp>

#include <imgui.h>

#include <SDL_log.h>

#include <algorithm>
#include <stdexcept>
#include <string>
#include <vector>

using namespace engine;

namespace
{

    Keys keys (const char * text) { return keys_from_text (text).value_or (0); }

    Action action (const char * id, const char * default_keys, int * runs = nullptr)
    {
        Action result;

        result.id           = id;
        result.name         = std::string("Name of ") + id;
        result.group        = "Test";
        result.default_keys = default_keys;
        result.run          = [runs] { if (runs) ++*runs; };

        return result;
    }

    /// A frame in which that chord has just been pressed.
    Key_Moment press (const char * chord)
    {
        const Keys pressed = keys (chord);

        Key_Moment moment;

        moment.modifiers  = pressed & ImGuiMod_Mask_;
        moment.any_down   = true;
        moment.is_pressed = [pressed] (int key, bool) { return key == (pressed & ~ImGuiMod_Mask_); };

        return moment;
    }

    using Ids = std::vector< std::string >;

    /// An error printed on purpose would be read by the build as one of its own.
    struct Quiet_Log
    {
        Quiet_Log  () { SDL_LogSetAllPriority (SDL_LOG_PRIORITY_CRITICAL); }
       ~Quiet_Log  () { SDL_LogResetPriorities (); }
    };

}

TEST (keys_go_to_text_and_back)
{
    for (const char * text : { "A", "7", "F1", "F24", "Del", "PgUp", "Ctrl+Z", "Ctrl+Shift+S", "Ctrl+Alt+E", "Shift+F2", "Ctrl+Comma", "Num5" })
    {
        const auto chord = keys_from_text (text);

        CHECK (chord.has_value ());
        CHECK (to_text (*chord) == text);
    }

    CHECK (keys_from_text ("ctrl+shift+s") == keys_from_text ("Ctrl+Shift+S"));
    CHECK (keys_from_text ("SHIFT+CTRL+s") == keys_from_text ("Ctrl+Shift+S"));
    CHECK (keys ("Ctrl+S") == (ImGuiMod_Ctrl | ImGuiKey_S));
    CHECK (to_text (0).empty ());
}

TEST (keys_that_do_not_exist_are_rejected)
{
    for (const char * text : { "", "Ctrl+", "Ctrl", "Shift+Banana", "F25", "Ctrl + S", "S+Ctrl", "Ctrl+Ctrl" })
    {
        CHECK (!keys_from_text (text).has_value ());
    }
}

TEST (keys_of_the_system_cannot_be_assigned)
{
    for (const char * text : { "Escape", "Ctrl+Escape", "Left", "Ctrl+Up", "Enter", "Tab", "Ctrl+Tab", "Space", "Shift+Space", "Alt+F4" })
    {
        CHECK (!can_be_assigned (keys (text)));
    }

    for (const char * text : { "A", "F4", "Ctrl+F4", "Ctrl+Space", "Del", "Ctrl+Comma" }) CHECK (can_be_assigned (keys (text)));

    CHECK (!can_be_assigned (0));
    CHECK (!can_be_assigned (ImGuiMod_Ctrl));
    CHECK (!can_be_assigned (ImGuiKey_LeftCtrl));
}

TEST (an_action_needs_exactly_its_modifiers)
{
    Actions actions;

    actions.add (action ("play", "F2"));
    actions.add (action ("save", "Ctrl+S"));

    CHECK (actions.find_pressed (press ("F2"))     == Ids{ "play" });
    CHECK (actions.find_pressed (press ("Ctrl+S")) == Ids{ "save" });
    CHECK (actions.find_pressed (press ("Shift+F2")).empty ());
    CHECK (actions.find_pressed (press ("S")).empty ());
    CHECK (actions.find_pressed (press ("Ctrl+Shift+S")).empty ());
}

TEST (a_held_key_repeats_only_where_it_should)
{
    Actions actions;

    Action undo = action ("undo", "Ctrl+Z");
    undo.repeats = true;

    actions.add (undo);
    actions.add (action ("duplicate", "Ctrl+D"));

    Key_Moment moment;
    moment.modifiers  = ImGuiMod_Ctrl;
    moment.is_pressed = [] (int, bool repeats) { return repeats; };      // as a key that is being held

    CHECK (actions.find_pressed (moment) == Ids{ "undo" });
}

TEST (single_keys_do_nothing_while_flying_or_typing)
{
    Actions actions;

    actions.add (action ("move", "W"));
    actions.add (action ("save", "Ctrl+S"));

    Key_Moment flying = press ("W");
    flying.flying = true;
    CHECK (actions.find_pressed (flying).empty ());

    Key_Moment typing = press ("W");
    typing.typing = true;
    CHECK (actions.find_pressed (typing).empty ());

    Key_Moment with_ctrl = press ("Ctrl+S");
    with_ctrl.flying = true;
    CHECK (actions.find_pressed (with_ctrl) == Ids{ "save" });
}

TEST (always_actions_work_while_playing_and_hidden)
{
    Actions actions;

    Action play = action ("play", "F2");
    play.always = true;

    actions.add (play);
    actions.add (action ("save", "Ctrl+S"));

    for (const bool hidden : { false, true })
    {
        Key_Moment moment = press ("F2");
        moment.playing = true;
        moment.hidden  = hidden;
        CHECK (actions.find_pressed (moment) == Ids{ "play" });

        moment         = press ("Ctrl+S");
        moment.playing = !hidden;
        moment.hidden  = hidden;
        CHECK (actions.find_pressed (moment).empty ());
    }

    Key_Moment flying = press ("F2");
    flying.flying = true;
    CHECK (actions.find_pressed (flying) == Ids{ "play" });
}

TEST (a_letter_never_runs_while_typing)
{
    Actions actions;

    Action play = action ("play", "P");                 // as if the user had changed F2
    play.always = true;
    actions.add (play);

    Key_Moment moment = press ("P");
    moment.typing = true;
    CHECK (actions.find_pressed (moment).empty ());

    // The ones of the field stay in the field.

    Action copy = action ("copy", "Ctrl+C");
    copy.always = true;
    actions.add (copy);

    moment        = press ("Ctrl+C");
    moment.typing = true;
    CHECK (actions.find_pressed (moment).empty ());

    CHECK (works_while_typing (keys ("F5")));
    CHECK (works_while_typing (keys ("Ctrl+S")));
    CHECK (!works_while_typing (keys ("Ctrl+Del")));
    CHECK (!works_while_typing (keys ("Shift+S")));
}

TEST (alt_gr_does_not_run_actions_while_typing)
{
    Actions actions;

    Action euro = action ("euro", "Ctrl+Alt+E");
    euro.always = true;
    actions.add (euro);

    Key_Moment moment = press ("Ctrl+Alt+E");
    CHECK (actions.find_pressed (moment) == Ids{ "euro" });

    moment.typing = true;
    CHECK (actions.find_pressed (moment).empty ());
}

TEST (popups_stop_the_keys_and_modals_stop_all)
{
    Actions actions;

    Action play = action ("play", "F2");
    play.always = true;

    actions.add (play);
    actions.add (action ("save", "Ctrl+S"));

    Key_Moment moment = press ("Ctrl+S");
    moment.popup = true;
    CHECK (actions.find_pressed (moment).empty ());

    moment       = press ("F2");
    moment.popup = true;
    CHECK (actions.find_pressed (moment) == Ids{ "play" });

    moment.modal = true;
    CHECK (actions.find_pressed (moment).empty ());
}

TEST (undo_works_with_the_popup_of_a_value_open)
{
    Actions actions;

    Action undo = action ("undo", "Ctrl+Z");
    undo.in_values = true;
    actions.add (undo);

    Key_Moment moment = press ("Ctrl+Z");
    moment.popup = true;
    CHECK (actions.find_pressed (moment).empty ());                     // another popup

    moment.value_popup = true;
    CHECK (actions.find_pressed (moment) == Ids{ "undo" });

    moment.playing = true;
    CHECK (actions.find_pressed (moment).empty ());
}

TEST (deleting_does_not_work_with_the_popup_of_a_value_open)
{
    Actions actions;
    actions.add (action ("delete", "Del"));

    Key_Moment moment = press ("Del");
    moment.popup = moment.value_popup = true;

    CHECK (actions.find_pressed (moment).empty ());                     // it removes the key of the curve
}

TEST (nothing_runs_until_a_captured_key_is_released)
{
    Actions actions;
    actions.add (action ("undo", "Ctrl+Z"));

    actions.pause ();
    CHECK (actions.find_pressed (press ("Ctrl+Z")).empty ());
    CHECK (actions.find_pressed (press ("Ctrl+Z")).empty ());           // still down

    CHECK (actions.find_pressed (Key_Moment{}).empty ());               // released
    CHECK (actions.find_pressed (press ("Ctrl+Z")) == Ids{ "undo" });
}

TEST (new_keys_are_taken_from_the_action_that_had_them)
{
    Actions actions;

    actions.add (action ("undo", "Ctrl+Z"));
    actions.add (action ("redo", "Ctrl+Y"));

    CHECK (actions.set_keys ("redo", keys ("Ctrl+Z")) == "Name of undo");
    CHECK (actions.get_keys ("redo") == "Ctrl+Z");
    CHECK (actions.get_keys ("undo").empty ());
    CHECK (actions.is_changed ("undo"));
    CHECK (actions.is_changed ("redo"));
    CHECK (actions.take_changed ());
    CHECK (!actions.take_changed ());

    CHECK (actions.set_keys ("undo", keys ("F9")).empty ());
    CHECK (actions.get_help ("undo", "Undo") == "Undo (F9)");
    CHECK (actions.get_help ("undo") == "Name of undo (F9)");

    actions.set_keys ("undo", keys ("Ctrl+Comma"));
    CHECK (actions.get_keys ("undo") == "Ctrl+,");
}

TEST (keys_are_reset_one_by_one_or_all)
{
    Actions actions;

    actions.add (action ("undo", "Ctrl+Z"));
    actions.add (action ("redo", "Ctrl+Y"));
    actions.add (action ("step", ""));

    actions.set_keys ("redo", keys ("Ctrl+Z"));
    actions.reset    ("undo");                          // its default is taken by redo now

    CHECK (actions.get_keys ("undo") == "Ctrl+Z");
    CHECK (actions.get_keys ("redo").empty ());
    CHECK (!actions.is_changed ("undo"));

    actions.set_keys ("step", keys ("F9"));
    actions.reset_all ();

    CHECK (actions.get_keys ("undo") == "Ctrl+Z");
    CHECK (actions.get_keys ("redo") == "Ctrl+Y");
    CHECK (actions.get_keys ("step").empty ());
    CHECK (!actions.is_changed ("step"));
}

TEST (conflicts_are_found_and_the_changed_one_wins)
{
    Actions actions;

    actions.from_text (R"({ "keys": { "second": "Ctrl+K" } })");
    actions.add (action ("first",  "Ctrl+K"));
    actions.add (action ("second", ""));

    const auto conflicts = actions.find_conflicts (*actions.find ("first"));

    CHECK (conflicts.size () == 1 && conflicts.front ()->id == "second");
    CHECK (actions.find_pressed (press ("Ctrl+K")) == Ids{ "second" });

    // Without changes, the first one.
    actions.add (action ("third",  "Ctrl+J"));
    actions.add (action ("fourth", "Ctrl+J"));

    CHECK (actions.find_pressed (press ("Ctrl+J")) == Ids{ "third" });
}

TEST (only_the_changes_of_the_keys_are_saved)
{
    Actions actions;

    actions.add (action ("undo", "Ctrl+Z"));
    actions.add (action ("redo", "Ctrl+Y"));
    actions.set_keys ("redo", keys ("Ctrl+Shift+Z"));

    const std::string text = actions.to_text ();

    CHECK (text.find ("redo") != std::string::npos);
    CHECK (text.find ("undo") == std::string::npos);

    Actions other;
    other.add (action ("undo", "Ctrl+Z"));
    other.add (action ("redo", "Ctrl+Y"));
    other.from_text (text);

    CHECK (other.get_keys ("redo") == "Ctrl+Shift+Z");
    CHECK (other.get_keys ("undo") == "Ctrl+Z");

    // Back to the default is not a change.
    other.set_keys ("redo", keys ("Ctrl+Y"));
    CHECK (!other.is_changed ("redo"));
}

TEST (keys_of_an_action_that_is_not_there_are_kept)
{
    Actions actions;

    actions.from_text (R"({ "keys": { "own_theme.Sea": "F9" } })");
    CHECK (actions.to_text ().find ("own_theme.Sea") != std::string::npos);

    actions.add (action ("own_theme.Sea", ""));
    CHECK (actions.get_keys ("own_theme.Sea") == "F9");

    actions.remove_group ("Test");
    CHECK (actions.get_all ().empty ());
    CHECK (actions.to_text ().find ("own_theme.Sea") != std::string::npos);
}

TEST (a_file_of_keys_with_mistakes_keeps_the_rest)
{
    const Quiet_Log quiet;

    Actions actions;

    actions.add (action ("a", "F5"));
    actions.add (action ("b", "F6"));
    actions.add (action ("c", "F7"));
    actions.add (action ("d", "F8"));

    actions.from_text (R"({ "keys": { "a": 3, "b": "Banana", "c": "Escape", "d": "" } })");

    CHECK (actions.get_keys ("a") == "F5");
    CHECK (actions.get_keys ("b") == "F6");
    CHECK (actions.get_keys ("c") == "F7");
    CHECK (actions.get_keys ("d").empty ());

    bool thrown = false;
    try { actions.from_text ("{ nonsense"); }
    catch (const std::exception &) { thrown = true; }
    CHECK (thrown);
}

TEST (an_action_can_remove_itself_while_it_runs)
{
    Actions actions;
    int     runs = 0;

    Action own = action ("own", "F5");
    own.group = "Own";
    own.run   = [&] { actions.remove_group ("Own"); ++runs; };
    actions.add (own);

    actions.run_later ("own");
    actions.update (Key_Moment{});

    CHECK (runs == 1);
    CHECK (!actions.find ("own"));
    CHECK (!actions.run ("own"));
}

TEST (an_action_that_fails_does_not_stop_the_others)
{
    const Quiet_Log quiet;

    Actions actions;
    int     runs = 0;

    Action broken = action ("broken", "F5");
    broken.run = [] { throw std::runtime_error ("on purpose"); };

    actions.add (broken);
    actions.add (action ("fine", "F6", &runs));

    Action never = action ("never", "F7", &runs);
    never.can_run = [] { return false; };
    actions.add (never);

    actions.run_later ("broken");
    actions.run_later ("never");
    actions.run_later ("fine");
    actions.update (Key_Moment{});

    CHECK (runs == 1);
    CHECK (!actions.can_run ("never"));
}

TEST (every_word_of_a_search_must_match)
{
    CHECK (fuzzy_match ("create cube", "Create cube"));
    CHECK (fuzzy_match ("cube  create", "Create cube"));
    CHECK (!fuzzy_match ("create ball", "Create cube"));
    CHECK (!fuzzy_match ("ebuc", "Create cube"));

    const auto empty = fuzzy_match ("", "Anything");
    CHECK (empty && empty->score == 0 && empty->places.empty ());
}

TEST (the_start_of_a_word_beats_scattered_letters)
{
    const auto start     = fuzzy_match ("cube", "Create cube");
    const auto inside    = fuzzy_match ("cube", "Icecube");
    const auto scattered = fuzzy_match ("cube", "Colour of the buttons everywhere");
    const auto first     = fuzzy_match ("cube", "Cube");

    CHECK (start && inside && scattered && first);
    CHECK (first->score > start->score);
    CHECK (start->score > inside->score);
    CHECK (inside->score > scattered->score);
}

TEST (a_search_says_which_letters_matched)
{
    using Places = std::vector< std::size_t >;

    CHECK (fuzzy_match ("und",   "Undo")->places   == Places{ 0, 1, 2 });
    CHECK (fuzzy_match ("sa",    "Save as")->places == Places{ 0, 1 });
    CHECK (fuzzy_match ("sv",    "Save")->places   == Places{ 0, 2 });
    CHECK (fuzzy_match ("as sa", "Save as")->places == Places{ 0, 1, 5, 6 });
}

TEST (a_search_does_not_cut_letters_with_accents)
{
    using Places = std::vector< std::size_t >;

    const std::string text = "C\xC3\xA1mara";           // "Camara", with the accent

    const auto match = fuzzy_match ("c\xC3\xA1", text);

    CHECK (match && match->places == Places{ 0, 1, 2 });
    CHECK (!fuzzy_match ("\xC3\xA9", text));
    CHECK (fuzzy_match ("\xC3\xA1r", text)->places == Places{ 1, 2, 5 });
}
