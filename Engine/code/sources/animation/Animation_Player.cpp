// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "animation/Animation_Player.hpp"

#include "Graph_Binding.hpp"

#include <glm/common.hpp>

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace engine
{

    namespace
    {

        using Graph = Animation_Graph;

        /// The part of a number after the point, also for negative ones: from 0 to 1.
        float fraction (double value) { return float(value - std::floor (value)); }

        const Graph::Parameter & parameter_of (const Graph & graph, const std::string & name)
        {
            for (const Graph::Parameter & parameter : graph.parameters) if (parameter.name == name) return parameter;

            std::string all;

            for (const Graph::Parameter & parameter : graph.parameters) all += (all.empty () ? "" : ", ") + parameter.name;

            throw std::runtime_error ("no parameter '" + name + "'. It has: " + (all.empty () ? "none" : all));
        }

        /// The two clips of a blend that are playing, and how much of the second.
        struct Mix
        {
            std::size_t first = 0, second = 0;
            float       amount = 0.f;

            std::size_t heaviest () const { return amount < 0.5f ? first : second; }
        };

        Mix mix_of (const Graph_Binding::State & state, float value)
        {
            const std::size_t count = state.clips.size ();

            std::size_t after = 0;

            while (after < count && state.clips[after].at <= value) ++after;

            // Outside the places, the ends.
            if (after == 0)     return { 0, 0, 0.f };
            if (after == count) return { count - 1, count - 1, 0.f };

            const float from = state.clips[after - 1].at, to = state.clips[after].at;

            return { after - 1, after, to > from ? (value - from) / (to - from) : 0.f };
        }

        template< typename Values >
        float value_at (const Values & values, int index, float otherwise)
        {
            return index >= 0 && std::size_t(index) < values.size () ? values[std::size_t(index)].value : otherwise;
        }

        /// Seconds that one turn of the state takes, before its speed.
        float duration_of (const Graph_Binding::State & state, float chosen)
        {
            if (state.clips.empty ()) return 1.f;

            const Mix   mix      = mix_of (state, chosen);
            const float duration = glm::mix (state.clips[mix.first].clip->duration, state.clips[mix.second].clip->duration, mix.amount);

            return duration > 0.f ? duration : 1.f;
        }

        /// The pose of one state at that progress. False if it has no clip: the pose is the rest one.
        bool sample_state (const Graph_Binding::State & state, const Skeleton & skeleton, double progress, float chosen, Pose & pose)
        {
            pose = skeleton.rest;

            if (state.clips.empty ()) return false;

            const float phase = state.loops ? fraction (progress) : float(std::min (progress, 1.0));

            const auto take = [&] (std::size_t index, Pose & into)
            {
                const Graph_Binding::Clip & clip = state.clips[index];

                const float part = state.loops ? fraction (double(phase) + clip.offset) : std::clamp (phase + clip.offset, 0.f, 1.f);

                sample (*clip.clip, part * clip.clip->duration, into);
            };

            const Mix mix = mix_of (state, chosen);

            take (mix.first, pose);

            if (mix.second != mix.first && mix.amount > 0.f)
            {
                thread_local Pose other;

                other = skeleton.rest;
                take  (mix.second, other);
                blend (pose, other, mix.amount);
            }

            return true;
        }

        /// The pose of a layer, fade included, and how much of what is below it covers.
        template< typename Values >
        float sample_layer (const Graph_Binding::Layer & layer, const Skeleton & skeleton, const Animation_Player::Moment & moment, const Values & values, Pose & pose)
        {
            const auto chosen = [&] (int state) { return value_at (values, layer.states[std::size_t(state)].parameter, 0.f); };

            const bool  has_now = sample_state (layer.states[std::size_t(moment.state)], skeleton, moment.progress, chosen (moment.state), pose);
            const float now     = has_now ? 1.f : 0.f;

            if (moment.fade >= 1.f) return now;

            thread_local Pose old;

            float before = 0.f;

            if (!moment.frozen.empty ())
            {
                old    = moment.frozen;
                before = moment.frozen_cover;
            }
            else if (moment.from >= 0)
            {
                before = sample_state (layer.states[std::size_t(moment.from)], skeleton, moment.from_progress, chosen (moment.from), old) ? 1.f : 0.f;
            }

            // A state without clips has no pose of its own: the other one fades in or out whole.
            if (before > 0.f)
            {
                if (has_now) blend (old, pose, moment.fade);
                pose = old;
            }

            return glm::mix (before, now, moment.fade);
        }

        /// The state goes on. Returns the progress that it had.
        double run (const Graph_Binding::State & state, double & progress, float delta_time, float chosen, float speed)
        {
            const double before = progress;

            progress += double(delta_time) * speed / duration_of (state, chosen);

            if (!state.loops) progress = std::clamp (progress, 0.0, 1.0);

            return before;
        }

        /// The events of the clip that weighs most, between two moments of the state. Counting whole
        /// turns since the event, each one is told once however the time is cut.
        void tell (const Graph_Binding::State & state, double before, double after, float chosen, const std::string & name, std::vector< Animation_Player::Told > & events)
        {
            if (state.clips.empty () || !(after > before)) return;

            const Graph_Binding::Clip & clip = state.clips[mix_of (state, chosen).heaviest ()];

            for (const Graph::Event * event : clip.events)
            {
                const double place = fraction (double(event->at) - clip.offset);

                const bool passed = state.loops ? std::floor (after - place) > std::floor (before - place)
                                                : before < place && place <= after;

                if (passed) events.push_back ({ event->name, name });
            }
        }

    }

    void Animation_Player::set (const Animation_Graph & graph, const std::string & name, float value)
    {
        if (parameter_of (graph, name).kind == Graph::Kind::trigger) value = value != 0.f ? trigger_seconds : 0.f;

        for (Value & each : values) if (each.name == name) { each.value = value; return; }

        values.push_back ({ name, value });
    }

    float Animation_Player::get (const Animation_Graph & graph, const std::string & name) const
    {
        const Graph::Parameter & parameter = parameter_of (graph, name);
        const bool               is_trigger = parameter.kind == Graph::Kind::trigger;

        for (const Value & each : values) if (each.name == name) return is_trigger ? float(each.value > 0.f) : each.value;

        return is_trigger ? 0.f : parameter.value;
    }

    void Animation_Player::play (const Animation_Graph & graph, const std::string & state, float fade)
    {
        std::string all;

        for (std::size_t l = 0; l < graph.layers.size (); ++l)
        {
            for (const Graph::State & each : graph.layers[l].states)
            {
                all += (all.empty () ? "" : ", ") + each.name;

                if (each.name != state) continue;

                if (moments.size () <= l) moments.resize (l + 1);

                moments[l].asked      = state;
                moments[l].asked_fade = fade;
                return;
            }
        }

        throw std::runtime_error ("no state '" + state + "'. It has: " + (all.empty () ? "none" : all));
    }

    const std::string & Animation_Player::get_state (const Animation_Graph & graph, std::size_t layer) const
    {
        static const std::string none;

        if (layer >= graph.layers.size () || layer >= moments.size ()) return none;

        return moments[layer].asked.empty () ? moments[layer].name : moments[layer].asked;
    }

    void Animation_Player::set_phase (std::size_t layer, float phase)
    {
        if (layer >= moments.size ()) return;

        moments[layer].progress = moments[layer].phase = phase;
        moments[layer].fade     = 1.f;
    }

    void Animation_Player::advance (const Graph_Binding & binding, float delta_time, std::vector< Told > & events)
    {
        const Graph    & graph    = *binding.graph;
        const Skeleton & skeleton = binding.model->skeleton;

        // Another graph, or the same one changed: values and states are found again by name.
        const bool is_new = source != &graph || version != graph.version || posed != binding.model.get ();

        if (is_new || values.size () != graph.parameters.size ())
        {
            std::vector< Value > ordered;

            for (const Graph::Parameter & parameter : graph.parameters)
            {
                float value = parameter.kind == Graph::Kind::trigger ? 0.f : parameter.value;

                for (const Value & each : values) if (each.name == parameter.name) value = each.value;

                ordered.push_back ({ parameter.name, value });
            }

            values = std::move(ordered);
        }

        moments.resize (binding.layers.size ());

        if (is_new)
        {
            for (std::size_t l = 0; l < moments.size (); ++l)
            {
                Moment    & moment = moments[l];
                const auto & states = graph.layers[l].states;

                const auto find = [&states] (const std::string & name)
                {
                    for (std::size_t i = 0; i < states.size (); ++i) if (states[i].name == name) return int(i);
                    return -1;
                };

                moment.state = find (moment.name);
                moment.from  = find (moment.from_name);
                if (posed != binding.model.get ()) moment.frozen.clear ();
            }

            source  = &graph;
            version = graph.version;
            posed   = binding.model.get ();
        }

        std::vector< int > used;                            // triggers: empty almost always, so no memory

        for (std::size_t l = 0; l < binding.layers.size (); ++l)
        {
            const Graph_Binding::Layer & layer  = binding.layers[l];
            Moment                     & moment = moments[l];

            if (layer.states.empty ()) continue;

            const auto name_of = [&graph, l] (int state) -> const std::string & { return graph.layers[l].states[std::size_t(state)].name; };

            if (moment.state < 0)
            {
                moment       = Moment{ .state = layer.first, .name = name_of (layer.first), .asked = std::move(moment.asked), .asked_fade = moment.asked_fade };
            }

            const auto speed_of  = [&] (const Graph_Binding::State & state) { return state.speed * value_at (values, state.speed_parameter, 1.f); };
            const auto chosen_of = [&] (const Graph_Binding::State & state) { return value_at (values, state.parameter, 0.f); };

            const auto enter = [&] (int to, float fade)
            {
                if (fade > 0.f && moment.fade < 1.f)
                {
                    // In the middle of a fade: what is seen now is what is left, so nothing jumps.
                    thread_local Pose now;

                    const float cover = sample_layer (layer, skeleton, moment, values, now);

                    moment.frozen       = now;
                    moment.frozen_cover = cover;
                    moment.from         = -1;
                    moment.from_name.clear ();
                }
                else
                {
                    moment.frozen.clear ();
                    moment.from          = fade > 0.f ? moment.state : -1;
                    moment.from_name     = fade > 0.f ? moment.name  : std::string{};
                    moment.from_progress = moment.progress;
                }

                moment.state        = to;
                moment.name         = name_of (to);
                moment.progress     = 0.0;
                moment.phase        = 0.f;
                moment.fade         = fade > 0.f ? 0.f : 1.f;
                moment.fade_seconds = fade;
                moment.fresh        = true;
            };

            if (!moment.asked.empty ())
            {
                for (std::size_t i = 0; i < layer.states.size (); ++i)
                {
                    if (name_of (int(i)) == moment.asked) { enter (int(i), moment.asked_fade); break; }
                }

                moment.asked.clear ();
            }

            const Graph_Binding::State & state  = layer.states[std::size_t(moment.state)];
            const float                  chosen = chosen_of (state);
            double                       before = run (state, moment.progress, delta_time, chosen, speed_of (state));

            moment.phase = state.loops ? fraction (moment.progress) : float(moment.progress);

            if (moment.fade < 1.f)
            {
                moment.fade = std::min (moment.fade + delta_time / moment.fade_seconds, 1.f);

                if (moment.from >= 0)
                {
                    const Graph_Binding::State & old = layer.states[std::size_t(moment.from)];
                    run (old, moment.from_progress, delta_time, chosen_of (old), speed_of (old));
                }

                if (moment.fade >= 1.f)
                {
                    moment.from = -1;
                    moment.from_name.clear ();
                    moment.frozen.clear ();
                }
            }

            // A layer that cannot be seen says nothing.
            const float weight = layer.weight * std::clamp (value_at (values, layer.weight_parameter, 1.f), 0.f, 1.f);

            if (moment.fresh) before -= 1e-6;               // an event at the very start

            if (weight > 0.f && moment.progress > before + 1e-6) tell (state, before, moment.progress, chosen, moment.name, events);

            if (delta_time > 0.f) moment.fresh = false;

            for (const Graph_Binding::Transition & transition : layer.transitions)
            {
                // Any state does not go into the one that is already there.
                if (transition.from < 0 ? transition.to == moment.state : transition.from != moment.state) continue;
                if (transition.after >= 0.f && moment.progress < double(transition.after))                  continue;

                const bool all = std::ranges::all_of (transition.conditions, [&] (const Graph_Binding::Condition & condition)
                {
                    const float value = values[std::size_t(condition.parameter)].value;

                    switch (condition.test)
                    {
                        case Graph::Test::greater: return value >  condition.value;
                        case Graph::Test::less:    return value <  condition.value;
                        case Graph::Test::on:      return value >  0.f;
                        case Graph::Test::off:     return value <= 0.f;
                    }

                    return false;
                });

                if (!all) continue;

                for (const Graph_Binding::Condition & condition : transition.conditions)
                {
                    if (graph.parameters[std::size_t(condition.parameter)].kind == Graph::Kind::trigger) used.push_back (condition.parameter);
                }

                enter (transition.to, transition.fade);
                break;
            }
        }

        // After all the layers: one trigger can move several of them.
        for (const int parameter : used) values[std::size_t(parameter)].value = 0.f;

        for (std::size_t i = 0; i < values.size (); ++i)
        {
            if (graph.parameters[i].kind == Graph::Kind::trigger) values[i].value = std::max (values[i].value - delta_time, 0.f);
        }
    }

    void Animation_Player::make_pose (const Graph_Binding & binding, Pose & pose) const
    {
        const Skeleton & skeleton = binding.model->skeleton;

        pose = skeleton.rest;

        thread_local Pose layered;

        for (std::size_t l = 0; l < std::min (binding.layers.size (), moments.size ()); ++l)
        {
            const Graph_Binding::Layer & layer  = binding.layers[l];
            const Moment               & moment = moments[l];

            if (moment.state < 0 || std::size_t(moment.state) >= layer.states.size ()) continue;

            const float weight = layer.weight * std::clamp (value_at (values, layer.weight_parameter, 1.f), 0.f, 1.f);

            if (weight <= 0.f) continue;

            const float cover = sample_layer (layer, skeleton, moment, values, layered);

            if (cover > 0.f) blend (pose, layered, cover * weight, layer.mask);
        }

        // Several blends in a row move the turns off length one.
        for (Joint_Pose & joint : pose) joint.rotation = glm::normalize (joint.rotation);
    }

}
