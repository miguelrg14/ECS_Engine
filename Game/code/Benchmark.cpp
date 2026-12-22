// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Benchmark.hpp"

#include <cmath>

using namespace engine;

namespace
{

    constexpr std::size_t stages[]        = { 0, 1'000, 10'000, 50'000 };
    constexpr int         warm_up_frames  = 60;            // the task timings are moving averages
    constexpr int         measured_frames = 120;

}

Benchmark::Benchmark (Application & given_application)
:
    Task       ("Benchmark", Priority::scripts + 1),      // after the scene has made its meshes
    application(given_application)
{
}

void Benchmark::initialize ()
{
    mesh     = application.get_resources ().mesh ("cube");
    material = std::make_shared< Material >();

    material->shader = application.get_resources ().shader ("lit");
    material->color  = { 0.5f, 0.7f, 0.9f };

    application.get_window   ().set_vsync   (false);
    application.get_debug_ui ().set_visible (false);

    file.open ("benchmark.csv");
    file << "cubes,frame_ms,draw_calls,culled,system,system_ms\n";
}

void Benchmark::execute (float delta_time)
{
    if (++frame <= warm_up_frames) return;

    total += double(delta_time);

    for (const Kernel::Task_Timing & timing : application.get_kernel ().get_task_timings ())
    {
        task_totals[timing.task->get_name ()] += double(timing.milliseconds);
    }

    if (frame < warm_up_frames + measured_frames) return;

    report ();

    if (++stage == std::size (stages)) { --stage; application.quit (); return; }

    grow_to (stages[stage]);

    task_totals.clear ();
    total = 0.0;
    frame = 0;
}

void Benchmark::grow_to (std::size_t count)
{
    Registry & registry = application.get_registry ();

    for (; cubes < count; ++cubes)
    {
        // Rows of 100 that move away from the camera, stacked in layers of 100 x 100.
        const auto column = float(cubes % 100), row = float(cubes / 100 % 100), layer = float(cubes / 10'000);

        const Entity cube = registry.create ();

        Transform & transform = registry.add< Transform >(cube);
        transform.position = { (column - 49.5f) * 0.8f, 0.6f + layer * 0.8f, -16.f - row * 0.8f };
        transform.scale    = glm::vec3(0.5f);

        registry.add< Mesh_Renderer >(cube, mesh, material);
        registry.add< Velocity      >(cube, glm::vec3(0.f), glm::vec3(1.f, 0.5f, 0.2f));
    }
}

void Benchmark::report ()
{
    const Renderer & renderer = application.get_renderer ();

    const double frame_ms = total / measured_frames * 1000.0;

    log_info ("Benchmark: %zu cubes, %.2f ms per frame, %u draw calls, %u culled",
              cubes, frame_ms, renderer.get_draw_calls (), renderer.get_culled ());

    for (const auto & [system, milliseconds] : task_totals)
    {
        file << cubes << ',' << frame_ms << ',' << renderer.get_draw_calls () << ',' << renderer.get_culled () << ','
             << system << ',' << milliseconds / measured_frames << '\n';
    }

    file.flush ();
}
