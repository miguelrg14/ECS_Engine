// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Test_Framework.hpp"

#include <editor/First_Steps.hpp>

#include <set>
#include <string>
#include <vector>

using namespace engine;

TEST (a_step_is_completed_only_once)
{
    std::vector< std::string > done;
    First_Steps steps (done);

    CHECK ( steps.complete (First_Step::play));
    CHECK (!steps.complete (First_Step::play));
    CHECK (steps.is_done (First_Step::play));
    CHECK (steps.count_done () == 1);

    steps.reset ();
    CHECK (steps.count_done () == 0);
}

TEST (steps_of_another_version_do_not_count)
{
    std::vector< std::string > done { "fly_to_the_moon", "save" };

    CHECK (First_Steps (done).count_done () == 1);
}

TEST (every_step_has_its_own_name)
{
    std::set< std::string > ids;

    for (int step = 0; step < int(First_Step::count); ++step)
    {
        const First_Step_Info & info = get_info (First_Step(step));

        CHECK (info.id[0] && info.name[0] && info.help[0]);
        ids.insert (info.id);
    }

    CHECK (ids.size () == std::size_t(First_Step::count));
}
