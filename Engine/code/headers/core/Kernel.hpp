// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "Task.hpp"
#include "Timer.hpp"

#include <cstdint>
#include <vector>

namespace engine
{

    /// Runs the main loop: every frame it executes its tasks in priority order,
    /// passing them the duration of the previous frame.
    ///
    /// Tasks added or removed while the loop runs are applied at the start of the
    /// next frame, so the list never changes while it is being iterated.
    class Kernel
    {
    public:

        struct Task_Timing
        {
            const Task * task;
            float        milliseconds;          // smoothed over recent frames
        };

    private:

        std::vector< Task * > tasks;            // sorted by priority, stable for equal values
        std::vector< float  > task_times;       // parallel to tasks, smoothed milliseconds
        std::vector< Task * > pending_add;
        std::vector< Task * > pending_remove;
        std::vector< std::size_t > group;       // tasks running at the same time

        Job_System * jobs = nullptr;

        bool running        = false;
        bool stop_requested = false;

        bool simulation_running = true;
        bool simulation_step    = false;

        Timer frame_timer;
        float delta_time     = 0.f;
        float max_delta_time = 0.25f;           // avoids huge steps after a breakpoint or a window drag

        Timer         fps_timer;
        unsigned      fps_frames  = 0;
        float         fps         = 0.f;
        std::uint64_t frame_count = 0;

    public:

        /// Lets tasks share their loops between threads and, if their Access allows it, run at
        /// the same time. Call it before adding any.
        void set_jobs (Job_System & given_jobs) { jobs = &given_jobs; }

        void add    (Task & task);
        void remove (Task & task);

        /// Blocks until stop() is called. Calls initialize on every task first
        /// and finalize on every task, in reverse order, at the end.
        void run  ();
        void stop () { stop_requested = true; }

        /// While it is false, the tasks marked with set_simulation are skipped.
        void set_simulation_running (bool value) { simulation_running = value; }

        /// Runs those tasks in the next frame only.
        void step_simulation        ()           { simulation_step = true; }

    public:

        bool          is_simulation_running () const { return simulation_running; }
        bool          is_running      () const { return running;     }
        float         get_delta_time  () const { return delta_time;  }
        float         get_fps         () const { return fps;         }
        std::uint64_t get_frame_count () const { return frame_count; }
        std::size_t   get_task_count  () const { return tasks.size (); }

        /// How long each task took to execute, in order, smoothed over recent frames.
        std::vector< Task_Timing > get_task_timings () const;

        void set_max_delta_time (float seconds) { max_delta_time = seconds; }

    private:

        void run_tasks      (bool simulate);
        void run_group      ();
        void insert_sorted  (Task & task);
        bool contains       (const Task & task) const;
        void apply_pending  ();
        void update_timing  ();
    };

}
