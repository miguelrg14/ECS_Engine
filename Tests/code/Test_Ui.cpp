// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Test_Framework.hpp"

#include <components/Transform.hpp>
#include <components/Ui_Components.hpp>
#include <core/Input.hpp>
#include <core/Job_System.hpp>
#include <editor/Ui_Handles.hpp>
#include <events/Event_Bus.hpp>
#include <events/Ui_Events.hpp>
#include <resources/Resource_Manager.hpp>
#include <scene/Scene.hpp>
#include <scene/Type_Registry.hpp>
#include <systems/Ui_System.hpp>
#include <ui/Font.hpp>
#include <ui/Ui_Layout.hpp>

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <vector>

using namespace engine;

namespace engine
{

    /// Presses keys without a window.
    struct Input_Tester
    {
        static void next (Input & input, const glm::ivec2 & mouse, bool down)
        {
            input.begin_frame ();
            input.mouse_position = mouse;
            input.mouse_current  = down ? Uint32(SDL_BUTTON_LMASK) : 0;
        }

        static void next_key (Input & input, Key key)
        {
            input.begin_frame ();
            input.keys_current.fill (false);
            if (key != SDL_SCANCODE_UNKNOWN) input.keys_current[key] = true;
        }
    };

}

namespace
{

    constexpr glm::vec2 full_hd { 1920.f, 1080.f };

    bool same (const glm::vec2 & a, const glm::vec2 & b) { return glm::length (a - b) < 0.01f; }

    bool close_to (float a, float b, float tolerance) { return std::abs (a - b) <= tolerance; }

    Entity make_canvas (Registry & registry, const Ui_Canvas & canvas = {})
    {
        const Entity entity = registry.create ();
        registry.add< Transform >(entity);
        registry.add< Ui_Canvas >(entity, canvas);
        return entity;
    }

    Entity make_element (Registry & registry, Entity parent, const Ui_Element & element = {})
    {
        const Entity entity = registry.create ();
        registry.add< Transform  >(entity).parent = parent;
        registry.add< Ui_Element >(entity, element);
        return entity;
    }

    Entity make_button (Registry & registry, Entity parent, const glm::vec2 & position, const char * action = "")
    {
        const Entity entity = make_element (registry, parent, { .position = position });
        registry.add< Ui_Button >(entity).action = action;
        return entity;
    }

}

// ---------------------------------------------------------------------------
// Where the elements are

TEST (ui_element_keeps_its_distance_to_the_anchor)
{
    const Ui_Element corner { .anchor_min = { 1.f, 1.f }, .anchor_max = { 1.f, 1.f }, .pivot = { 1.f, 1.f }, .position = { -10.f, -20.f }, .size = { 100.f, 50.f } };

    const Ui_Rect rect = place_element (corner, { { 0.f, 0.f }, { 800.f, 600.f } }, 1.f);

    CHECK (same (rect.end (), { 790.f, 580.f }));
    CHECK (same (rect.size,   { 100.f, 50.f }));
}

TEST (ui_element_grows_with_its_parent)
{
    const Ui_Element wide { .anchor_min = { 0.f, 0.f }, .anchor_max = { 1.f, 0.f }, .pivot = { 0.5f, 0.f }, .size = { -20.f, 30.f } };

    const Ui_Rect rect = place_element (wide, { { 100.f, 0.f }, { 400.f, 300.f } }, 1.f);

    CHECK (same (rect.position, { 110.f, 0.f }));
    CHECK (same (rect.size,     { 380.f, 30.f }));
}

TEST (ui_fit_element_is_the_opposite_of_place_element)
{
    const Ui_Rect parent { { 30.f, 40.f }, { 500.f, 300.f } };
    const Ui_Rect wanted { { 90.f, 70.f }, { 210.f, 55.f } };

    for (const Ui_Element & start : { Ui_Element{}, Ui_Element{ .anchor_min = { 0.f, 0.f }, .anchor_max = { 1.f, 1.f }, .pivot = { 0.2f, 1.f } } })
    {
        Ui_Element element = start;
        fit_element (element, wanted, parent, 1.5f);

        const Ui_Rect rect = place_element (element, parent, 1.5f);

        CHECK (same (rect.position, wanted.position));
        CHECK (same (rect.size,     wanted.size));
    }
}

TEST (ui_canvas_fits_any_screen)
{
    Registry     registry;
    const Entity element = make_element (registry, make_canvas (registry), { .size = { 400.f, 200.f } });

    // Half the size, and a screen that is as high as before but narrower.

    const Ui_Screen half   = lay_out_ui (registry, full_hd * 0.5f);
    const Ui_Screen narrow = lay_out_ui (registry, { 960.f, 1080.f });

    CHECK (same (half  .find (element)->rect.size,      { 200.f, 100.f }));
    CHECK (same (narrow.find (element)->rect.size,      { 200.f, 100.f }));
    CHECK (same (narrow.find (element)->rect.center (), { 480.f, 540.f }));
}

