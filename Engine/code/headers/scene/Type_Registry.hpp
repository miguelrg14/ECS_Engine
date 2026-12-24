// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "Archive.hpp"
#include "ecs/Registry.hpp"
#include "scripting/Script.hpp"

#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <stdexcept>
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
            std::function< void (Registry &, Entity, Archive &) >     state {};             // see with_state
        };

        struct Script_Type
        {
            std::string                                  name;
            std::type_index                              type;
            std::function< std::unique_ptr< Script > () > make;
            std::function< void (Script &, Archive &) >   visit;
        };

        /// Describes the values of an event to an archive.
        using Event_Visit = std::function< void (Archive &) >;

        /// An event that can be heard and published by name.
        struct Event_Type
        {
            std::string name;

            /// `heard` is called with each one that arrives, with what describes it.
            std::function< Subscription (Event_Bus &, std::function< void (const Event_Visit &) > heard) > subscribe;

            /// Queues one with the values that are read from the archive.
            std::function< void (Event_Bus &, Archive & values) > publish;

            /// Shows the fields that it has, without sending anything.
            std::function< void (Archive &) > describe;
        };

    private:

        struct Script_Files
        {
            std::string                                                       extension;
            std::function< std::unique_ptr< Script > (const std::string &) >  make;
            std::function< void (Script &, Archive &) >                       visit;
            std::function< std::string (const std::string &) >                find;
        };

        std::vector< Component_Type > component_types;
        std::vector< Script_Type    > script_types;
        std::vector< Event_Type     > event_types;
        Script_Files                  script_files;

        // One for each file or unknown name that has been asked for. A map does not move them.
        mutable std::map< std::string, Script_Type > file_types;
        mutable std::map< std::string, Script_Type > kept_types;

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

        /// What a component has that is not saved, but that scripts read or write: speeds, contacts...
        /// The component has to be registered. Throws std::runtime_error if it is not.
        template< typename T >
        void with_state (const std::string & name, void (* describe) (Archive &, T &))
        {
            const auto found = std::ranges::find (component_types, name, &Component_Type::name);

            if (found == component_types.end ()) throw std::runtime_error ("Types: there is no component " + name);

            found->state = [describe] (Registry & registry, Entity entity, Archive & archive) { describe (archive, registry.get< T >(entity)); };
        }

        /// An event needs a free function reflect (Archive &, T &) and a default constructor.
        template< typename T >
        void event (std::string name)
        {
            event_types.push_back
            ({
                std::move(name),
                [] (Event_Bus & events, std::function< void (const Event_Visit &) > heard)
                {
                    return events.subscribe< T >([heard = std::move(heard)] (const T & sent)
                    {
                        T copy = sent;                      // reflect takes it to write in it too
                        heard ([&copy] (Archive & archive) { reflect (archive, copy); });
                    });
                },
                [] (Event_Bus & events, Archive & values)
                {
                    T sent {};
                    reflect (values, sent);
                    events.publish (std::move(sent));
                },
                [] (Archive & archive)
                {
                    T empty {};
                    reflect (archive, empty);
                }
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

        /// Scripts that are files: their type is the path. `make` creates one, `visit` describes it and
        /// `find` says where a moved file is now.
        void set_script_files (std::string extension, std::function< std::unique_ptr< Script > (const std::string &) > make,
                               std::function< void (Script &, Archive &) > visit, std::function< std::string (const std::string &) > find = {});

        /// The type of a script that nobody knows: its fields are kept as they were, so saving loses nothing.
        const Script_Type & kept_script (const std::string & name) const;

        const std::vector< Component_Type > & components () const { return component_types; }
        const std::vector< Script_Type    > & scripts    () const { return script_types;    }
        const std::vector< Event_Type     > & events     () const { return event_types;     }

        /// nullptr when no type has that name.
        const Event_Type     * find_event     (const std::string & name) const;
        const Component_Type * find_component (const std::string & name) const;
        const Script_Type    * find_script    (const std::string & name) const;
        const Script_Type    * find_script    (const Script & script)    const;

    private:

        const Script_Type & file_script (const std::string & file) const;
    };

    /// Transform, Mesh_Renderer, Box_Collider... every component of the engine.
    void register_engine_types (Type_Registry & types);

}
