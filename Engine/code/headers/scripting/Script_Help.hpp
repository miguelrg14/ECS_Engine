// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace engine
{

    class Type_Registry;

    /// One thing that a script can use. The table of them is the only description there is: the help
    /// window of the editor and the completion of code editors are made from it, and a test checks it
    /// against what Lua really has.
    struct Script_Help
    {
        enum class Group { callbacks, object, transform, vectors, rotations, input, world, components, events, time, physics, sound, animation, fields, files, other };

        Group        group;
        const char * name;              // "find", "input.is_down", "self:after", "object.name", "vec:length"
        const char * takes;             // "seconds: number, pitch?: number", as LuaLS writes it; nullptr: not a function
        const char * gives;             // the type that it returns, or that it is; "" if none
        const char * sentence;
        const char * example;

        /// As it is written: "self:after (seconds, action)".
        std::string signature () const;
    };

    struct Script_Help_Group
    {
        Script_Help::Group group;
        const char       * name;
        const char       * about;
    };

    const std::vector< Script_Help >       & get_script_help   ();

    /// In the order in which they are read.
    const std::vector< Script_Help_Group > & get_script_groups ();

    /// The table and the components, as annotations that the Lua language server (LuaLS) reads.
    std::string make_script_annotations (const Type_Registry & types);

    /// Writes `.genesis/engine.lua` in the folder of a project, and `.luarc.json` if it has none, so
    /// that code editors complete the names. Only what changes is written. False if it could not.
    bool write_script_support (const std::filesystem::path & project, const Type_Registry & types);

}
