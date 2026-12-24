// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Test_Framework.hpp"

#include <animation/Animation_Player.hpp>
#include <components.hpp>
#include <events/Animation_Events.hpp>
#include <events/Event_Bus.hpp>
#include <resources/Resource_Manager.hpp>
#include <scene/Scene.hpp>
#include <scene/Type_Registry.hpp>
#include <systems/Animation_System.hpp>

#include <SDL_log.h>

#include <glm/gtc/matrix_transform.hpp>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <stdexcept>

using namespace engine;

namespace fs = std::filesystem;

namespace
{

    using Graph = Animation_Graph;

    /// A clip that moves a node along X from `from` to `to`.
    Animation_Clip make_slide (const char * name, float from, float to, float duration, int node = 0)
    {
        return { name, duration, { { node, Animation_Clip::Target::position, false, { 0.f, duration }, { glm::vec4(from, 0.f, 0.f, 0.f), glm::vec4(to, 0.f, 0.f, 0.f) } } } };
    }

    /// A clip that holds a node at X = `at`.
    Animation_Clip make_still (const char * name, float at, int node = 0) { return make_slide (name, at, at, 1.f, node); }

    /// A root with a neck, and a head on the neck.
    std::shared_ptr< Model > make_model ()
    {
        auto model = std::make_shared< Model >();

        Skeleton & skeleton = model->skeleton;

        skeleton.parents      = { -1, 0, 1 };
        skeleton.rest         = Pose (3);
        skeleton.joints       = { 0, 1, 2 };
        skeleton.inverse_bind = std::vector< glm::mat4 >(3, glm::mat4(1.f));
        skeleton.names        = { "root", "neck", "head" };

        model->clips = { make_still ("idle", 1.f), make_still ("walk", 2.f), make_still ("run", 4.f), make_still ("nod", 9.f, 2) };
        return model;
    }

    Graph::Condition greater (const char * name, float value) { return { name, Graph::Test::greater, value }; }
    Graph::Condition fired   (const char * name)              { return { name, Graph::Test::on, 0.f }; }

    /// Rest and Move, chosen by "speed"; Jump with the trigger "jump".
    std::shared_ptr< Graph > make_machine ()
    {
        auto graph = std::make_shared< Graph >();

        graph->parameters = { { "speed" }, { "jump", Graph::Kind::trigger }, { "ready", Graph::Kind::toggle } };

        Graph::Layer body { .name = "Body", .first = "Rest" };

        body.states =
        {
            { .name = "Rest", .clips = { { "idle" } } },
            { .name = "Move", .clips = { { "walk", 1.f }, { "run", 3.f } }, .parameter = "speed" },
            { .name = "Jump", .clips = { { "run" } } },
        };

        body.transitions =
        {
            { .from = "Rest", .to = "Move", .fade = 0.f, .conditions = { greater ("speed", 0.5f) } },
            { .from = "",     .to = "Jump", .fade = 0.f, .conditions = { fired ("jump") } },
        };

        graph->layers = { body };
        return graph;
    }

    /// A player with its graph bound to a model.
    struct Play
    {
        std::shared_ptr< Model > model = make_model ();
        std::shared_ptr< Graph > graph;
        Animation_Player         player;
        std::shared_ptr< const Graph_Binding >  binding;
        std::vector< Animation_Player::Told >   told;
        Pose                                    pose;

        explicit Play (std::shared_ptr< Graph > given) : graph(std::move(given)), binding(bind_graph (graph, model)) {}

        void step (float seconds)
        {
            player.advance   (*binding, seconds, told);
            player.make_pose (*binding, pose);
        }

        float x (std::size_t node = 0) const { return pose[node].position.x; }

        const std::string & state (std::size_t layer = 0) const { return player.get_state (*graph, layer); }
    };

    bool close (float a, float b) { return std::abs (a - b) < 1e-3f; }

    /// The mistakes made on purpose are kept quiet: MSBuild takes a line with "ERROR:" for one of its own.
    struct Quiet
    {
        SDL_LogOutputFunction before      = nullptr;
        void                * before_data = nullptr;

