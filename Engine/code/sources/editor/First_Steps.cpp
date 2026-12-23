// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "editor/First_Steps.hpp"

#include <algorithm>

namespace engine
{

    const First_Step_Info & get_info (First_Step step)
    {
        static const First_Step_Info steps[std::size_t(First_Step::count)]
        {
            { "look_around", "Look around",        "Hold the right button over the scene and move with W, A, S and D.", Icon::eye,     Tint::teal,   ""             },
            { "move_object", "Move an object",     "Click an object and drag one of its arrows.",                       Icon::move,    Tint::orange, ""             },
            { "play",        "Play the scene",     "Try the game inside the editor. Stop brings the scene back.",       Icon::play,    Tint::green,  "game.play"    },
            { "palette",     "Search everything",  "Every action, object and asset is one search away.",                Icon::search,  Tint::blue,   "view.palette" },
            { "folder",      "Make a folder",      "Folders keep the objects of a scene in order.",                     Icon::folder,  Tint::yellow, "edit.new_folder"  },
            { "theme",       "Choose your colours","Pick a theme, or make your own from one colour.",                   Icon::palette, Tint::pink,   ""             },
            { "save",        "Save the scene",     "What is saved is what the game will have.",                         Icon::save,    Tint::violet, "file.save"    },
        };

        return steps[std::size_t(step)];
    }

    bool First_Steps::complete (First_Step step)
    {
        if (is_done (step)) return false;

        done.emplace_back (get_info (step).id);

        return true;
    }

    bool First_Steps::is_done (First_Step step) const
    {
        return std::ranges::find (done, get_info (step).id) != done.end ();
    }

    std::size_t First_Steps::count_done () const
    {
        std::size_t count = 0;

        for (int step = 0; step < int(First_Step::count); ++step) count += is_done (First_Step(step)) ? 1u : 0u;

        return count;
    }

}
