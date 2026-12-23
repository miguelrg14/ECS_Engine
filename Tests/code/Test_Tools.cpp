// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Test_Framework.hpp"

#include <components.hpp>
#include <core/Console.hpp>
#include <core/Job_System.hpp>
#include <core/Kernel.hpp>
#include <core/Log.hpp>
#include <core/Log_History.hpp>
#include <core/Profiler.hpp>
#include <editor/Asset_List.hpp>
#include <scene/Scene.hpp>
#include <scene/Type_Registry.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using namespace engine;

namespace
{

    /// Records while it lives, and leaves the profiler as it was.
    struct Recording
    {
        Profiler & profiler = Profiler::get ();

        Recording ()
        {
            profiler.clear ();
            profiler.set_recording (true);
            profiler.new_frame ();
        }

        ~Recording ()
        {
            profiler.set_recording   (false);
            profiler.set_spike_limit (0.f);
            profiler.clear ();
        }

        /// The spans with that name in the last frame, in every lane.
        std::vector< Profiler::Span > find (const std::string & name) const
        {
            std::vector< Profiler::Span > found;

            for (const Profiler::Lane & lane : profiler.get_frames ().back ().lanes)
            {
                for (const Profiler::Span & span : lane.spans) if (name == span.name.data ()) found.push_back (span);
            }

            return found;
        }
    };

    struct Quiet_Log
    {
        Quiet_Log  () { SDL_LogSetAllPriority (SDL_LOG_PRIORITY_CRITICAL); }
        ~Quiet_Log () { SDL_LogResetPriorities (); }
    };

    bool throws (const auto & function)
    {
        try { function (); return false; }
        catch (const std::exception & ) { return true; }
    }

    struct Scene_World
    {
        Registry      registry;
        Event_Bus     events;
        Type_Registry types;
        Scene         scene { registry, events, types };
        Entity        box;

        Scene_World ()
        {
            register_engine_types (types);

            box = registry.create ();
            registry.add< Name         >(box, "Box");
            registry.add< Transform    >(box);
            registry.add< Box_Collider >(box);
        }
    };

}

TEST (profiler_keeps_the_nesting_of_the_scopes)
{
    Recording recording;

    {
        const Profile_Scope outer ("Outer");
        CHECK (std::string("Outer") == Profiler::current_name ());

        const Profile_Scope inner ("Inner");
        CHECK (std::string("Inner") == Profiler::current_name ());
    }

    CHECK (Profiler::current_name () == nullptr);

    recording.profiler.new_frame ();

    CHECK (recording.profiler.get_frames ().size () == 1);

    const auto outer = recording.find ("Outer"), inner = recording.find ("Inner");

    CHECK (outer.size () == 1 && inner.size () == 1);
    CHECK (outer[0].depth == 0 && inner[0].depth == 1);
    CHECK (outer[0].begin <= inner[0].begin && inner[0].end <= outer[0].end);
}

TEST (profiler_records_nothing_while_it_is_stopped)
{
    Recording recording;

    recording.profiler.set_recording (false);
    { const Profile_Scope scope ("Hidden"); }
    recording.profiler.new_frame ();

    CHECK (recording.profiler.get_frames ().empty ());

    // What was left from before does not appear when it starts again.
    recording.profiler.set_recording (true);
    recording.profiler.new_frame ();
    recording.profiler.new_frame ();

    CHECK (recording.profiler.get_frames ().size () == 1);
    CHECK (recording.find ("Hidden").empty ());
}

TEST (profiler_shows_who_helps_with_a_loop)
{
    Job_System jobs (3);
    Recording  recording;

    {
        const Profile_Scope scope ("Loop");

        jobs.parallel_for (8, 1, [] (std::size_t , std::size_t ) { std::this_thread::sleep_for (std::chrono::milliseconds (5)); });
    }

    // A worker writes its part after the caller has gone on.
    std::this_thread::sleep_for (std::chrono::milliseconds (30));

    recording.profiler.new_frame ();

    CHECK (recording.find ("Loop").size () >= 2);
}

TEST (profiler_forgets_the_oldest_frames)
{
    Recording recording;

    for (std::size_t i = 0; i < Profiler::max_frames + 20; ++i) recording.profiler.new_frame ();

    const auto & frames = recording.profiler.get_frames ();

    CHECK (frames.size () == Profiler::max_frames);
    CHECK (frames.back ().number - frames.front ().number == Profiler::max_frames - 1);
}