        Quiet ()
        {
            SDL_LogGetOutputFunction (&before, &before_data);
            SDL_LogSetOutputFunction ([] (void * , int, SDL_LogPriority, const char * ) {}, nullptr);
        }

        Quiet (const Quiet & ) = delete;
       ~Quiet () { SDL_LogSetOutputFunction (before, before_data); }
    };

    struct Assets
    {
        fs::path path = fs::temp_directory_path () / ("genesis_graph_" + std::to_string (std::chrono::steady_clock::now ().time_since_epoch ().count ()));

        Assets () { fs::create_directories (path / "animations"); }
       ~Assets () { std::error_code error; fs::remove_all (path, error); }

        void write (const std::string & file, const std::string & text) const { std::ofstream (path / file, std::ios::binary) << text; }

        std::string read (const std::string & file) const
        {
            std::ifstream input (path / file, std::ios::binary);
            return { std::istreambuf_iterator< char >(input), {} };
        }

        std::string root () const { return path.generic_string () + "/"; }
    };

    template< typename Function >
    std::string why (Function && function)
    {
        try                                      { function (); }
        catch (const std::exception & exception) { return exception.what (); }
        return {};
    }

    bool has (const std::string & text, const std::string & part) { return text.find (part) != std::string::npos; }

}

// --------------------------------------------------------------------
// Skeleton

TEST (nodes_keep_the_names_of_the_file)
{
    const Skeleton skeleton = make_model ()->skeleton;

    CHECK (find_node (skeleton, "head") == 2);
    CHECK (find_node (skeleton, "tail") == -1);
    CHECK (find_node (Skeleton{}, "head") == -1);
}

TEST (a_mask_only_moves_its_bones)
{
    Pose pose (3), other (3);
    for (Joint_Pose & joint : other) joint.position.x = 8.f;

    blend (pose, other, 0.5f, { 0.f, 1.f, 0.5f });
    CHECK (pose[0].position.x == 0.f && close (pose[1].position.x, 4.f) && close (pose[2].position.x, 2.f));

    blend (pose, other, 1.f, std::vector< float >{});
    CHECK (close (pose[0].position.x, 8.f));
}

TEST (bones_from_nodes_are_the_same)
{
    const Skeleton skeleton = make_model ()->skeleton;

    Pose pose = skeleton.rest;
    pose[0].position = { 1.f, 2.f, 3.f };
    pose[1].rotation = glm::angleAxis (1.f, glm::vec3(0.f, 0.f, 1.f));
    pose[2].position.x = 1.f;

    std::vector< glm::mat4 > nodes, from_nodes, direct;

    compute_nodes      (skeleton, pose, nodes);
    compute_bones_from (skeleton, nodes, from_nodes);
    compute_bones      (skeleton, pose, direct);

    CHECK (nodes.size () == 3 && from_nodes == direct);
}

// --------------------------------------------------------------------
// The graph and its file

TEST (a_graph_survives_its_file)
{
    const auto graph = make_machine ();
    graph->model      = "models/Fox.glb";
    graph->events     = { { "walk", 0.25f, "step" } };
    graph->body.look  = { "neck", "head" };
    graph->layers[0].states[1].place = { 16.f, 2.f };
    graph->layers[0].transitions[0].after = 2.5f;
    graph->layers.push_back ({ .name = "Head", .bones = { "neck" }, .weight = 0.5f, .first = "Nothing", .states = { { .name = "Nothing", .loops = false } } });

    const std::string text = to_text (*graph);
    const Graph       read = graph_from_text (text);

    CHECK (to_text (read) == text);
    CHECK (read.layers.size () == 2 && read.layers[0].states[1].clips[1].at == 3.f);
    CHECK (read.layers[0].transitions[0].after == 2.5f && read.layers[0].transitions[1].from.empty ());
    CHECK (read.parameters[1].kind == Graph::Kind::trigger && !read.layers[1].states[0].loops);
    CHECK (!has (text, "\"speed_parameter\""));             // what has its usual value is left out
}

TEST (a_newer_graph_says_so)
{
    CHECK (has (why ([] { graph_from_text ("{ \"format\": 2 }"); }), "newer version of the engine (format 2)"));
    CHECK (has (why ([] { graph_from_text ("{ \"entities\": [] }"); }), "not an animation"));
}

