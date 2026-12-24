// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "animation/Animation_Graph.hpp"

#include <algorithm>

namespace engine
{

    namespace
    {

        using Graph = Animation_Graph;

        template< typename List >
        bool has_name (const List & list, const std::string & name)
        {
            return std::ranges::any_of (list, [&name] (const auto & each) { return each.name == name; });
        }

        std::string joined (const std::vector< Animation_Clip > & clips)
        {
            std::string all;

            for (const Animation_Clip & clip : clips) all += (all.empty () ? "" : ", ") + clip.name;

            return all.empty () ? "none" : all;
        }

        /// The states that can be reached from the first one.
        std::vector< bool > reached (const Graph::Layer & layer)
        {
            std::vector< bool > seen (layer.states.size (), false);

            const auto reach = [&] (const std::string & name)
            {
                bool is_new = false;

                for (std::size_t i = 0; i < layer.states.size (); ++i)
                {
                    if (layer.states[i].name == name && !seen[i]) seen[i] = is_new = true;
                }

                return is_new;
            };

            reach (layer.first);

            for (bool more = true; more; )
            {
                more = false;

                for (const Graph::Transition & transition : layer.transitions)
                {
                    bool from_seen = transition.from.empty ();

                    for (std::size_t i = 0; i < layer.states.size (); ++i) if (layer.states[i].name == transition.from) from_seen = seen[i];

                    if (from_seen && reach (transition.to)) more = true;
                }
            }

            return seen;
        }

    }

    Animation_Graph make_graph (const std::string & model_path, const Model & model)
    {
        Graph graph;
        graph.model = model_path;

        Graph::State state { .name = "Start" };

        if (!model.clips.empty ()) state.clips = { { .clip = model.clips.front ().name } };

        graph.layers = { { .name = "Body", .first = state.name, .states = { state } } };

        return graph;
    }

    std::vector< Graph_Problem > find_problems (const Animation_Graph & graph, const Model * model)
    {
        std::vector< Graph_Problem > problems;

        const auto missing_parameter = [&] (const std::string & name, const std::string & where, int layer, int state, int transition)
        {
            if (!name.empty () && !has_name (graph.parameters, name)) problems.push_back ({ layer, state, transition, where + ": there is no parameter '" + name + "'" });
        };

        const auto missing_bone = [&] (const std::string & name, const std::string & where, int layer)
        {
            if (model && !name.empty () && find_node (model->skeleton, name) < 0) problems.push_back ({ layer, -1, -1, where + ": the model has no bone '" + name + "'" });
        };

        for (std::size_t l = 0; l < graph.layers.size (); ++l)
        {
            const Graph::Layer & layer = graph.layers[l];
            const int            at    = int(l);

            if (layer.states.empty ())                      problems.push_back ({ at, -1, -1, layer.name + ": it has no state" });
            else if (!has_name (layer.states, layer.first)) problems.push_back ({ at, -1, -1, layer.name + ": there is no state '" + layer.first + "' to begin with" });

            missing_parameter (layer.weight_parameter, layer.name, at, -1, -1);

            for (const std::string & bone : layer.bones) missing_bone (bone, layer.name, at);

            const std::vector< bool > seen = reached (layer);

            for (std::size_t s = 0; s < layer.states.size (); ++s)
            {
                const Graph::State & state = layer.states[s];
                const std::string    where = layer.name + " > " + state.name;
                const int            index = int(s);

                for (std::size_t o = 0; o < s; ++o)
                {
                    if (layer.states[o].name == state.name) problems.push_back ({ at, index, -1, layer.name + ": two states are called '" + state.name + "'" });
                }

                if (!seen[s] && has_name (layer.states, layer.first)) problems.push_back ({ at, index, -1, layer.name + ": nothing leads to '" + state.name + "'" });

                missing_parameter (state.parameter,       where, at, index, -1);
                missing_parameter (state.speed_parameter, where, at, index, -1);

                if (state.clips.size () > 1 && state.parameter.empty ()) problems.push_back ({ at, index, -1, where + ": no parameter chooses between its clips" });

                for (std::size_t c = 0; c < state.clips.size (); ++c)
                {
                    if (model && !model->find_clip (state.clips[c].clip))
                    {
                        problems.push_back ({ at, index, -1, where + ": the model has no clip '" + state.clips[c].clip + "'. It has: " + joined (model->clips) });
                    }

                    for (std::size_t o = 0; o < c; ++o)
                    {
                        if (state.clips[o].at == state.clips[c].at) problems.push_back ({ at, index, -1, where + ": two clips have the same place" });
                    }
                }
            }

            for (std::size_t t = 0; t < layer.transitions.size (); ++t)
            {
                const Graph::Transition & transition = layer.transitions[t];
                const std::string         where      = (transition.from.empty () ? "Any state" : transition.from) + " to " + transition.to;
                const int                 index      = int(t);

                for (const std::string * end : { &transition.from, &transition.to })
                {
                    const bool is_any = end == &transition.from && end->empty ();

                    if (!is_any && !has_name (layer.states, *end)) problems.push_back ({ at, -1, index, where + ": there is no state '" + *end + "'" });
                }

                for (const Graph::Condition & condition : transition.conditions)
                {
                    if (condition.parameter.empty ()) problems.push_back ({ at, -1, index, where + ": a condition has no parameter" });

                    missing_parameter (condition.parameter, where, at, -1, index);
                }
            }
        }

        for (const Graph::Event & event : graph.events)
        {
            if (model && !model->find_clip (event.clip)) problems.push_back ({ -1, -1, -1, "Event '" + event.name + "': the model has no clip '" + event.clip + "'" });
        }

        for (const std::string & bone : graph.body.feet) missing_bone (bone, "Feet", -1);
        for (const std::string & bone : graph.body.look) missing_bone (bone, "Look", -1);

        missing_bone (graph.body.left_hand,  "Left hand",  -1);
        missing_bone (graph.body.right_hand, "Right hand", -1);

        return problems;
    }