TEST (ui_draws_by_canvas_and_then_by_order)
{
    Registry registry;

    const Entity above = make_element (registry, make_canvas (registry, { .order = 5 }));
    const Entity panel = make_element (registry, make_canvas (registry));
    const Entity last  = make_element (registry, panel, { .order = 2 });
    const Entity first = make_element (registry, panel, { .order = 1 });

    const Ui_Screen screen = lay_out_ui (registry, full_hd);

    std::vector< Entity > found;
    for (const Ui_Item & item : screen.items) found.push_back (item.entity);

    CHECK (found == (std::vector< Entity >{ panel, first, last, above }));
}

TEST (ui_hides_what_is_inside_and_multiplies_the_opacity)
{
    Registry registry;

    const Entity canvas = make_canvas  (registry);
    const Entity hidden = make_element (registry, canvas, { .visible = false });
    const Entity lost   = make_element (registry, hidden);
    const Entity dim    = make_element (registry, canvas, { .opacity = 0.5f });
    const Entity dimmer = make_element (registry, dim,    { .opacity = 0.5f });

    const Ui_Screen screen = lay_out_ui (registry, full_hd);

    CHECK (!screen.find (hidden) && !screen.find (lost));
    CHECK (close_to (screen.find (dimmer)->opacity, 0.25f, 1e-5f));

    registry.get< Ui_Canvas >(canvas).visible = false;

    CHECK (lay_out_ui (registry, full_hd).items.empty ());

    // The editor shows what is selected, with everything around it.
    CHECK (lay_out_ui (registry, full_hd, nullptr, lost).find (lost));
}

TEST (ui_list_places_its_children_and_takes_their_length)
{
    Registry registry;

    const Entity list = make_element (registry, make_canvas (registry), { .size = { 300.f, 10.f } });
    registry.add< Ui_List >(list, Ui_List{ .spacing = 10.f, .padding = 20.f });

    const Entity one    = make_element (registry, list, { .size = { 50.f, 40.f } });
    const Entity hidden = make_element (registry, list, { .size = { 50.f, 500.f }, .visible = false });
    const Entity two    = make_element (registry, list, { .size = { 50.f, 60.f } });

    const Ui_Screen screen = lay_out_ui (registry, full_hd);
    const Ui_Rect   box    = screen.find (list)->rect;

    CHECK (!screen.find (hidden));
    CHECK (close_to (box.size.y, 20.f + 40.f + 10.f + 60.f + 20.f, 1e-3f));
    CHECK (same (screen.find (one)->rect.position, box.position + glm::vec2(20.f, 20.f)));
    CHECK (same (screen.find (one)->rect.size,     { 260.f, 40.f }));
    CHECK (same (screen.find (two)->rect.position, box.position + glm::vec2(20.f, 70.f)));
}

TEST (ui_follows_something_of_the_world)
{
    Registry registry;

    const Entity target = registry.create ();
    registry.add< Transform >(target).world = glm::translate (glm::mat4(1.f), { 0.f, 0.f, -5.f });

    const Entity label = make_element (registry, make_canvas (registry));
    registry.add< Ui_Follow >(label, target, glm::vec3(0.f));

    const glm::mat4 ahead  = glm::perspective (1.f, 16.f / 9.f, 0.1f, 100.f);
    const glm::mat4 behind = ahead * glm::rotate (glm::mat4(1.f), 3.14159f, { 0.f, 1.f, 0.f });

    CHECK (same (lay_out_ui (registry, full_hd, &ahead).find (label)->rect.center (), full_hd * 0.5f));
    CHECK (!lay_out_ui (registry, full_hd, &behind).find (label));
}

TEST (ui_with_a_loop_of_parents_ends)
{
    Registry registry;

    const Entity a = make_element (registry, make_canvas (registry));
    const Entity b = make_element (registry, a);
    registry.get< Transform >(a).parent = b;

    CHECK (lay_out_ui (registry, full_hd).items.empty ());
}

// ---------------------------------------------------------------------------
// Using it

