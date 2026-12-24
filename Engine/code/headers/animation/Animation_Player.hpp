// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "animation/Animation_Graph.hpp"

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace engine
{

    /// A graph with the clips and bones of one model already found. Shared by all who use both.
    struct Graph_Binding;                                   // in sources/animation/Graph_Binding.hpp

    std::shared_ptr< const Graph_Binding > bind_graph (std::shared_ptr< const Animation_Graph > graph, std::shared_ptr< const Model > model);

    /// Where one character is in its graph. Each state keeps a phase from 0 to 1 instead of
    /// seconds: a blend moves all its clips with the same one, so the feet stay in step.
    class Animation_Player
    {
    public:

        /// The state of one layer.
        struct Moment
        {
            int         state        = -1;
            std::string name;                               // of the state, to find it in a changed graph
            double      progress     = 0.0;                 // clips played since the state was entered
            float       phase        = 0.f;
            int         from         = -1;                  // the state that is being left
            std::string from_name;
            double      from_progress = 0.0;
            float       fade         = 1.f;                 // 1: the state only
            float       fade_seconds = 0.f;
            Pose        frozen;                             // left in the middle of another fade
            float       frozen_cover = 0.f;
            bool        fresh        = true;                // just entered: an event at its start is still due
            std::string asked;                              // by play (), for the next update
            float       asked_fade   = 0.f;
        };

        /// An event of a clip that has gone by, and the state that was playing it.
        struct Told { std::string name, state; };

    private:

        /// A parameter; for a trigger, `value` is the seconds that it is still waiting.
        struct Value { std::string name; float value = 0.f; };

        std::vector< Value  > values;
        std::vector< Moment > moments;

        const Animation_Graph * source  = nullptr;
        unsigned                version = 0;
        const Model           * posed   = nullptr;

    public:

        /// How long a trigger waits for a transition that uses it.
        static constexpr float trigger_seconds = 0.5f;

        /// A number or a toggle; for a trigger, anything but 0 fires it. Throws std::runtime_error
        /// if the graph has no such parameter.
        void  set (const Animation_Graph & graph, const std::string & name, float value);

        /// 1 for a trigger that is waiting. Throws like set.
        float get (const Animation_Graph & graph, const std::string & name) const;

        /// Goes to a state, of the first layer that has it, in the next update. Throws if none has it.
        void  play (const Animation_Graph & graph, const std::string & state, float fade);

        /// Empty before the first update.
        const std::string & get_state (const Animation_Graph & graph, std::size_t layer = 0) const;

        /// Adds to `events` the ones that have gone by.
        void advance   (const Graph_Binding & binding, float delta_time, std::vector< Told > & events);

        void make_pose (const Graph_Binding & binding, Pose & pose) const;

        const std::vector< Moment > & get_moments () const { return moments; }

        /// For a preview: moves a layer to a part of its state.
        void set_phase (std::size_t layer, float phase);
    };

}
