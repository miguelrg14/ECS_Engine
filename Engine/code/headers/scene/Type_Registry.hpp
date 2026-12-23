// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "Archive.hpp"
#include "ecs/Registry.hpp"
#include "scripting/Script.hpp"

#include <functional>
#include <memory>
#include <string>
#include <typeindex>
#include <typeinfo>
#include <utility>
#include <vector>

namespace engine
{

    /// The component and script types that can be saved, loaded and edited by name.
    /// The engine registers its own; the game adds its types once, at the start:
    ///
    ///     types.component< Game_State  >("Game State");
    ///     types.script   < Player_Controller >("Player_Controller");
    ///
    /// A component needs a free function reflect (Archive &, T &); a script, a public
    /// member reflect (Archive &) and a default constructor.
    class Type_Registry
    {
    public:

        struct Component_Type
        {
            std::string                                               name;
            std::function< bool (const Registry &, Entity) >          has;
            std::function< void (Registry &, Entity) >                add;          // default values; nothing if it is there
            std::function< void (Registry &, Entity) >                remove;
            std::function< void (Registry &, Entity, Archive &) >     visit;
            bool                                                      is_offered = true;    // in the menus of the editor
        };

        struct Script_Type
        {
            std::string                                  name;
            std::type_index                              type;
            std::function< std::unique_ptr< Script > () > make;
            std::function< void (Script &, Archive &) >   visit;
        };

    private:

        std::vector< Component_Type > component_types;
        std::vector< Script_Type    > script_types;

    public:

        /// `is_offered` false for what the editor handles by itself, like the folders.
        template< typename T >
        void component (std::string name, bool is_offered = true)
        {
            component_types.push_back
            ({
                std::move(name),
                [] (const Registry & registry, Entity entity) { return registry.has< T >(entity); },
                [] (Registry & registry, Entity entity) { if (!registry.has< T >(entity)) registry.add< T >(entity); },
                [] (Registry & registry, Entity entity) { registry.remove< T >(entity); },
                [] (Registry & registry, Entity entity, Archive & archive) { reflect (archive, registry.get< T >(entity)); },
                is_offered
            });
        }

        /// Empty structs used as marks have no fields to describe.
        template< typename T >
        void tag (std::string name)
        {
            component_types.push_back
            ({
                std::move(name),
                [] (const Registry & registry, Entity entity) { return registry.has< T >(entity); },
                [] (Registry & registry, Entity entity) { if (!registry.has< T >(entity)) registry.add< T >(entity); },
                [] (Registry & registry, Entity entity) { registry.remove< T >(entity); },
                [] (Registry & , Entity , Archive & ) {}
            });
        }

        template< typename T >
        void script (std::string name)
        {
            script_types.push_back
            ({
                std::move(name), typeid(T),
                [] () -> std::unique_ptr< Script > { return std::make_unique< T >(); },
                [] (Script & script, Archive & archive) { static_cast< T & >(script).reflect (archive); }
            });
        }

        const std::vector< Component_Type > & components () const { return component_types; }
        const std::vector< Script_Type    > & scripts    () const { return script_types;    }

        /// nullptr when no type has that name.
        const Component_Type * find_component (const std::string & name) const;
        const Script_Type    * find_script    (const std::string & name) const;
        const Script_Type    * find_script    (const Script & script)    const;
    };

    /// Transform, Mesh_Renderer, Box_Collider... every component of the engine.
    void register_engine_types (Type_Registry & types);

}
