// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "core/Job_System.hpp"

#include "core/Profiler.hpp"

#include <algorithm>
#include <atomic>
#include <string>
#include <utility>

namespace engine
{

    /// Lives in the stack of parallel_for, which does not return while anybody uses it.
    struct Job_System::Loop
    {
        const Loop_Body            & body;
        std::size_t                  count;
        std::size_t                  grain;
        const char                 * name;              // of what the caller is doing, for the profiler
        std::atomic< std::size_t >   next { 0 };        // first element that nobody has taken
        int                          users = 0;         // workers inside work_on
        std::exception_ptr           error;             // the first one
    };

    Job_System::Job_System (unsigned worker_count)
    {
        if (worker_count == 0) worker_count = std::max (std::thread::hardware_concurrency (), 2u) - 1;

        for (unsigned i = 0; i < worker_count; ++i) workers.emplace_back ([this, i] { work (i + 1); });
    }

    Job_System::~Job_System ()
    {
        {
            const std::scoped_lock lock (mutex);
            stopping = true;
        }

        work_added.notify_all ();

        for (std::thread & worker : workers) worker.join ();
    }

    void Job_System::parallel_for (std::size_t count, std::size_t grain, const Loop_Body & body)
    {
        grain = std::max< std::size_t >(grain, 1);

        if (count == 0) return;
        if (count <= grain) { body (0, count); return; }

        Loop loop { body, count, grain, Profiler::current_name () };

        {
            const std::scoped_lock lock (mutex);
            loops.push_back (&loop);
        }

        // Waking a thread is not free: no more than there are pieces.
        const std::size_t helpers = std::min ((count + grain - 1) / grain - 1, workers.size ());

        for (std::size_t i = 0; i < helpers; ++i) work_added.notify_one ();

        work_on (loop);

        std::unique_lock lock (mutex);

        std::erase (loops, &loop);                      // from here on nobody else can enter
        loop_finished.wait (lock, [&loop] { return loop.users == 0; });

        if (loop.error) std::rethrow_exception (loop.error);
    }

    void Job_System::work_on (Loop & loop)
    {
        while (true)
        {
            const std::size_t begin = loop.next.fetch_add (loop.grain);

            if (begin >= loop.count) return;

            try
            {
                loop.body (begin, std::min (begin + loop.grain, loop.count));
            }
            catch (...)
            {
                const std::scoped_lock lock (mutex);

                if (!loop.error) loop.error = std::current_exception ();
                loop.next = loop.count;                 // the rest is not worth doing
            }
        }
    }

    void Job_System::add_task (Background_Task task)
    {
        {
            const std::scoped_lock lock (mutex);
            tasks.push_back (std::move(task));
        }

        work_added.notify_one ();
    }

    void Job_System::work (unsigned number)
    {
        Profiler::name_thread ((number < 10 ? "Worker 0" : "Worker ") + std::to_string (number));

        std::unique_lock lock (mutex);

        while (true)
        {
            work_added.wait (lock, [this] { return stopping || !loops.empty () || !tasks.empty (); });

            if (stopping) return;

            if (!loops.empty ())
            {
                Loop & loop = *loops.back ();           // the innermost one: others may be waiting for it

                ++loop.users;
                lock.unlock ();

                {
                    const Profile_Scope scope (loop.name);
                    work_on (loop);
                }

                lock.lock ();

                std::erase (loops, &loop);              // no pieces left
                if (--loop.users == 0) loop_finished.notify_all ();
            }
            else
            {
                const auto task = std::move(tasks.front ());
                tasks.pop_front ();

                lock.unlock ();

                {
                    const Profile_Scope scope (task.name);
                    task.run ();
                }

                lock.lock ();
            }
        }
    }

}