TEST (profiler_stops_at_a_long_frame)
{
    Recording recording;
    recording.profiler.set_spike_limit (20.f);

    recording.profiler.new_frame ();
    CHECK (recording.profiler.is_recording ());

    std::this_thread::sleep_for (std::chrono::milliseconds (30));
    recording.profiler.new_frame ();

    CHECK (!recording.profiler.is_recording ());
    CHECK (recording.profiler.get_frames ().back ().get_milliseconds () > 20.f);
}

TEST (profiler_accepts_lanes_that_arrive_late)
{
    Recording recording;

    recording.profiler.new_frame ();
    const std::uint64_t number = recording.profiler.get_frame_number ();
    recording.profiler.new_frame ();

    recording.profiler.add_lane (number,        { "GPU", { { "Shadows", 0, 1000, 0 } } });
    recording.profiler.add_lane (number + 1000, { "GPU", {} });             // not there: ignored

    const auto & frames = recording.profiler.get_frames ();

    CHECK (frames[0].lanes.back ().name == "GPU");
    CHECK (std::string("Shadows") == frames[0].lanes.back ().spans[0].name.data ());
    CHECK (frames[1].lanes.empty () || frames[1].lanes.back ().name != "GPU");
}

TEST (profiler_trace_has_every_span)
{
    Recording recording;

    { const Profile_Scope scope ("With \"quotes\""); }
    recording.profiler.new_frame ();

    const std::string trace = recording.profiler.to_trace ();

    CHECK (trace.starts_with ("{\"traceEvents\":["));
    CHECK (trace.find ("With \\\"quotes\\\"") != std::string::npos);
    CHECK (trace.find (",\n]") == std::string::npos);
}

TEST (log_history_groups_the_same_message)
{
    Log_History history;

    history.add (Log_History::Level::info,    "one");
    history.add (Log_History::Level::info,    "one");
    history.add (Log_History::Level::warning, "one");

    const auto entries = history.get_entries ();

    CHECK (entries.size () == 2);
    CHECK (entries[0].count == 2 && entries[1].count == 1);

    for (std::size_t i = 0; i < Log_History::max_entries + 10; ++i) history.add (Log_History::Level::info, std::to_string (i));

    CHECK (history.get_entries ().size () == Log_History::max_entries);
    CHECK (history.get_entries ().back ().text == std::to_string (Log_History::max_entries + 9));
}

TEST (log_history_says_when_each_message_was_written)
{
    Log_History history;

    history.add (Log_History::Level::error, "one");
    history.add (Log_History::Level::info,  "two");

    const std::uint64_t seen = history.get_version ();
    const auto          before = history.get_entries ();

    CHECK (before[0].version < before[1].version && before[1].version == seen);

    history.add (Log_History::Level::info, "two");                              // again: it is new

    CHECK (history.get_entries ()[1].version > seen);
    CHECK (history.get_entries ()[0].version < seen);
}

TEST (log_history_receives_what_the_program_logs)
{
    Log_History history;

    const std::uint64_t before = history.get_version ();
    log_warning ("Tools: this warning belongs to a test (%d)", 7);

    CHECK (history.get_version () != before);
    CHECK (history.get_entries ().back ().level == Log_History::Level::warning);
    CHECK (history.get_entries ().back ().text  == "Tools: this warning belongs to a test (7)");
}

TEST (console_splits_words_and_quotes)
{
    CHECK (Console::split ("  set  \"Follow camera\" x 1 ") == Console::Arguments{ "set", "Follow camera", "x", "1" });
    CHECK (Console::split ("name \"\"") == Console::Arguments{ "name", "" });
    CHECK (Console::split ("   ").empty ());
}

TEST (console_runs_commands_and_survives_their_errors)
{
    const Quiet_Log quiet;

    Console console;
    float   gravity = 0.f;

    console.add ({ "gravity", "<value>", "", [&gravity] (const Console::Arguments & arguments) { gravity = Console::to_float (arguments.at (0)); }, {} });

    CHECK ( console.execute ("gravity -9.8"));
    CHECK (std::abs (gravity + 9.8f) < 1e-5f);

    CHECK (!console.execute ("gravity"));                   // an argument is missing
    CHECK (!console.execute ("gravity strong"));
    CHECK (!console.execute ("antigravity 1"));
    CHECK ( console.execute (""));
    CHECK (std::abs (gravity + 9.8f) < 1e-5f);
}

TEST (console_waits_to_run_what_is_submitted)
{
    Console console;
    int     times = 0;

    console.add ({ "count", "", "", [&] (const Console::Arguments & ) { if (++times == 1) console.submit ("count"); }, {} });

    console.submit ("count");
    CHECK (times == 0);

    console.run_pending ();
    CHECK (times == 1);                                     // the one it has submitted is for the next time

    console.run_pending ();
    CHECK (times == 2);
    CHECK (console.get_history () == std::vector< std::string >{ "count" });
}

