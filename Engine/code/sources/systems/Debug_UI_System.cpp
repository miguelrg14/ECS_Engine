// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "systems/Debug_UI_System.hpp"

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

#include <glm/gtc/matrix_transform.hpp>
#include <glm/vec4.hpp>

namespace engine
{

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

        for (const Entity entity : entities) if (registry.valid (entity) && is_in_selection.insert (entity).second) chosen.push_back (entity);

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
        static_box_material  = make ({ 0.95f, 0.35f, 0.30f });
        dynamic_box_material = make ({ 0.35f, 0.90f, 0.40f });
        trigger_box_material = make ({ 1.00f, 0.85f, 0.20f });
        rigid_box_material   = make ({ 0.35f, 0.65f, 1.00f });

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

        if (!locked && ImGui::IsKeyPressed (ImGuiKey_F1, false)) visible = !visible || (editor && editor->get_mode () == Editor::Mode::editing);

        if (editor && !locked) editor->begin_frame (delta_time);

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

        area = { { screen.Pos.x, screen.Pos.y }, { screen.Size.x, screen.Size.y }, !io.WantCaptureMouse, !io.WantCaptureKeyboard };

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

    void Debug_UI_System::draw_colliders ()
    {
        registry.view< Transform, Box_Collider >().each ([this] (Entity entity, Transform & transform, Box_Collider & collider)
        {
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

        renderer.flush (true);
    }

}
