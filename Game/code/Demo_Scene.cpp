// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Demo_Scene.hpp"

#include "Game_Components.hpp"
#include "Game_Events.hpp"
#include "Game_Types.hpp"

#include <imgui.h>

#include <algorithm>
#include <cstdio>
#include <random>

using namespace engine;

Demo_Scene::Demo_Scene (Application & given_application)
:
    Task       ("Demo_Scene", Priority::scripts),
    application(given_application)
{
}

void Demo_Scene::initialize ()
{
    register_game_types (application.get_types ());

    Resource_Manager & resources = application.get_resources ();

    resources.load_materials ("materials.json");

    for (const glm::vec3 & color : { glm::vec3(0.90f, 0.35f, 0.30f), glm::vec3(0.95f, 0.70f, 0.25f), glm::vec3(0.40f, 0.75f, 0.40f),
                                     glm::vec3(0.30f, 0.60f, 0.90f), glm::vec3(0.65f, 0.45f, 0.85f), glm::vec3(0.85f, 0.85f, 0.85f) })
    {
        auto material    = std::make_shared< Material >();
        material->shader = resources.shader ("lit");
        material->color  = color;
        crowd_materials.push_back (std::move(material));
    }

    // Handles change every time a scene is loaded: look them up again.

    loaded_subscription = application.get_events ().subscribe< Scene_Loaded >([this] (const Scene_Loaded & ) { find_entities (); });

    application.get_scene ().load ("scenes/arena.json");

    // A listener outside the player: logs hard landings, without touching the player's code.

    landed_subscription = application.get_events ().subscribe< Landed >([] (const Landed & event)
    {
        if (event.impact_speed > 9.f) log_info ("Demo_Scene: hard landing at %.1f units/s", double(event.impact_speed));
    });

    add_debug_ui ();

    log_info ("Demo_Scene: %zu entities. Collect the 5 orbs before time runs out, avoid the drones, knock the tower down. "
              "WASD = move, Space = jump, Shift = run, right mouse = orbit, wheel = zoom, R = restart, "
              "Tab = fly camera, F1 = debug tools, F2 = editor, C = 1000 cubes, L = light, T (hold) = time of day, F = fog, X = wireframe, V = vsync, M = mute, Esc = quit",
              application.get_registry ().alive_count ());
}

void Demo_Scene::find_entities ()
{
    const Scene & scene = application.get_scene ();

    follow_camera = scene.find ("Follow camera");
    fly_camera    = scene.find ("Fly camera");
    light_pivot   = scene.find ("Light pivot");
    sun           = scene.find ("Sun");
    game          = scene.find ("Game");

    crowd.clear ();
}

void Demo_Scene::execute (float delta_time)
{
    handle_input (delta_time);

    title_timer += delta_time;

    if (title_timer >= 0.25f)
    {
        title_timer = 0.f;
        update_title ();
    }
}

void Demo_Scene::finalize ()
{
    application.get_events ().unsubscribe (landed_subscription);
    application.get_events ().unsubscribe (loaded_subscription);
    application.get_window ().set_mouse_captured (false);
}

void Demo_Scene::switch_camera ()
{
    Registry & registry = application.get_registry ();

    Camera_Component & follow = registry.get< Camera_Component >(follow_camera);
    Camera_Component & fly    = registry.get< Camera_Component >(fly_camera);

    if (follow.active)
    {
        // The fly camera starts where the follow camera is, looking the same way.
        registry.get< Transform >(fly_camera) = registry.get< Transform >(follow_camera);
    }

    follow.active = !follow.active;
    fly   .active = !fly.active;

    application.get_window ().set_mouse_captured (false);

    log_info ("Demo_Scene: %s camera", follow.active ? "follow" : "fly");
}

void Demo_Scene::toggle_crowd ()
{
    Registry & registry = application.get_registry ();

    if (!crowd.empty ())
    {
        for (Entity entity : crowd) registry.destroy (entity);

        log_info ("Demo_Scene: removed %zu cubes, %zu entities left", crowd.size (), registry.alive_count ());
        crowd.clear ();
        return;
    }

    auto cube_mesh = application.get_resources ().mesh ("cube");

    std::mt19937 random (1234);         // fixed seed: the same field every time
    std::uniform_real_distribution< float > spin (-2.f, 2.f);

    // 40 x 25 grid north of the arena.

    for (int row = 0; row < 25; ++row)
    {
        for (int column = 0; column < 40; ++column)
        {
            const Entity entity = registry.create ();

            registry.add< Name          >(entity, "Crowd cube");
            registry.add< Transient     >(entity);
            registry.add< Mesh_Renderer >(entity, cube_mesh, crowd_materials[std::size_t(row * 40 + column) % crowd_materials.size ()]);

            Transform & transform = registry.add< Transform >(entity);
            transform.position = { -19.5f + float(column), 0.6f, -16.f - float(row) };
            transform.scale    = glm::vec3(0.5f);

            registry.add< Velocity >(entity, glm::vec3(0.f), glm::vec3(spin (random), spin (random), spin (random)));

            crowd.push_back (entity);
        }
    }

    log_info ("Demo_Scene: added %zu cubes, %zu entities", crowd.size (), registry.alive_count ());
}