TEST (a_broken_graph_says_where)
{
    CHECK (has (why ([] { graph_from_text ("{ \"format\": 1,\n \"layers\": [ }"); }), "line 2"));
    CHECK (has (why ([] { graph_from_text (R"({ "format": 1, "layers": [ { "name": "Body", "states": [ { "name": "A", "speed": "fast" } ] } ] })"); }), "layers[0].states[0].speed"));
    CHECK (has (why ([] { graph_from_text (R"({ "format": 1, "layers": [ { "name": "Body", "transitions": [ { "to": "A", "if": [ { "parameter": "p", "is": "bigger" } ] } ] } ] })"); }), "cannot be 'bigger'"));
    CHECK (has (why ([] { graph_from_text (R"({ "format": 1, "layers": [ {} ] })"); }), "layers[0].name is missing"));
}

TEST (problems_of_a_graph_are_told_in_words)
{
    const auto model = make_model ();
    const auto graph = make_machine ();

    CHECK (find_problems (*graph, model.get ()).empty ());

    graph->layers[0].states[1].clips[0].clip = "Wlak";
    graph->layers[0].states[1].clips[1].at   = 1.f;
    graph->layers[0].states.push_back ({ .name = "Alone" });
    graph->layers[0].transitions[0].conditions[0].parameter = "sped";
    graph->layers[0].bones = { "tail" };

    std::string all;
    for (const Graph_Problem & problem : find_problems (*graph, model.get ())) all += problem.text + '\n';

    CHECK (has (all, "Body > Move: the model has no clip 'Wlak'. It has: idle, walk, run, nod"));
    CHECK (has (all, "Body > Move: two clips have the same place"));
    CHECK (has (all, "Body: nothing leads to 'Alone'"));
    CHECK (has (all, "Rest to Move: there is no parameter 'sped'"));
    CHECK (has (all, "Body: the model has no bone 'tail'"));
}

TEST (renaming_a_state_follows_its_arrows)
{
    const auto graph = make_machine ();

    rename_state (*graph, 0, "Rest", "Idle");

    CHECK (graph->layers[0].first == "Idle" && graph->layers[0].states[0].name == "Idle" && graph->layers[0].transitions[0].from == "Idle");

    rename_state (*graph, 0, "Idle", "Move");               // taken: nothing changes
    CHECK (graph->layers[0].states[0].name == "Idle");

    CHECK (free_name ({ "State", "State 2" }, "State") == "State 3");
}

TEST (renaming_a_parameter_changes_who_uses_it)
{
    const auto graph = make_machine ();
    graph->layers[0].weight_parameter = "speed";

    rename_parameter (*graph, "speed", "pace");

    CHECK (graph->parameters[0].name == "pace" && graph->layers[0].states[1].parameter == "pace" && graph->layers[0].weight_parameter == "pace");
    CHECK (graph->layers[0].transitions[0].conditions[0].parameter == "pace");

    remove_parameter (*graph, "pace");
    CHECK (graph->parameters.size () == 2 && graph->layers[0].transitions[0].conditions.empty () && graph->layers[0].states[1].parameter.empty ());
}

TEST (removing_a_state_takes_its_arrows)
{
    const auto graph = make_machine ();

    remove_state (*graph, 0, "Rest");

    CHECK (graph->layers[0].states.size () == 2 && graph->layers[0].transitions.size () == 1 && graph->layers[0].first == "Move");
}

// --------------------------------------------------------------------
// The player

TEST (a_condition_changes_the_state)
{
    Play play (make_machine ());

    play.step (0.1f);
    CHECK (play.state () == "Rest" && close (play.x (), 1.f));

    play.player.set (*play.graph, "speed", 1.f);
    play.step (0.1f);
    play.step (0.1f);
    CHECK (play.state () == "Move" && close (play.x (), 2.f));

    CHECK (play.player.get (*play.graph, "speed") == 1.f);
    CHECK (has (why ([&] { play.player.set (*play.graph, "sped", 1.f); }), "no parameter 'sped'. It has: speed, jump, ready"));
    CHECK (has (why ([&] { play.player.play (*play.graph, "Fly", 0.f); }), "no state 'Fly'. It has: Rest, Move, Jump"));

    play.player.play (*play.graph, "Jump", 0.f);
    CHECK (play.state () == "Jump");
    play.step (0.1f);
    CHECK (play.state () == "Jump" && close (play.x (), 4.f));
}