TEST (ui_neighbour_is_the_nearest_in_that_direction)
{
    const auto at = [] (Entity entity, float x, float y) { Ui_Item item; item.entity = entity; item.rect = { { x, y }, { 100.f, 40.f } }; return item; };

    const std::vector< Ui_Item > options { at (Entity(1), 0.f, 0.f), at (Entity(2), 0.f, 60.f), at (Entity(3), 0.f, 120.f), at (Entity(4), 150.f, 60.f) };

    CHECK (find_neighbour (options, options[0], { 0.f,  1.f }) == Entity(2));
    CHECK (find_neighbour (options, options[2], { 0.f, -1.f }) == Entity(2));
    CHECK (find_neighbour (options, options[1], { 1.f,  0.f }) == Entity(4));
    CHECK (find_neighbour (options, options[0], { 0.f, -1.f }) == null_entity);
}

TEST (ui_button_does_the_action_when_it_is_released_over_it)
{
    Registry  registry;
    Event_Bus events;
    Input     input;
    Input_Map map;
    map.add ("restart");
    input.set_map (&map);

    Ui_System system (registry, input, events);

    const Entity button = make_button (registry, make_canvas (registry), { 0.f, 0.f }, "restart");

    int clicks = 0;
    events.subscribe< Ui_Clicked >([&] (const Ui_Clicked & event) { if (event.button == button) ++clicks; });

    const auto frame = [&] (const glm::ivec2 & mouse, bool down)
    {
        system.lay_out     (full_hd);
        Input_Tester::next (input, mouse, down);
        system.execute     (0.016f);
        events.dispatch    ();
    };

    frame ({ 960, 540 }, true );
    CHECK (!input.was_pressed ("restart") && input.is_mouse_on_ui ());

    frame ({ 960, 540 }, false);
    CHECK (input.was_pressed ("restart") && clicks == 1);

    frame ({ 960, 540 }, false);
    CHECK (!input.was_pressed ("restart") && input.was_released ("restart"));

    // Pressed over it, and released somewhere else.
    frame ({ 960, 540 }, true );
    frame ({ 10,  10  }, false);
    CHECK (clicks == 1 && !input.is_mouse_on_ui ());

    // Disabled.
    registry.get< Ui_Button >(button).enabled = false;
    frame ({ 960, 540 }, true );
    frame ({ 960, 540 }, false);
    CHECK (clicks == 1);
}

TEST (ui_menu_is_used_with_the_keyboard)
{
    Registry  registry;
    Event_Bus events;
    Input     input;
    Ui_System system (registry, input, events);

    const Entity under  = make_button (registry, make_canvas (registry), { 0.f, 0.f });
    const Entity canvas = make_canvas (registry, { .order = 1, .menu = true });
    const Entity top    = make_button (registry, canvas, { 0.f, -100.f });
    const Entity bottom = make_button (registry, canvas, { 0.f,  100.f });

    std::vector< Entity > clicked;
    events.subscribe< Ui_Clicked >([&] (const Ui_Clicked & event) { clicked.push_back (event.button); });

    const auto frame = [&] (Key key = SDL_SCANCODE_UNKNOWN, float time = 0.3f)
    {
        system.lay_out         (full_hd);
        Input_Tester::next_key (input, key);
        system.execute         (time);
        events.dispatch        ();
    };

    // The key that was down when the menu appeared is not for it.
    frame (SDL_SCANCODE_SPACE, 0.016f);
    CHECK (clicked.empty () && input.is_menu_open ());
    CHECK (registry.get< Ui_Button >(top).focused && !registry.get< Ui_Button >(bottom).focused);

    frame (); frame ();
    frame (SDL_SCANCODE_DOWN);
    CHECK (registry.get< Ui_Button >(bottom).focused);

    frame (SDL_SCANCODE_RETURN);
    CHECK (clicked == std::vector< Entity >{ bottom });

    // What is under the menu is not clicked.
    system.lay_out (full_hd);
    Input_Tester::next (input, { 960, 540 }, true);  system.execute (0.016f);
    Input_Tester::next (input, { 960, 540 }, false); system.execute (0.016f);
    events.dispatch ();
    CHECK (std::ranges::find (clicked, under) == clicked.end ());

    registry.get< Ui_Canvas >(canvas).visible = false;
    frame ();
    CHECK (!input.is_menu_open () && !registry.get< Ui_Button >(bottom).focused);
}

TEST (ui_bar_with_a_button_is_moved_by_the_player)
{
    Registry  registry;
    Event_Bus events;
    Input     input;
    Ui_System system (registry, input, events);

    const Entity slider = make_button (registry, make_canvas (registry), { 0.f, 0.f });     // 200 x 60 in the middle
    registry.add< Ui_Bar >(slider, Ui_Bar{ .value = 0.f, .padding = 0.f });

    float heard = -1.f;
    events.subscribe< Ui_Changed >([&] (const Ui_Changed & event) { heard = event.value; });

    system.lay_out (full_hd);
    Input_Tester::next (input, { 960, 540 }, true); system.execute (0.016f); events.dispatch ();

    CHECK (close_to (registry.get< Ui_Bar >(slider).value, 0.5f, 0.02f));
    CHECK (close_to (heard,                                0.5f, 0.02f));

    // Out of it while it is held: it stops at the end.
    system.lay_out (full_hd);
    Input_Tester::next (input, { 1900, 100 }, true); system.execute (0.016f);

    CHECK (close_to (registry.get< Ui_Bar >(slider).value, 1.f, 1e-5f));
}

