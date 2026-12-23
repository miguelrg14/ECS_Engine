// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "systems/Debug_UI_System.hpp"

#include "Physics_Shapes.hpp"

#include "components.hpp"
#include "core/Window.hpp"
#include "editor/Editor.hpp"
#include "editor/Workspace.hpp"
#include "renderer/Material.hpp"
#include "renderer/Mesh.hpp"
#include "renderer/Render_Command.hpp"
#include "renderer/Renderer.hpp"
#include "renderer/Shader.hpp"
#include "systems/Collision_System.hpp"
#include "systems/Input_System.hpp"
#include "systems/Render_System.hpp"

#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_impl_sdl2.h>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/vec4.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

namespace engine
{

    namespace
    {

        /// A part of a ball or of a tube with a radius of 1, with few lines.
        std::shared_ptr< Mesh > create_wires (int rows, const std::function< glm::vec2 (float) > & profile)
        {
            constexpr int columns = 16;

            std::vector< Vertex >        vertices;
            std::vector< std::uint32_t > indices;

            for (int row = 0; row <= rows; ++row)
            {
                const glm::vec2 point = profile (float(row) / float(rows));             // how far from the axis, and how high

                for (int column = 0; column <= columns; ++column)
                {
                    const float     around = glm::two_pi< float >() * float(column) / columns;
                    const glm::vec3 place  = { std::sin (around) * point.x, point.y, std::cos (around) * point.x };

                    vertices.push_back ({ place, { 0.f, 1.f, 0.f }, { 0.f, 0.f } });

                    if (row == rows || column == columns) continue;

                    const auto first = std::uint32_t(row * (columns + 1) + column), above = first + columns + 1;
                    indices.insert (indices.end (), { first, first + 1, above, above, first + 1, above + 1 });
                }
            }

            return std::make_shared< Mesh >(vertices, indices);
        }

    }

    namespace
    {

        // Flat colour, for the collider boxes. Uses the same uniform names as the
        // lit shader, so it goes through Renderer::submit like any other material.

        const char * const debug_vertex_shader = R"(
            #version 330 core
            layout(location = 0) in vec3 vertex_position;
            layout(location = 3) in mat4 model_matrix;
            uniform mat4 view_matrix;
            uniform mat4 projection_matrix;
            void main () { gl_Position = projection_matrix * view_matrix * model_matrix * vec4(vertex_position, 1.0); }
        )";