TEST (all_the_conditions_are_needed)
{
    const auto graph = make_machine ();
    graph->layers[0].transitions[0].conditions.push_back ({ "ready", Graph::Test::on, 0.f });

    Play play (graph);
    play.player.set (*graph, "speed", 1.f);
    play.step (0.1f);
    CHECK (play.state () == "Rest");

    play.player.set (*graph, "ready", 1.f);
    play.step (0.1f);
    CHECK (play.state () == "Move");
}

TEST (any_state_does_not_go_into_itself)
{
    const auto graph = make_machine ();
    graph->layers[0].transitions = { { .from = "", .to = "Jump", .fade = 0.f, .conditions = { greater ("speed", 0.5f) } } };

    Play play (graph);
    play.player.set (*graph, "speed", 1.f);
    play.step (0.25f);
    play.step (0.25f);
    play.step (0.25f);

    CHECK (play.state () == "Jump" && play.player.get_moments ()[0].progress > 0.4);
}

TEST (a_transition_waits_for_the_clip)
{
    const auto graph = make_machine ();
    graph->layers[0].transitions = { { .from = "Rest", .to = "Jump", .fade = 0.f, .after = 1.5f } };

    Play play (graph);

    play.step (1.4f);
    CHECK (play.state () == "Rest");
    play.step (0.2f);
    CHECK (play.state () == "Jump");
}

TEST (a_trigger_is_used_once)
{
    const auto graph = make_machine ();
    graph->layers[0].transitions.push_back ({ .from = "Jump", .to = "Rest", .fade = 0.f });

    Play play (graph);
    play.step (0.1f);

    play.player.set (*graph, "jump", 1.f);
    CHECK (play.player.get (*graph, "jump") == 1.f);
    play.step (0.01f);
    CHECK (play.state () == "Jump" && play.player.get (*graph, "jump") == 0.f);

    play.step (0.01f);
    play.step (0.01f);
    CHECK (play.state () == "Rest");                        // it does not jump again
}

TEST (a_forgotten_trigger_expires)
{
    const auto graph = make_machine ();
    graph->layers[0].transitions = { { .from = "Move", .to = "Jump", .fade = 0.f, .conditions = { fired ("jump") } },
                                     { .from = "Rest", .to = "Move", .fade = 0.f, .conditions = { greater ("speed", 0.5f) } } };

    Play play (graph);
    play.player.set (*graph, "jump", 1.f);
    play.step (0.6f);

    play.player.set (*graph, "speed", 1.f);
    play.step (0.1f);
    play.step (0.1f);

    CHECK (play.state () == "Move");
}

TEST (clips_of_a_blend_share_the_phase)
{
    const auto graph = make_machine ();
    graph->layers[0].first = "Move";

    Play play (graph);
    play.model->clips[1] = make_slide ("walk", 0.f, 10.f, 1.f);
    play.model->clips[2] = make_slide ("run",  0.f, 20.f, 3.f);
    play.binding = bind_graph (graph, play.model);

    // Half of each: a turn takes two seconds, and both clips are at the same part of theirs.
    play.player.set (*graph, "speed", 2.f);
    play.step (0.5f);

    CHECK (close (play.player.get_moments ()[0].phase, 0.25f));
    CHECK (close (play.x (), 0.5f * 2.5f + 0.5f * 5.f));

    // With an offset the second one is further in.
    graph->layers[0].states[1].clips[1].offset = 0.5f;
    ++graph->version;
    play.binding = bind_graph (graph, play.model);
    play.step (0.f);

    CHECK (close (play.x (), 0.5f * 2.5f + 0.5f * 15.f));
}

