// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include <condition_variable>
#include <cstddef>
#include <deque>
#include <exception>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <thread>
#include <type_traits>
#include <vector>

namespace engine
{

    /// Threads that share the work of the frame.
    ///
    /// parallel_for splits a loop between the workers and the thread that calls it, and
    /// returns when it is finished. It can be called from inside another one: the caller
    /// always works on its own loop, so it ends even if every worker is busy.
    ///
    /// run is for slow work that nobody waits for this frame, such as reading files. Loops
    /// go first.
    class Job_System
    {
    public:

        using Loop_Body = std::function< void (std::size_t begin, std::size_t end) >;

    private:

        struct Loop;

        struct Background_Task
        {
            const char             * name;
            std::function< void () > run;
        };

        std::vector< std::thread >           workers;
        std::vector< Loop * >                loops;            // with pieces left to take
        std::deque< Background_Task >        tasks;
        std::mutex                           mutex;            // protects loops, tasks, stopping and the users of a loop
        std::condition_variable              work_added;
        std::condition_variable              loop_finished;
        bool                                 stopping = false;

    public:

        /// 0: one worker per hardware thread, minus the one that calls.
        explicit Job_System (unsigned worker_count = 0);

        /// Waits for what is being run and discards the tasks that have not started.
       ~Job_System ();

        Job_System (const Job_System & ) = delete;
        Job_System & operator = (const Job_System & ) = delete;

    public:

        /// Calls body (begin, end) with pieces of [0, count) of at most `grain` elements, from
        /// several threads at once and in any order. A loop that fits in one piece runs here.
        /// If a piece throws, the first exception is thrown again here.
        void parallel_for (std::size_t count, std::size_t grain, const Loop_Body & body);

        /// Runs function () in a worker, some time from now. The name, a literal, is for the profiler.
        template< typename Function >
        auto run (Function function, const char * name = "Background task") -> std::future< std::invoke_result_t< Function > >
        {
            // std::function needs something that can be copied.
            auto task   = std::make_shared< std::packaged_task< std::invoke_result_t< Function > () > >(std::move(function));
            auto result = task->get_future ();

            add_task ({ name, [task] { (*task) (); } });

            return result;
        }

        unsigned get_worker_count () const { return unsigned(workers.size ()); }

    private:

        void add_task  (Background_Task task);
        void work      (unsigned number);
        void work_on   (Loop & loop);
    };

}