        const char * const debug_fragment_shader = R"(
            #version 330 core
            struct Material { vec3 color; };
            uniform Material material;
            out vec4 fragment_color;
            void main () { fragment_color = vec4(material.color, 1.0); }
        )";

    }

    Debug_UI_System::Debug_UI_System
    (
        Registry & given_registry, Window & given_window,
        Input_System & given_input_system, Renderer & given_renderer, Render_System & given_render_system
    )
    :
        System       ("Debug_UI_System", Priority::debug_ui, given_registry),
        window       (given_window       ),
        input_system (given_input_system ),
        renderer     (given_renderer     ),
        render_system(given_render_system)
    {
    }

    Debug_UI_System::~Debug_UI_System ()
    {
        if (!initialized) return;

        input_system.set_event_filter (nullptr);

        ImGui_ImplOpenGL3_Shutdown ();
        ImGui_ImplSDL2_Shutdown    ();
        ImGui::DestroyContext      ();
    }

    void Debug_UI_System::set_selection (const std::vector< Entity > & entities)
    {
        std::vector< Entity > chosen;                       // `entities` can be the selection itself
        is_in_selection.clear ();

        // A folder is never selected, so deleting, moving and copying know nothing about them.
        for (const Entity entity : entities)
        {
            if (registry.valid (entity) && !registry.has< Scene_Folder >(entity) && is_in_selection.insert (entity).second) chosen.push_back (entity);
        }

        selection = std::move(chosen);
        ++selections;
    }

    void Debug_UI_System::toggle_selected (Entity entity)
    {
        std::vector< Entity > chosen = selection;

        if (!std::erase (chosen, entity)) chosen.push_back (entity);

        set_selection (chosen);
    }

    void Debug_UI_System::initialize ()
    {
        if (initialized) return;

        IMGUI_CHECKVERSION ();
        ImGui::CreateContext ();

        ImGuiIO & io = ImGui::GetIO ();
        io.IniFilename                       = locked ? nullptr : "editor.ini";
        io.ConfigFlags                      |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_DockingEnable | ImGuiConfigFlags_ViewportsEnable;
        io.ConfigWindowsMoveFromTitleBarOnly = true;                    // dragging in the scene does not move it
        io.ConfigDragClickToInputText        = false;

        if (workspace) workspace->initialize ();

        ImGui_ImplSDL2_InitForOpenGL (window.get_handle (), window.get_context ());
        ImGui_ImplOpenGL3_Init       ("#version 330 core");

        // ImGui sees every event first; what is for the tools (typing in a field, clicking
        // a button) does not reach the game.
        input_system.set_event_filter ([this] (const SDL_Event & event)
        {
            using Capture = Input_System::Capture;

            // Files from Windows. Their names are of SDL, which wants them back.
            if (event.type == SDL_DROPFILE || event.type == SDL_DROPTEXT || event.type == SDL_DROPCOMPLETE)
            {
                const bool wanted = workspace && !locked && editor && editor->get_mode () == Editor::Mode::editing;

                if (event.type != SDL_DROPCOMPLETE)
                {
                    if (wanted && event.type == SDL_DROPFILE) dropped.emplace_back (event.drop.file);
                    SDL_free (event.drop.file);
                }
                else if (wanted)
                {
                    // Where the mouse is in the desktop, which is where ImGui places its windows.
                    int x = 0, y = 0;
                    SDL_GetGlobalMouseState (&x, &y);

                    workspace->drop_files (std::exchange (dropped, {}), { float(x), float(y) });
                }
                else dropped.clear ();

                return Capture{ .everything = true };
            }

            if (event.type == SDL_KEYDOWN && event.key.repeat == 0)        last_pressed = Binding{ Binding::Device::key,   int(event.key.keysym.scancode) };
            if (event.type == SDL_MOUSEBUTTONDOWN && event.button.button <= 3) last_pressed = Binding{ Binding::Device::mouse, int(event.button.button) };

            const bool is_main_closed = event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_CLOSE
                                     && event.window.windowID == SDL_GetWindowID (window.get_handle ());

            if (workspace && !locked && (event.type == SDL_QUIT || is_main_closed))
            {
                // It asks first if there are changes to save.
                workspace->quit ();
                return Capture{ .everything = true };
            }

            // The key to the left of the 1, whatever is written on it, opens the console. The letter that
            // it also sends would end in the console.

            const bool is_console_key = (event.type == SDL_KEYDOWN || event.type == SDL_KEYUP) && event.key.keysym.scancode == SDL_SCANCODE_GRAVE;

            if (is_console_key && workspace && !locked)
            {
                if (event.type == SDL_KEYDOWN && event.key.repeat == 0) workspace->toggle_console ();

                skip_text = event.type == SDL_KEYDOWN;
                return Capture{ true, true };
            }

            if (event.type == SDL_TEXTINPUT && skip_text) return Capture{ true, true };

            ImGui_ImplSDL2_ProcessEvent (&event);

            const ImGuiIO & state = ImGui::GetIO ();

            // Inside the editor, the game has the keys and the mouse only while its window has them.
            if (visible) return Capture{ state.WantTextInput || !area.focused, !area.hovered };

            return Capture{ state.WantCaptureKeyboard, state.WantCaptureMouse };
        });

        // Collider boxes.

        auto shader = std::make_shared< Shader >(debug_vertex_shader, debug_fragment_shader, "debug_color");

        auto make = [&shader] (const glm::vec3 & color)
        {
            auto material    = std::make_shared< Material >();
            material->shader = shader;
            material->color  = color;
            return material;
        };

        box_mesh             = Mesh::create_cube ();
        half_ball_mesh       = create_wires (4, [] (float part) { return glm::vec2(std::cos (part * glm::half_pi< float >()), std::sin (part * glm::half_pi< float >())); });
        tube_mesh            = create_wires (1, [] (float part) { return glm::vec2(1.f, part * 2.f - 1.f); });
        static_box_material  = make ({ 0.95f, 0.35f, 0.30f });
        dynamic_box_material = make ({ 0.35f, 0.90f, 0.40f });
        trigger_box_material = make ({ 1.00f, 0.85f, 0.20f });
        rigid_box_material   = make ({ 0.35f, 0.65f, 1.00f });
        joint_material       = make ({ 1.00f, 0.45f, 0.90f });

        render_system.add_pass ([this] { if (show_colliders) draw_colliders (); });

        if (editor) editor->initialize ();

        initialized = true;
    }

    void Debug_UI_System::execute (float delta_time)
    {
        if (workspace) workspace->run_commands ();

        const Gpu_Scope scope (renderer.get_gpu_timer (), "Tools");

        const bool in_window = render_system.get_output ().has_value ();

        if (in_window)
        {
            // The scene is in a texture: the window is empty.
            Render_Command::set_output      (0, int(window.get_width ()), int(window.get_height ()));
            Render_Command::set_clear_color ({ 0.f, 0.f, 0.f, 1.f });
            Render_Command::clear           ();
        }

        ImGuiIO & io = ImGui::GetIO ();

        // While the game has the mouse, its position means nothing.
        if (window.is_mouse_captured ()) io.ConfigFlags |=  (ImGuiConfigFlags_NoMouse | ImGuiConfigFlags_NoMouseCursorChange);
        else                             io.ConfigFlags &= ~(ImGuiConfigFlags_NoMouse | ImGuiConfigFlags_NoMouseCursorChange);

        if (workspace) workspace->begin_frame ();

        ImGui_ImplOpenGL3_NewFrame ();
        ImGui_ImplSDL2_NewFrame    ();
        ImGui::NewFrame            ();

        if (editor    && !locked) editor->begin_frame    (delta_time);
        if (workspace && !locked) workspace->run_actions (delta_time);         // F1 changes `visible` here

        if (visible && workspace && in_window) workspace->draw (delta_time);
        else
        {
            draw_game ();

            // This frame of the scene is already in the window: the editor appears in the next one.
            if (visible && workspace) workspace->prepare_scene ();
        }

        if (editor && !locked) editor->end_frame ();

        ImGui::Render ();
        ImGui_ImplOpenGL3_RenderDrawData (ImGui::GetDrawData ());

        if (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable)
        {
            // The windows that are outside the main one.
            ImGui::UpdatePlatformWindows        ();
            ImGui::RenderPlatformWindowsDefault ();
            SDL_GL_MakeCurrent (window.get_handle (), window.get_context ());
        }

        if (workspace) workspace->end_frame ();

        last_pressed.reset ();
    }

    Ui_Rect Debug_UI_System::get_area_in_window () const
    {
        if (!initialized) return { glm::vec2(0.f), glm::vec2(window.get_width (), window.get_height ()) };

        // The windows of ImGui are placed in the desktop.
        const ImVec2 corner = ImGui::GetMainViewport ()->Pos;

        return { area.position - glm::vec2(corner.x, corner.y), area.size };
    }

    void Debug_UI_System::draw_game ()
    {
        const ImGuiViewport & screen = *ImGui::GetMainViewport ();
        const ImGuiIO       & io     = ImGui::GetIO ();

        area = { { screen.Pos.x, screen.Pos.y }, { screen.Size.x, screen.Size.y }, !io.WantCaptureMouse, !io.WantCaptureKeyboard, window.get_screen_scale () };

        if (const auto & output = render_system.get_output ())
        {
            // The tools have just been hidden: this frame of the scene is still in the texture.
            if (workspace) workspace->draw_last_image ();
            render_system.set_output (std::nullopt);
        }

        ImGui::SetNextWindowPos      (screen.Pos);
        ImGui::SetNextWindowSize     (screen.Size);
        ImGui::SetNextWindowViewport (screen.ID);
        ImGui::PushStyleVar          (ImGuiStyleVar_WindowPadding, { 0.f, 0.f });

        const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings
                                     | ImGuiWindowFlags_NoDocking    | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoFocusOnAppearing;

        ImGui::Begin       ("##game", nullptr, flags);
        ImGui::PopStyleVar ();

        for (auto & overlay : overlays) overlay ();

        ImGui::End ();

        if (workspace) workspace->draw_quick_console ();
    }

    void Debug_UI_System::draw_overlays (const View_Area & where)
    {
        ImGui::SetCursorScreenPos ({ where.position.x, where.position.y });

        ImGui::PushStyleVar (ImGuiStyleVar_WindowPadding, { 0.f, 0.f });

        const ImGuiWindowFlags flags = ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar;

        const bool visible_part = ImGui::BeginChild ("##overlays", { where.size.x, where.size.y }, ImGuiChildFlags_None, flags);

        ImGui::PopStyleVar ();

        if (visible_part) for (auto & overlay : overlays) overlay ();

        ImGui::EndChild ();
    }

    void Debug_UI_System::draw_solid (Entity entity, const Material & material)
    {
        const auto view = registry.has< Character >(entity) ? view_character (registry, entity) : view_collider (registry, entity);
        if (!view) return;

        const Solid   & solid = view->solid;
        const glm::mat4 place = glm::translate (glm::mat4(1.f), to_glm (view->pose.getOrigin ())) * glm::mat4_cast (to_glm (view->pose.getRotation ()));

        if (solid.kind == Solid::Kind::hull || solid.kind == Solid::Kind::mesh)
        {
            const Shape_Collider & collider = registry.get< Shape_Collider >(entity);
            const Mesh_Renderer  * renders  = registry.try_get< Mesh_Renderer >(entity);
            const Mesh           * mesh     = collider.mesh ? collider.mesh.get () : renders ? renders->mesh.get () : nullptr;

            // The centre of a hull is the one of its mesh.
            const glm::vec3 center = solid.kind == Solid::Kind::hull ? solid.geometry->bounds.get_center () : glm::vec3(0.f);

            if (mesh) renderer.submit (*mesh, material, glm::translate (glm::scale (place, solid.scale), -center));
            return;
        }

        const bool  is_flat = solid.kind == Solid::Kind::cylinder;
        const float half    = is_flat ? solid.height * 0.5f : solid.kind == Solid::Kind::capsule ? std::max (solid.height * 0.5f - solid.radius, 0.f) : 0.f;

        for (const float side : { -1.f, 1.f })
        {
            const glm::mat4 end = glm::translate (place, { 0.f, half * side, 0.f });
            renderer.submit (*half_ball_mesh, material, glm::scale (end, { solid.radius, is_flat ? 0.f : solid.radius * side, solid.radius }));
        }

        if (half > 0.f) renderer.submit (*tube_mesh, material, glm::scale (place, { solid.radius, half, solid.radius }));
    }

    void Debug_UI_System::draw_joints ()
    {
        const auto line = [this] (const glm::vec3 & from, const glm::vec3 & to)
        {
            const glm::vec3 way    = to - from;
            const float     length = glm::length (way);
            if (length < 0.001f) return;

            const glm::vec3 up = way / length, side = glm::normalize (glm::cross (up, std::abs (up.y) < 0.9f ? glm::vec3(0.f, 1.f, 0.f) : glm::vec3(1.f, 0.f, 0.f)));

            glm::mat4 model { glm::vec4(side, 0.f), glm::vec4(up, 0.f), glm::vec4(glm::cross (side, up), 0.f), glm::vec4((from + to) * 0.5f, 1.f) };
            renderer.submit (*box_mesh, *joint_material, glm::scale (model, { 0.02f, length, 0.02f }));
        };

        registry.view< Transform, Joint >().each ([&] (Entity entity, const Transform & transform, const Joint & joint)
        {
            if (registry.has< Editor_Hidden >(entity)) return;

            const glm::vec3 center = transform.world[3];
            const glm::vec3 anchor = center + transform.rotation * joint.anchor;            // a body has no parent

            line (center, anchor);
            if (registry.valid (joint.other) && registry.has< Transform >(joint.other)) line (anchor, registry.get< Transform >(joint.other).world[3]);

            if (joint.type == Joint_Type::hinge || joint.type == Joint_Type::slider)
            {
                const glm::vec3 axis = transform.rotation * (glm::length (joint.axis) > 0.f ? glm::normalize (joint.axis) : glm::vec3(0.f, 1.f, 0.f));
                line (anchor - axis * 0.4f, anchor + axis * 0.4f);
            }

            renderer.submit (*half_ball_mesh, *joint_material, glm::scale (glm::translate (glm::mat4(1.f), anchor), glm::vec3( 0.06f)));
            renderer.submit (*half_ball_mesh, *joint_material, glm::scale (glm::translate (glm::mat4(1.f), anchor), glm::vec3(-0.06f)));
        });
    }

    void Debug_UI_System::draw_colliders ()
    {
        registry.view< Transform, Box_Collider >().each ([this] (Entity entity, Transform & transform, Box_Collider & collider)
        {
            if (registry.has< Character >(entity) || registry.has< Editor_Hidden >(entity)) return;

            if (registry.has< Rigid_Body >(entity) && !collider.is_trigger)
            {
                // Simulated with its rotation: drawn with it.
                const Oriented_Box oriented = Collision_System::compute_oriented_box (transform, collider);

                glm::mat4 rotated = glm::translate (glm::mat4(1.f), oriented.center) * glm::mat4(oriented.axes);
                rotated = glm::scale (rotated, oriented.half * 2.f);

                renderer.submit (*box_mesh, *rigid_box_material, rotated);
                return;
            }

            const Aabb box = Collision_System::compute_world_box (transform, collider);

            const glm::mat4 model = glm::scale (glm::translate (glm::mat4(1.f), (box.min + box.max) * 0.5f), box.max - box.min);

            const Material & material = collider.is_trigger ? *trigger_box_material
                                      : collider.is_static  ? *static_box_material
                                      :                       *dynamic_box_material;

            renderer.submit (*box_mesh, material, model);
        });

        registry.view< Transform, Shape_Collider >().each ([this] (Entity entity, const Transform & , const Shape_Collider & collider)
        {
            if (registry.has< Box_Collider >(entity) || registry.has< Character >(entity) || registry.has< Editor_Hidden >(entity)) return;

            draw_solid (entity, collider.is_trigger ? *trigger_box_material : registry.has< Rigid_Body >(entity) ? *rigid_box_material : *static_box_material);
        });

        registry.view< Transform, Character >().each ([this] (Entity entity, const Transform & , const Character & )
        {
            if (!registry.has< Editor_Hidden >(entity)) draw_solid (entity, *dynamic_box_material);
        });

        draw_joints ();

        renderer.flush (true);
    }

}