void Demo_Scene::handle_input (float delta_time)
{
    const Input & input    = application.get_input    ();
    Window      & window   = application.get_window   ();
    Registry    & registry = application.get_registry ();

    if (input.was_key_pressed (SDL_SCANCODE_ESCAPE)) application.quit ();
    if (!application.get_editor ().is_playing ()) return;          // the same keys belong to the editor

    if (input.was_key_pressed (SDL_SCANCODE_TAB))    switch_camera ();
    if (input.was_key_pressed (SDL_SCANCODE_C))      toggle_crowd ();
    if (input.was_key_pressed (SDL_SCANCODE_M))      application.get_audio ().set_muted (!application.get_audio ().is_muted ());
    if (input.was_key_pressed (SDL_SCANCODE_V))      window.set_vsync (!window.is_vsync ());

    if (input.was_key_pressed (SDL_SCANCODE_F))
    {
        Fog & fog = application.get_render_system ().get_environment ().fog;
        fog.enabled = !fog.enabled;
    }

    if (input.is_key_down (SDL_SCANCODE_T) && registry.valid (sun))
    {
        // A whole day in 20 seconds. The sky, its light and the shadows follow the sun by themselves.
        Transform & transform = registry.get< Transform >(sun);
        transform.rotation = glm::normalize (glm::angleAxis (glm::radians (18.f) * delta_time, glm::normalize (glm::vec3(-0.8f, 0.f, 0.6f))) * transform.rotation);
    }

    if (input.was_key_pressed (SDL_SCANCODE_L))
    {
        // Pausing the light is just removing its pivot's Velocity (and adding it back).
        if (registry.has< Velocity >(light_pivot)) registry.remove< Velocity >(light_pivot);
        else                                       registry.add< Velocity >(light_pivot, glm::vec3(0.f), glm::vec3(0.f, 0.4f, 0.f));
    }

    if (input.was_key_pressed (SDL_SCANCODE_X))
    {
        Render_System & render = application.get_render_system ();
        render.set_wireframe (!render.is_wireframe ());
    }
}

void Demo_Scene::update_title ()
{
    const float fps = application.get_kernel ().get_fps ();

    char title[96];
    std::snprintf (title, sizeof(title), "ECS Engine  |  %.0f FPS  |  %zu entities", double(fps), application.get_registry ().alive_count ());

    application.get_window ().set_title (title);
}

void Demo_Scene::add_debug_ui ()
{
    Debug_UI_System & debug_ui = application.get_debug_ui ();

    // The game adds its own commands to the console.
    application.get_console ().add ({ "sun", "<height> [direction]", "Moves the sun, in degrees over the horizon", [this] (const Console::Arguments & arguments)
    {
        if (!application.get_registry ().valid (sun)) return;

        const float height    = Console::to_float (arguments.at (0));
        const float direction = arguments.size () > 1 ? Console::to_float (arguments[1]) : 35.f;

        application.get_registry ().get< Transform >(sun).rotation = glm::quat (glm::radians (glm::vec3(-height, direction, 0.f)));
    }, {} });

    // The HUD is an overlay: drawn every frame, also with the debug tools hidden.
    debug_ui.add_overlay ([this] { draw_hud (); });

    // The game's own component appears in the inspector like the engine's.
    debug_ui.add_inspector< Game_State >("Game State", [] (Game_State & state)
    {
        ImGui::Text ("Orbs  %d / %d", state.collected, state.total);
        ImGui::SliderFloat ("Time limit", &state.time_limit, 10.f, 300.f, "%.0f s");
        ImGui::Text ("Elapsed  %.1f s", double(state.elapsed));
        ImGui::Text ("Round  %s", state.round == Round::playing ? "playing" : state.round == Round::won ? "won" : "lost");
    });
}

void Demo_Scene::draw_hud ()
{
    if (application.get_editor ().get_mode () == Editor::Mode::editing || !application.get_registry ().valid (game)) return;

    const Game_State & state   = application.get_registry ().get< Game_State >(game);
    const ImVec2       display = ImGui::GetIO ().DisplaySize;

    ImGui::SetNextWindowPos      ({ display.x * 0.5f, 12.f }, ImGuiCond_Always, { 0.5f, 0.f });
    ImGui::SetNextWindowBgAlpha  (0.55f);

    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize
                                 | ImGuiWindowFlags_NoInputs     | ImGuiWindowFlags_NoSavedSettings
                                 | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;

    if (ImGui::Begin ("HUD", nullptr, flags))
    {
        ImGui::PushFont (nullptr, ImGui::GetStyle ().FontSizeBase * 1.6f);

        switch (state.round)
        {
            case Round::playing:
            {
                const float left = std::max (state.time_limit - state.elapsed, 0.f);

                ImGui::Text ("Orbs  %d / %d", state.collected, state.total);
                ImGui::SameLine (0.f, 40.f);
                ImGui::TextColored (left < 15.f ? ImVec4(1.f, 0.4f, 0.3f, 1.f) : ImVec4(1.f, 1.f, 1.f, 1.f), "%.0f s", double(left));

                if (state.invulnerable > 0.f)
                {
                    ImGui::TextColored ({ 1.f, 0.45f, 0.35f, 1.f }, "Caught by a drone!");
                }
                break;
            }

            case Round::won:
                ImGui::TextColored ({ 0.5f, 1.f, 0.5f, 1.f }, "All orbs in %.1f s!", double(state.elapsed));
                ImGui::TextUnformatted ("Press R to play again");
                break;

            case Round::lost:
                ImGui::TextColored ({ 1.f, 0.5f, 0.4f, 1.f }, "Time is up  (%d / %d orbs)", state.collected, state.total);
                ImGui::TextUnformatted ("Press R to try again");
                break;
        }

        ImGui::PopFont ();

        if (application.get_input ().has_gamepad ()) ImGui::TextDisabled ("Left stick move  A jump  Right stick orbit  Start restart");
        else                                         ImGui::TextDisabled ("WASD move  Space jump  Right mouse orbit  R restart  F1 tools  F2 editor");
    }

    ImGui::End ();
}
