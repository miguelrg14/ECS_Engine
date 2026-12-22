// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "systems/Transform_System.hpp"

#include "components/Transform.hpp"

#include <algorithm>
#include <cstddef>

namespace engine
{

    Transform_System::Transform_System (Registry & given_registry)
    :
        System ("Transform_System", Priority::transform, given_registry)
    {
        writes< Transform >();
    }

    void Transform_System::execute (float )
    {
        update ();
    }

    void Transform_System::update ()
    {
        ++frame;

        if (frame == 0) { stamps.assign (stamps.size (), 0); frame = 1; }     // wrapped around

        broken_chains = 0;

        constexpr std::size_t grain = 1024;

        const auto        view  = registry.view< Transform >();
        const std::size_t count = view.size_hint ();

        children.resize ((count + grain - 1) / grain);

        // The threads write to different elements of the stamps, which cannot grow meanwhile.
        stamps.resize (std::max (stamps.size (), registry.slot_count ()), 0);

        parallel_for (count, grain, [&] (std::size_t begin, std::size_t end)
        {
            // Without threads there is a single piece, with everything.
            std::vector< Entity > & with_parent = children[begin / grain];
            with_parent.clear ();

            view.each_in (begin, end, [&] (Entity entity, Transform & transform)
            {
                if (has_parent (entity, transform)) { with_parent.push_back (entity); return; }

                transform.world = transform.get_local_matrix ();
                stamps[entity::index_of (entity)] = frame;
            });

            // Lists of a previous frame that this piece covers.
            for (std::size_t i = begin / grain + 1; i * grain < end; ++i) children[i].clear ();
        });

        for (const std::vector< Entity > & list : children) for (const Entity entity : list) compute (entity, 0);
    }

    bool Transform_System::has_parent (Entity entity, const Transform & transform) const
    {
        return transform.parent != null_entity
            && transform.parent != entity
            && registry.valid (transform.parent)
            && registry.has< Transform >(transform.parent);
    }

    const glm::mat4 & Transform_System::compute (Entity entity, int depth)
    {
        Transform & transform = registry.get< Transform >(entity);

        const std::uint32_t index = entity::index_of (entity);

        if (stamps[index] == frame) return transform.world;

        // Mark before recursing: a cycle that comes back here stops at the check above.
        stamps[index] = frame;

        const glm::mat4 local = transform.get_local_matrix ();

        const bool is_child = has_parent (entity, transform);

        if (is_child && depth < max_depth)
        {
            // Copy: compute() on the parent returns a reference into the same pool.
            const glm::mat4 parent_world = compute (transform.parent, depth + 1);

            transform.world = parent_world * local;
        }
        else
        {
            if (is_child) ++broken_chains;

            transform.world = local;
        }

        return transform.world;
    }

}
