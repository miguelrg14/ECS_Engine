// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "core/Kernel.hpp"
#include "core/Log.hpp"
#include "core/Profiler.hpp"

#include <algorithm>
#include <utility>

namespace engine
{

    void Kernel::add (Task & task)
    {
        if (contains (task))
        {
            log_warning ("Kernel: task '%s' is already added", task.get_name ().c_str ());
            return;
        }

        task.jobs = jobs;

        if (running) pending_add.push_back (&task);
        else         insert_sorted (task);
    }

    void Kernel::remove (Task & task)
    {
        if (running)
        {
            pending_remove.push_back (&task);
        }
        else
        {
            std::erase (tasks, &task);
        }
    }

    void Kernel::run ()
    {
        running        = true;
        stop_requested = false;

        for (Task * task : tasks) task->initialize ();

        log_info ("Kernel: running %zu tasks", tasks.size ());

        for (Task * task : tasks)
        {
            log_info ("  %4d  %s", task->get_priority (), task->get_name ().c_str ());
        }

        Profiler::name_thread ("Main");

        frame_timer.reset ();
        fps_timer  .reset ();

        while (!stop_requested)
        {
            Profiler::get ().new_frame ();

            apply_pending ();
            update_timing ();

            task_times.resize (tasks.size (), 0.f);

            const bool simulate = simulation_running || std::exchange (simulation_step, false);

            run_tasks (simulate);

            ++frame_count;
        }

        // Finalize in reverse order: a task never outlives the ones it depends on.

        for (auto task = tasks.rbegin (); task != tasks.rend (); ++task)
        {
            (*task)->finalize ();
        }

        running = false;

        log_info ("Kernel: stopped after %llu frames", static_cast< unsigned long long >(frame_count));
    }

    void Kernel::run_tasks (bool simulate)
    {
        // Priorities still decide the order: a group only takes tasks that follow one another,
        // and ends at the first one that cannot run with those it already has.

        group.clear ();

        for (std::size_t i = 0; i < tasks.size (); ++i)
        {
            if (!simulate && tasks[i]->is_simulation ()) continue;

            const auto conflicts = [&] (std::size_t other) { return tasks[i]->access.conflicts_with (tasks[other]->access); };

            if (!jobs || std::ranges::any_of (group, conflicts)) run_group ();

            group.push_back (i);
        }

        run_group ();
    }

    void Kernel::run_group ()
    {
        const auto run_one = [this] (std::size_t index)
        {
            Timer task_timer;

            {
                const Profile_Scope scope (tasks[index]->get_name ().c_str ());
                tasks[index]->execute (delta_time);
            }

            // Exponential moving average: readable numbers that still react within a second.
            const float milliseconds = task_timer.elapsed_seconds () * 1000.f;
            task_times[index] += (milliseconds - task_times[index]) * 0.05f;
        };

        // One alone always runs in this thread, the only one that can use OpenGL.
        if (group.size () == 1) run_one (group.front ());
        else if (!group.empty ())
        {
            jobs->parallel_for (group.size (), 1, [&] (std::size_t begin, std::size_t end)
            {
                for (std::size_t i = begin; i < end; ++i) run_one (group[i]);
            });
        }

        for (const std::size_t index : group) tasks[index]->complete ();

        group.clear ();
    }

    std::vector< Kernel::Task_Timing > Kernel::get_task_timings () const
    {
        std::vector< Task_Timing > timings;

        for (std::size_t i = 0; i < tasks.size (); ++i)
        {
            timings.push_back ({ tasks[i], i < task_times.size () ? task_times[i] : 0.f });
        }

        return timings;
    }

    void Kernel::insert_sorted (Task & task)
    {
        // upper_bound keeps tasks with the same priority in the order they were added.

        auto position = std::upper_bound
        (
            tasks.begin (), tasks.end (), task.get_priority (),
            [] (int priority, const Task * other) { return priority < other->get_priority (); }
        );

        tasks.insert (position, &task);
    }

    bool Kernel::contains (const Task & task) const
    {
        auto same = [&task] (const Task * other) { return other == &task; };

        return std::ranges::any_of (tasks, same) || std::ranges::any_of (pending_add, same);
    }

    void Kernel::apply_pending ()
    {
        for (Task * task : pending_remove)
        {
            if (std::erase (tasks, task) > 0) task->finalize ();

            std::erase (pending_add, task);
        }

        pending_remove.clear ();

        const bool changed = !pending_add.empty ();

        for (Task * task : pending_add)
        {
            insert_sorted (*task);
            task->initialize ();
        }

        pending_add.clear ();

        if (changed) task_times.assign (tasks.size (), 0.f);
    }

    void Kernel::update_timing ()
    {
        // The best estimate of the coming frame's duration is the last one.

        delta_time = std::min (frame_timer.elapsed_seconds (), max_delta_time);
        frame_timer.reset ();

        // Frames per second averaged over half a second, so the number is readable.

        ++fps_frames;

        const float elapsed = fps_timer.elapsed_seconds ();

        if (elapsed >= 0.5f)
        {
            fps        = float(fps_frames) / elapsed;
            fps_frames = 0;
            fps_timer.reset ();
        }
    }

}