// ---------------------------------------------------------------------------
// Text

TEST (utf8_text_is_read_by_characters)
{
    CHECK (from_utf8_text ("a\xC3\xB1\xE2\x82\xAC\xF0\x9F\x98\x80") == U"a\u00F1\u20AC\U0001F600");
    CHECK (from_utf8_text ("\xC3")     == U"\uFFFD");                   // cut
    CHECK (from_utf8_text ("\xFF" "b") == U"\uFFFD" U"b");              // not valid
}

TEST (text_is_measured_wrapped_and_aligned)
{
    const auto font = Font::from_system ();

    if (!font) return;                                                  // a computer without the fonts of Windows

    const Text_Layout one = lay_out_text (*font, "Hello world", 48.f);
    const Text_Layout big = lay_out_text (*font, "Hello world", 96.f);

    CHECK (one.letters.size () == 10);                             // the space has no image
    CHECK (close_to (big.size.x, one.size.x * 2.f, 0.1f));
    CHECK (close_to (big.size.y, one.size.y * 2.f, 0.1f));

    // The second word does not fit.
    const Text_Layout two = lay_out_text (*font, "Hello world", 48.f, one.size.x * 0.7f, 1.f);

    CHECK (close_to (two.size.y, one.size.y * 2.f, 0.1f));
    CHECK (two.size.x < one.size.x * 0.7f);
    CHECK (two.letters[5].position.y > two.letters[0].position.y + font->get_line_height () * 0.5f);

    CHECK (close_to (lay_out_text (*font, "a\nb\n", 48.f).size.y, one.size.y * 3.f, 0.1f));
}

TEST (font_prepared_by_several_threads_is_the_same)
{
    const auto one = Font::from_system (), many = Font::from_system ();

    if (!one) return;

    Job_System jobs (3);
    one ->prepare (nullptr);
    many->prepare (&jobs);

    CHECK (one->get_atlas_height () == many->get_atlas_height ());

    for (const char32_t character : { U'A', U'g', U' ', U'\u00F1' })
    {
        const Font::Glyph a = one->get_glyph (character), b = many->get_glyph (character);
        CHECK (a.advance == b.advance && same (a.size, b.size) && same (a.place, b.place));
    }
}

TEST (file_that_is_not_a_font_is_refused)
{
    bool refused = false;

    try                                 { Font font (std::vector< std::uint8_t >(100, std::uint8_t(7)), "wrong.ttf"); }
    catch (const std::runtime_error & ) { refused = true; }

    CHECK (refused);
}

// ---------------------------------------------------------------------------
// In the editor

TEST (ui_snap_takes_the_nearest_line)
{
    const Ui_Snap snap = find_snap ({ 10.f, 50.f }, { 14.f, 52.f, 200.f }, 7.f);

    CHECK (snap.found);
    CHECK (close_to (snap.offset, 2.f,  1e-5f));
    CHECK (close_to (snap.line,   52.f, 1e-5f));
    CHECK (!find_snap ({ 10.f }, { 40.f }, 7.f).found);
}

TEST (ui_is_saved_with_the_scene)
{
    Registry      registry;
    Event_Bus     events;
    Type_Registry types;
    register_engine_types (types);

    Scene scene (registry, events, types, nullptr);

    const Entity button = make_button (registry, make_canvas (registry, { .order = 3, .menu = true }), { 12.f, -7.f }, "jump");
    registry.add< Ui_Text >(button).text = "Jugar\n\xC2\xA1Ya!";

    const std::string text = scene.to_text ();
    scene.from_text (text);

    int found = 0;

    registry.view< Ui_Button, Ui_Element, Ui_Text >().each ([&] (Entity entity, const Ui_Button & read, const Ui_Element & element, const Ui_Text & label)
    {
        ++found;
        CHECK (read.action == "jump" && same (element.position, { 12.f, -7.f }) && label.text == "Jugar\n\xC2\xA1Ya!");
        CHECK (registry.get< Ui_Canvas >(registry.get< Transform >(entity).parent).menu);
    });

    CHECK (found == 1);
    CHECK (scene.to_text () == text);
}
