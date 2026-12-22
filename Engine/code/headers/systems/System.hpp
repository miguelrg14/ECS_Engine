// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "core/Task.hpp"
#include "ecs/Registry.hpp"

#include <cstddef>
#include <string>

namespace engine
{

    /// A task that works on the entities of a registry. Systems hold no entity
    /// data of their own: each frame they read and write components through views.
    class System : public Task
    {
    protected:

        Registry & registry;

    public:

        System (std::string given_name, int given_priority, Registry & given_registry)
        :
            Task    (std::move(given_name), given_priority),
            registry(given_registry)
        {
        }

    protected:

        /// Declaring what it touches is a promise: the system must not use any other component,
        /// nor create, destroy, add or remove (see Task::complete).
        template< typename ... Ts > void reads  () { access.exclusive = false; (access.reads .push_back (detail::component_id< Ts >()), ...); }
        template< typename ... Ts > void writes () { access.exclusive = false; (access.writes.push_back (detail::component_id< Ts >()), ...); }

        /// registry.view< Ts... >().each () shared between threads, `grain` entities at a time.
        /// The function can only write to the entity it visits.
        template< typename ... Ts, typename Function >
        void parallel_each (std::size_t grain, const Function & function)
        {
            const auto view = registry.view< Ts... >();

            parallel_for (view.size_hint (), grain, [&] (std::size_t begin, std::size_t end) { view.each_in (begin, end, function); });
        }
    };

}
