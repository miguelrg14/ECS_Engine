// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Layout_Text.hpp"

#include <charconv>
#include <cstdint>
#include <map>

namespace engine
{

    namespace
    {

        /// The number written as "name0x0000000A" in a line. False if it is not there or is not a number.
        bool read_id (std::string_view line, std::string_view name, std::uint32_t & id)
        {
            const std::size_t place = line.find (name);

            if (place == std::string_view::npos) return false;

            const char * const from = line.data () + place + name.size ();

            return std::from_chars (from, line.data () + line.size (), id, 16).ec == std::errc ();
        }

        struct Node
        {
            unsigned children = 0;
            bool     is_split = false;
        };

    }

    std::string find_layout_problem (std::string_view text)
    {
        std::map< std::uint32_t, Node > nodes;

        bool in_docking = false, has_docking = false, has_editor = false;

        for (std::size_t start = 0; start < text.size ();)
        {
            std::size_t end = text.find ('\n', start);
            if (end == std::string_view::npos) end = text.size ();

            std::string_view line = text.substr (start, end - start);
            start = end + 1;

            while (!line.empty () && (line.back  () == '\r' || line.back  () == ' ')) line.remove_suffix (1);
            while (!line.empty () && (line.front () == ' '))                          line.remove_prefix (1);

            if (line.empty ()) continue;

            if (line.front () == '[')
            {
                in_docking   = line == "[Docking][Data]";
                has_docking |= in_docking;
                has_editor  |= line == "[Editor][Window]";
                continue;
            }

            if (!in_docking) continue;

            Node          node;
            std::uint32_t id = 0, parent = 0;

            if (!line.starts_with ("DockSpace") && !line.starts_with ("DockNode")) return "a line of the docked windows is not one of them";
            if (!read_id (line, " ID=0x", id) || !id)                              return "a place for windows has no number";

            node.is_split = line.find (" Split=X") != std::string_view::npos || line.find (" Split=Y") != std::string_view::npos;

            if (line.find ("Parent=") != std::string_view::npos)
            {
                if (!read_id (line, " Parent=0x", parent) || !nodes.contains (parent)) return "a place for windows is inside one that is not there";

                ++nodes[parent].children;
            }

            if (!nodes.emplace (id, node).second) return "two places for windows have the same number";
        }

        if (!has_docking) return "it has no docked windows";
        if (!has_editor)  return "it is not a layout of this editor";

        for (const auto & [id, node] : nodes)
        {
            if (node.children != 0 && (node.children != 2 || !node.is_split)) return "a place for windows is not cut in two";
        }

        return {};
    }

}
