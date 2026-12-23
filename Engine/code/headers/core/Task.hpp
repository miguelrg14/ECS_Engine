// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "Job_System.hpp"

#include <algorithm>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace engine
{

    /// Execution order of the tasks in a frame: lower values run first.
    /// Gaps between values leave room for tasks added later.
    namespace Priority
    {
        inline constexpr int loading   =    5;
        inline constexpr int input     =   10;
        inline constexpr int ui        =   15;     // before the scripts: a button can do what a key does
        inline constexpr int scripts   =   20;
        inline constexpr int movement  =   30;
        inline constexpr int animation =   40;
        inline constexpr int transform =   50;
        inline constexpr int physics   =   52;     // needs this frame's world matrices
        inline constexpr int collision =   55;     // needs this frame's world matrices
        inline constexpr int particles =   57;     // before the events: what they spawn has its world matrix next frame
        inline constexpr int audio     =   58;
        inline constexpr int events    =   60;
        inline constexpr int render    =   90;
        inline constexpr int debug_ui  =  100;
        inline constexpr int present   = 1000;
    }

    /// What a task touches. Two tasks in a row that do not write what the other uses can run at
    /// the same time. By default a task is exclusive: it runs alone, in the main thread.
    struct Access
    {
        bool                       exclusive = true;
        std::vector< std::size_t > reads;                   // component ids
        std::vector< std::size_t > writes;

        bool conflicts_with (const Access & other) const
        {
            const auto share = [] (const std::vector< std::size_t > & a, const std::vector< std::size_t > & b)
            {
                return std::ranges::find_first_of (a, b) != a.end ();
            };

            return exclusive || other.exclusive || share (writes, other.writes) || share (writes, other.reads) || share (reads, other.writes);
        }
    };

    /// Unit of work run by the Kernel once per frame.
    /// The Kernel only holds a pointer: whoever creates a task keeps it alive while it is added.
    class Task
    {
        std::string name;
        int         priority;
        bool        simulation = false;

        friend class Kernel;

        Job_System * jobs = nullptr;                // the Kernel's; null while it is not in one

    protected:

        Access access;

        /// Job_System::parallel_for, or a normal loop without a Kernel (unit tests).
        void parallel_for (std::size_t count, std::size_t grain, const Job_System::Loop_Body & body) const
        {
            if      (jobs)      jobs->parallel_for (count, grain, body);
            else if (count > 0) body (0, count);
        }

        Job_System * get_jobs () const { return jobs; }

    public:

        Task (std::string given_name, int given_priority)
        :
            name    (std::move(given_name)),
            priority(given_priority)
        {
        }

        virtual ~Task () = default;

        Task (const Task & ) = delete;
        Task & operator = (const Task & ) = delete;

    public:

        /// Called once, before the first execute (or when added to a running kernel).
        virtual void initialize () {}

        /// Called every frame with the duration of the previous frame in seconds.
        virtual void execute (float delta_time) = 0;

        /// Called in the main thread after execute, once nothing else is running. A task that is not
        /// exclusive leaves for here what it cannot do at the same time as others: creating and
        /// destroying entities, adding and removing components, publishing events.
        virtual void complete () {}

        /// Called once, after the last execute (or when removed from a running kernel).
        virtual void finalize () {}

    public:

        /// Part of the game world: it stops while the game is paused or being edited.
        bool is_simulation  () const        { return simulation;  }
        void set_simulation (bool value)    { simulation = value; }

        const Access      & get_access   () const { return access;   }
        const std::string & get_name     () const { return name;     }
        int                 get_priority () const { return priority; }
    };

}