    std::string free_name (const std::vector< std::string > & taken, const std::string & name)
    {
        std::string wanted = name;

        for (int number = 2; std::ranges::find (taken, wanted) != taken.end (); ++number) wanted = name + ' ' + std::to_string (number);

        return wanted;
    }

    void rename_state (Animation_Graph & graph, std::size_t layer, const std::string & from, const std::string & to)
    {
        Graph::Layer & changed = graph.layers.at (layer);

        if (from == to || to.empty () || has_name (changed.states, to)) return;

        for (Graph::State      & state      : changed.states     ) if (state.name == from) state.name = to;
        for (Graph::Transition & transition : changed.transitions)
        {
            if (transition.from == from) transition.from = to;
            if (transition.to   == from) transition.to   = to;
        }

        if (changed.first == from) changed.first = to;
    }

    void remove_state (Animation_Graph & graph, std::size_t layer, const std::string & name)
    {
        Graph::Layer & changed = graph.layers.at (layer);

        std::erase_if (changed.states,      [&name] (const Graph::State      & state     ) { return state.name == name; });
        std::erase_if (changed.transitions, [&name] (const Graph::Transition & transition) { return transition.from == name || transition.to == name; });

        if (changed.first == name) changed.first = changed.states.empty () ? "" : changed.states.front ().name;
    }

    void rename_parameter (Animation_Graph & graph, const std::string & from, const std::string & to)
    {
        if (from == to || to.empty () || has_name (graph.parameters, to)) return;

        const auto change = [&] (std::string & name) { if (name == from) name = to; };

        for (Graph::Parameter & parameter : graph.parameters) change (parameter.name);

        for (Graph::Layer & layer : graph.layers)
        {
            change (layer.weight_parameter);

            for (Graph::State      & state      : layer.states     ) { change (state.parameter); change (state.speed_parameter); }
            for (Graph::Transition & transition : layer.transitions) for (Graph::Condition & condition : transition.conditions) change (condition.parameter);
        }
    }

    void remove_parameter (Animation_Graph & graph, const std::string & name)
    {
        std::erase_if (graph.parameters, [&name] (const Graph::Parameter & parameter) { return parameter.name == name; });

        const auto forget = [&] (std::string & used) { if (used == name) used.clear (); };

        for (Graph::Layer & layer : graph.layers)
        {
            forget (layer.weight_parameter);

            for (Graph::State & state : layer.states) { forget (state.parameter); forget (state.speed_parameter); }

            for (Graph::Transition & transition : layer.transitions)
            {
                // The condition goes away, not the arrow.
                std::erase_if (transition.conditions, [&name] (const Graph::Condition & condition) { return condition.parameter == name; });
            }
        }
    }

}