TEST (a_blend_outside_its_places_holds_the_ends)
{
    const auto graph = make_machine ();
    graph->layers[0].first = "Move";

    Play play (graph);

    play.player.set (*graph, "speed", -5.f);
    play.step (0.1f);
    CHECK (close (play.x (), 2.f));

    play.player.set (*graph, "speed", 50.f);
    play.step (0.1f);
    CHECK (close (play.x (), 4.f));
}

TEST (an_interrupted_fade_does_not_jump)
{
    const auto graph = make_machine ();
    graph->layers[0].transitions = { { .from = "Rest", .to = "Jump", .fade = 1.f, .conditions = { greater ("speed", 0.5f) } },
                                     { .from = "Jump", .to = "Rest", .fade = 1.f, .conditions = { { "speed", Graph::Test::less, 0.5f } } } };

    Play play (graph);
    play.player.set (*graph, "speed", 1.f);
    play.step (0.1f);
    play.step (0.5f);
    CHECK (close (play.x (), 2.5f));                        // half way from 1 to 4

    play.player.set (*graph, "speed", 0.f);
    play.step (0.f);                                        // turns back in the middle
    CHECK (play.state () == "Rest" && close (play.x (), 2.5f));

    play.step (0.5f);
    CHECK (close (play.x (), 1.75f));                       // half way from what was seen to 1

    play.step (0.6f);
    CHECK (close (play.x (), 1.f));
}

TEST (an_empty_state_lets_the_layer_below_through)
{
    const auto graph = make_machine ();

    graph->parameters.push_back ({ "look", Graph::Kind::trigger });
    graph->layers.push_back ({ .name = "Head", .bones = { "neck" }, .first = "Nothing",
                               .states      = { { .name = "Nothing" }, { .name = "Look", .clips = { { "nod" } } } },
                               .transitions = { { .from = "Nothing", .to = "Look", .fade = 1.f, .conditions = { fired ("look") } } } });

    Play play (graph);
    play.step (0.1f);
    CHECK (close (play.x (0), 1.f) && close (play.x (2), 0.f));

    play.player.set (*graph, "look", 1.f);
    play.step (0.1f);
    play.step (0.5f);
    CHECK (play.state (1) == "Look" && close (play.x (2), 4.5f));       // half covered

    play.step (0.6f);
    CHECK (close (play.x (2), 9.f) && close (play.x (0), 1.f));         // the root is not of the layer
}

TEST (events_fire_once_also_at_the_end_of_the_loop)
{
    const auto graph = make_machine ();
    graph->events = { { "idle", 0.f, "start" }, { "idle", 0.5f, "half" }, { "idle", 0.99f, "end" } };

    Play play (graph);

    // Ten turns cut in uneven pieces: each event ten times, and the one at the start once more.
    int start = 0, half = 0, end = 0;

    for (int i = 0; i < 700; ++i) play.step (1.f / 70.f);
    play.step (0.001f);

    for (const Animation_Player::Told & told : play.told)
    {
        start += told.name == "start";
        half  += told.name == "half";
        end   += told.name == "end";
    }

    CHECK (start == 11 && half == 10 && end == 10);
    CHECK (!play.told.empty () && play.told.front ().name == "start" && play.told.front ().state == "Rest");

    // A step longer than the clip tells each one once.
    play.told.clear ();
    play.step (3.f);
    CHECK (play.told.size () == 3);
}

TEST (only_the_heaviest_clip_tells_its_events)
{
    const auto graph = make_machine ();
    graph->layers[0].first = "Move";
    graph->events = { { "walk", 0.5f, "walk" }, { "run", 0.5f, "run" } };

    Play play (graph);

    play.player.set (*graph, "speed", 1.8f);
    for (int i = 0; i < 10; ++i) play.step (0.1f);
    CHECK (play.told.size () == 1 && play.told[0].name == "walk");

    play.told.clear ();
    play.player.set (*graph, "speed", 2.2f);
    for (int i = 0; i < 10; ++i) play.step (0.1f);
    CHECK (play.told.size () == 1 && play.told[0].name == "run");
}

