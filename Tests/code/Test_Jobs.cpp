// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Test_Framework.hpp"

#include <components/Transform.hpp>
#include <components/Velocity.hpp>
#include <core/Job_System.hpp>
#include <core/Kernel.hpp>
#include <ecs/Registry.hpp>
#include <systems/System.hpp>
#include <systems/Transform_System.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <numeric>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using namespace engine;

namespace
{

    struct Health { int value; };

    /// Runs what it is given and writes down in which thread. `partner` is another task it
    /// waits for a moment: only possible if both run at the same time.
    class Probe final : public System
    {
    public:

        std::atomic< bool >   started = false;
        bool                  met     = false;
        const Probe         * partner = nullptr;
        std::thread::id       thread;
        std::vector< int >  * order   = nullptr;
        int                   number  = 0;
        Kernel              * to_stop = nullptr;

        Probe (int given_number, int given_priority, Registry & world) : System ("Probe", given_priority, world), number(given_number) {}

        template< typename ... Ts > void will_read  () { reads < Ts... >(); }
        template< typename ... Ts > void will_write () { writes< Ts... >(); }

        void execute (float ) override
        {
            started = true;
            thread  = std::this_thread::get_id ();

            const auto limit = std::chrono::steady_clock::now () + std::chrono::milliseconds (200);

            while (partner && !met && std::chrono::steady_clock::now () < limit) met = partner->started;
        }

        void complete () override
        {
            if (order)   order->push_back (number);
            if (to_stop) to_stop->stop ();
        }
    };

}

TEST (parallel_for_visits_every_element_once)
{
    Job_System jobs (4);

    for (const std::size_t count : { 0, 1, 7, 64, 1000, 100'000 })
    {
        std::vector< int > visits (count, 0);

        jobs.parallel_for (count, 16, [&] (std::size_t begin, std::size_t end) { for (std::size_t i = begin; i < end; ++i) ++visits[i]; });

        CHECK (std::ranges::all_of (visits, [] (int times) { return times == 1; }));
    }
}

TEST (parallel_for_can_be_nested_and_repeated)
{
    Job_System jobs (3);

    for (int repetition = 0; repetition < 300; ++repetition)
    {
        std::atomic< int > total = 0;

        jobs.parallel_for (8, 1, [&] (std::size_t , std::size_t )
        {
            jobs.parallel_for (40, 4, [&] (std::size_t begin, std::size_t end) { total += int(end - begin); });
        });

        CHECK (total == 320);
    }
}

TEST (parallel_for_gives_back_the_exception)
{
    Job_System jobs (4);
    std::string message;

    try
    {
        jobs.parallel_for (1000, 1, [] (std::size_t begin, std::size_t ) { if (begin == 500) throw std::runtime_error ("half way"); });
    }
    catch (const std::runtime_error & error) { message = error.what (); }

    CHECK (message == "half way");

    std::atomic< int > total = 0;
    jobs.parallel_for (100, 1, [&] (std::size_t , std::size_t ) { ++total; });
    CHECK (total == 100);                               // still works
}

TEST (run_returns_the_result_and_loops_do_not_wait_for_it)
{
    std::atomic< bool > release = false;
    std::atomic< int >  total   = 0;

    Job_System jobs (1);

    auto slow = jobs.run ([&release] { while (!release) std::this_thread::yield (); return 42; });

    // The only worker is busy: the caller does the loop alone.
    jobs.parallel_for (100, 1, [&] (std::size_t , std::size_t ) { ++total; });
    CHECK (total == 100);

    release = true;
    CHECK (slow.get () == 42);
}

TEST (tasks_that_do_not_share_data_run_at_the_same_time)
{
    Job_System jobs (2);
    Registry   registry;
    Kernel     kernel;
    kernel.set_jobs (jobs);

    Probe movement (1, 10, registry), health (2, 20, registry);
    movement.will_write< Transform >(); movement.will_read< Velocity >();
    health  .will_write< Health    >(); health  .will_read< Velocity >();

    movement.partner = &health;
    health  .partner = &movement;
    health  .to_stop = &kernel;

    kernel.add (movement);
    kernel.add (health);
    kernel.run ();

    CHECK (movement.met && health.met);
}

TEST (tasks_that_share_data_or_are_exclusive_keep_their_order)
{
    Job_System jobs (4);
    Registry   registry;
    Kernel     kernel;
    kernel.set_jobs (jobs);

    std::vector< int > order;

    Probe writer (1, 10, registry), reader (2, 20, registry), alone (3, 30, registry), last (4, 40, registry);
    writer.will_write< Transform >();
    reader.will_read < Transform >();
    last  .will_read < Transform >();

    for (Probe * probe : { &writer, &reader, &alone, &last }) { probe->order = &order; kernel.add (*probe); }

    writer.partner = &reader;                           // it will wait for nothing
    last  .to_stop = &kernel;

    kernel.run ();

    CHECK (!writer.met);
    CHECK ((order == std::vector< int >{ 1, 2, 3, 4 }));
    CHECK (alone.thread == std::this_thread::get_id ());
}

TEST (transforms_are_the_same_with_threads)
{
    Registry   registry;
    Job_System jobs (4);
    Kernel     kernel;
    kernel.set_jobs (jobs);

    // Chains of three, with the children created before and after their parents.
    std::vector< Entity > entities;
    for (int i = 0; i < 9000; ++i) entities.push_back (registry.create ());

    for (int i = 0; i < 9000; ++i)
    {
        Transform & transform = registry.add< Transform >(entities[std::size_t(8999 - i)]);
        transform.position = { 1.f, float(i % 7), 0.f };
    }

    for (std::size_t i = 0; i < 9000; i += 3)
    {
        registry.get< Transform >(entities[i    ]).parent = entities[i + 1];
        registry.get< Transform >(entities[i + 1]).parent = entities[i + 2];
    }

    Transform_System serial (registry), parallel (registry);

    serial.update ();
    std::vector< glm::mat4 > expected;
    for (const Entity entity : entities) { expected.push_back (registry.get< Transform >(entity).world); registry.get< Transform >(entity).world = glm::mat4(0.f); }

    kernel.add (parallel);
    parallel.update ();

    bool equal = true;
    for (std::size_t i = 0; i < entities.size (); ++i) equal = equal && registry.get< Transform >(entities[i]).world == expected[i];

    CHECK (equal);
    CHECK (expected[0][3].x == 3.f);
}