TEST (console_completes_commands_and_arguments)
{
    Console console;

    console.add ({ "scene.load", "", "", [] (const Console::Arguments & ) {}, [] { return std::vector< std::string >{ "scenes/arena.json", "scenes/two words.json" }; } });
    console.add ({ "scene.save", "", "", [] (const Console::Arguments & ) {}, {} });

    CHECK (console.complete ("scene.") == std::vector< std::string >{ "scene.load", "scene.save" });
    CHECK (console.complete ("scene.load scenes/a") == std::vector< std::string >{ "scene.load scenes/arena.json" });
    CHECK (console.complete ("scene.load scenes/t") == std::vector< std::string >{ "scene.load \"scenes/two words.json\"" });
    CHECK (console.complete ("scene.save x").empty ());
}

TEST (scene_properties_are_read_and_changed_by_name)
{
    Scene_World world;

    world.scene.set_property (world.box, "Transform.position",    "1 2.5 -3");
    world.scene.set_property (world.box, "Transform.rotation",    "0 90 0");
    world.scene.set_property (world.box, "Box_Collider.is_static", "off");
    world.scene.set_property (world.box, "Name.value",            "Big box");

    const Transform & transform = world.registry.get< Transform >(world.box);

    CHECK (transform.position == glm::vec3(1.f, 2.5f, -3.f));
    CHECK (transform.scale    == glm::vec3(1.f));
    CHECK (std::abs (transform.rotation.y - 0.70710678f) < 1e-4f);
    CHECK (!world.registry.get< Box_Collider >(world.box).is_static);
    CHECK (world.registry.get< Name >(world.box).value == "Big box");

    CHECK (world.scene.get_property (world.box, "Transform.position") == "[1.0,2.5,-3.0]");
    CHECK (world.scene.get_property (world.box, "Name") == "{\"value\":\"Big box\"}");
}

TEST (scene_properties_reject_what_does_not_fit)
{
    Scene_World world;

    CHECK (throws ([&] { world.scene.set_property (world.box, "Transform.position",     "1 2");     }));
    CHECK (throws ([&] { world.scene.set_property (world.box, "Transform.position",     "a b c");   }));
    CHECK (throws ([&] { world.scene.set_property (world.box, "Transform.colour",       "1");       }));
    CHECK (throws ([&] { world.scene.set_property (world.box, "Transform",              "1");       }));
    CHECK (throws ([&] { world.scene.set_property (world.box, "Rigid_Body.mass",        "1");       }));
    CHECK (throws ([&] { world.scene.set_property (world.box, "Box_Collider.is_static", "perhaps"); }));
    CHECK (throws ([&] { static_cast< void >(world.scene.get_property (null_entity, "Transform"));  }));

    CHECK (world.registry.get< Transform >(world.box).position == glm::vec3(0.f));
}

TEST (assets_are_told_apart_by_folder_and_extension)
{
    CHECK (asset_type_of ("textures/wood.PNG")   == Asset_Type::texture);
    CHECK (asset_type_of ("models/Fox.glb")      == Asset_Type::model);
    CHECK (asset_type_of ("scenes/arena.json")   == Asset_Type::scene);
    CHECK (asset_type_of ("prefabs/orb.json")    == Asset_Type::prefab);
    CHECK (asset_type_of ("materials.json")      == Asset_Type::other);
    CHECK (asset_type_of ("models/Umbrella.mtl") == Asset_Type::other);
    CHECK (asset_type_of ("LICENSE")             == Asset_Type::other);

    CHECK (Asset{ "models/Fox.glb",   Asset_Type::model    }.get_name () == "Fox");
    CHECK (Asset{ "light 1.5",        Asset_Type::material }.get_name () == "light 1.5");
}

TEST (assets_are_listed_with_their_folders)
{
    namespace fs = std::filesystem;

    const fs::path folder = "test_assets";

    fs::create_directories (folder / "sounds" / "steps");
    std::ofstream (folder / "sounds" / "steps" / "grass.wav") << "x";
    std::ofstream (folder / "a.png") << "x";

    const std::vector< Asset > assets = list_assets ("test_assets");

    fs::remove_all (folder);

    CHECK (assets == std::vector< Asset >{ { "a.png", Asset_Type::texture }, { "sounds/steps/grass.wav", Asset_Type::sound } });
    CHECK (list_assets ("a folder that does not exist").empty ());
}