TEST (a_changed_graph_keeps_the_state_by_name)
{
    const auto graph = make_machine ();

    Play play (graph);
    play.player.set (*graph, "speed", 1.f);
    play.step (0.1f);
    play.step (0.1f);
    CHECK (play.state () == "Move");

    // A state and a parameter before the others: the places change, the names do not.
    graph->layers[0].states.insert (graph->layers[0].states.begin (), { .name = "New" });
    graph->parameters.insert (graph->parameters.begin (), { "new" });
    ++graph->version;
    play.binding = bind_graph (graph, play.model);
    play.step (0.1f);

    CHECK (play.state () == "Move" && play.player.get (*graph, "speed") == 1.f);

    remove_state (*graph, 0, "Move");
    ++graph->version;
    play.binding = bind_graph (graph, play.model);
    play.step (0.1f);

    CHECK (play.state () == graph->layers[0].first);
}

// --------------------------------------------------------------------
// Resources, component and system

TEST (an_old_animator_is_written_as_before)
{
    Type_Registry types;
    register_engine_types (types);

    Registry  registry;
    Event_Bus events;
    Scene     scene (registry, events, types);

    registry.add< Animator >(registry.create ()).clip = "walk";

    const std::string text = scene.to_text ();

    CHECK (has (text, "\"Animator\"") && !has (text, "\"graph\""));
}

TEST (a_scene_keeps_its_graph)
{
    const Assets assets;
    assets.write ("animations/fox.json", to_text (*make_machine ()));

    Type_Registry types;
    register_engine_types (types);

    Resource_Manager resources (assets.root ());
    Registry         registry;
    Event_Bus        events;
    Scene            scene (registry, events, types, &resources);

    scene.from_text (R"({ "entities": [ { "id": 0, "components": { "Animator": { "graph": "animations/fox.json" } } } ] })");

    std::shared_ptr< Animation_Graph > graph;
    registry.view< Animator >().each ([&] (Animator & animator) { graph = animator.graph; });

    CHECK (graph && graph->layers.size () == 1 && graph == resources.animation ("animations/fox.json"));
    CHECK (has (scene.to_text (), "animations/fox.json"));
}

TEST (a_scene_opens_with_a_broken_graph)
{
    const Quiet  quiet;
    const Assets assets;
    assets.write ("animations/bad.json", "{ nonsense");

    Type_Registry types;
    register_engine_types (types);

    Resource_Manager resources (assets.root ());
    Registry         registry;
    Event_Bus        events;
    Scene            scene (registry, events, types, &resources);

    for (const std::string path : { "animations/bad.json", "animations/gone.json" })
    {
        scene.from_text (R"({ "entities": [ { "id": 0, "components": { "Animator": { "graph": ")" + path + R"(" } } } ] })");

        const auto graph = resources.animation (path);

        CHECK (graph->layers.empty () && has (graph->problem, path));
        CHECK (has (scene.to_text (), path));               // the path is not lost
    }
}

TEST (a_broken_graph_is_not_written_over)
{
    const Quiet  quiet;
    const Assets assets;
    const std::string bad = "{ nonsense";
    assets.write ("animations/bad.json", bad);

    Resource_Manager resources (assets.root ());
    resources.animation ("animations/bad.json");
    resources.move_file ("animations/bad.json", "animations/worse.json");

    CHECK (assets.read ("animations/worse.json") == bad);
}

TEST (moving_a_model_changes_the_graphs)
{
    const Assets assets;
    fs::create_directories (assets.path / "models");
    assets.write ("models/Fox.glb", "not read");

    const auto machine = make_machine ();
    machine->model = "models/Fox.glb";
    assets.write ("animations/fox.json", to_text (*machine));

    Resource_Manager resources (assets.root ());
    const auto       graph = resources.animation ("animations/fox.json");

    resources.move_file ("models/Fox.glb", "models/Vixen.glb");
    CHECK (graph->model == "models/Vixen.glb" && has (assets.read ("animations/fox.json"), "models/Vixen.glb"));

    resources.move_file ("animations/fox.json", "animations/vixen.json");
    CHECK (resources.name_of (*graph) == "animations/vixen.json" && resources.animation ("animations/vixen.json") == graph);

    CHECK (!resources.get_paths ().find_problem ("animations/vixen.json", "scenes/vixen.json").empty ());
}

TEST (characters_share_one_binding)
{
    const auto model = make_model ();
    const auto graph = make_machine ();

    Registry         registry;
    Event_Bus        events;
    Animation_System system (registry, events);

    for (int i = 0; i < 3; ++i)
    {
        Animator & animator = registry.add< Animator >(registry.create ());
        animator.model = model;
        animator.graph = graph;
    }

    system.execute (0.1f);

    std::vector< const Graph_Binding * > bindings;
    registry.view< Animator >().each ([&] (Animator & animator) { bindings.push_back (animator.binding.get ()); CHECK (animator.bones.size () == 3); });

    CHECK (bindings.size () == 3 && bindings[0] && bindings[0] == bindings[1] && bindings[1] == bindings[2]);

    // Without a graph it plays its clip, as always.
    registry.view< Animator >().each ([] (Animator & animator) { animator.graph.reset (); animator.clip = "run"; });
    system.execute (0.1f);

    registry.view< Animator >().each ([] (Animator & animator) { CHECK (!animator.binding && close (animator.bones[0][3].x, 4.f)); });
}

TEST (animation_events_are_published)
{
    const auto graph = make_machine ();
    graph->events = { { "idle", 0.5f, "half" } };

    Registry         registry;
    Event_Bus        events;
    Animation_System system (registry, events);

    const Entity entity   = registry.create ();
    Animator   & animator = registry.add< Animator >(entity);
    animator.model = make_model ();
    animator.graph = graph;

    std::vector< Animation_Event > heard;
    events.subscribe< Animation_Event >([&] (const Animation_Event & event) { heard.push_back (event); });

    system.execute  (0.6f);
    system.complete ();
    events.dispatch ();

    CHECK (heard.size () == 1 && heard[0].entity == entity && heard[0].name == "half" && heard[0].state == "Rest");
    CHECK (registry.get< Animator >(entity).told.empty ());
}

/// Not a check: what the poses of a crowd cost. 26 nodes and two clips of 21 tracks, as the fox.
TEST (the_time_of_the_poses_of_a_crowd)
{
    auto model = std::make_shared< Model >();

    Skeleton & skeleton = model->skeleton;

    for (int i = 0; i < 26; ++i) skeleton.parents.push_back (i - 1 >= 0 ? (i - 1) / 2 : -1);

    skeleton.rest         = Pose (26);
    skeleton.inverse_bind = std::vector< glm::mat4 >(24, glm::mat4(1.f));
    for (int i = 0; i < 24; ++i) skeleton.joints.push_back (i + 2);

    for (const char * name : { "walk", "run" })
    {
        Animation_Clip clip { name, 1.f, {} };

        for (int node = 0; node < 21; ++node)
        {
            Animation_Clip::Track track { node, Animation_Clip::Target::rotation, false, {}, {} };

            for (int key = 0; key < 24; ++key)
            {
                const glm::quat turn = glm::angleAxis (0.02f * float(key), glm::vec3(0.f, 1.f, 0.f));

                track.times.push_back (float(key) / 23.f);
                track.values.push_back ({ turn.x, turn.y, turn.z, turn.w });
            }

            clip.tracks.push_back (std::move(track));
        }

        model->clips.push_back (std::move(clip));
    }

    const auto graph = make_machine ();
    graph->layers[0].first = "Move";

    for (const int count : { 1, 100, 500 })
    {
        Registry         registry;
        Event_Bus        events;
        Animation_System system (registry, events);

        for (int i = 0; i < count; ++i)
        {
            Animator & animator = registry.add< Animator >(registry.create ());
            animator.model = model;
            animator.graph = graph;
        }

        system.execute (0.016f);                            // binds and takes its memory

        registry.view< Animator >().each ([&] (Animator & animator) { animator.player.set (*graph, "speed", 2.f); });

        const int  frames = count == 1 ? 1000 : count == 100 ? 20 : 5;
        const auto start  = std::chrono::steady_clock::now ();

        for (int i = 0; i < frames; ++i) system.execute (0.016f);

        const double spent = std::chrono::duration< double, std::micro >(std::chrono::steady_clock::now () - start).count () / frames;

        std::printf ("         poses of %3d characters: %.1f us a frame, in one thread\n", count, spent);
    }
}
