// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "animation/Model.hpp"

#include <cstddef>
#include <string>
#include <vector>

#include <glm/vec2.hpp>

namespace engine
{

    /// Which clips a character plays and when it goes from one to another: a state machine in
    /// layers, saved in assets/animations/. Everything in it is named, not numbered, so that the
    /// file can be read and compared in Git.
    struct Animation_Graph
    {
        enum class Kind { number, toggle, trigger };
        enum class Test { greater, less, on, off };         // on: also for a trigger

        struct Parameter  { std::string name; Kind kind = Kind::number; float value = 0.f; };
        struct Condition  { std::string parameter; Test test = Test::greater; float value = 0.f; };

        /// All its conditions are needed. From "": from any state. Below 0, `after` does not wait;
        /// from 0 it is the part of the clip played since the state was entered: 2.5 is two and a half.
        struct Transition { std::string from, to; float fade = 0.2f; float after = -1.f; std::vector< Condition > conditions; };

        /// `at` is the value of the parameter where only this clip plays. `offset` is the part of the
        /// clip where the state begins, so that the feet of several clips go in step.
        struct Clip_Place { std::string clip; float at = 0.f; float offset = 0.f; };

        struct State
        {
            std::string               name;
            std::vector< Clip_Place > clips;                // none: lets the layer below through
            std::string               parameter;            // that chooses between several clips
            float                     speed = 1.f;
            std::string               speed_parameter;      // multiplies the speed
            bool                      loops = true;
            glm::vec2                 place { 0.f };        // in the window, in texts
        };

        struct Layer
        {
            std::string                name;
            std::vector< std::string > bones;               // with all under them; none: the whole body
            float                      weight = 1.f;
            std::string                weight_parameter;
            std::string                first;
            std::vector< State >       states;
            std::vector< Transition >  transitions;
        };

        /// `at` is a part of the clip, from 0 to 1.
        struct Event { std::string clip; float at = 0.f; std::string name; };

        /// The bones that inverse kinematics moves.
        struct Body
        {
            std::vector< std::string > feet;
            std::string                left_hand, right_hand;
            std::vector< std::string > look;
        };

        std::string              model;                     // to edit and preview it
        std::vector< Parameter > parameters;
        std::vector< Layer >     layers;
        std::vector< Event >     events;
        Body                     body;

        std::string              problem;                   // why the file could not be read; not saved
        unsigned                 version = 1;               // goes up with each change; not saved
    };

    /// Something of a graph that cannot work. An index of -1: it is not of one.
    struct Graph_Problem
    {
        int         layer      = -1;
        int         state      = -1;
        int         transition = -1;
        std::string text;
    };

    /// The text of the file, without the values that are the default ones.
    std::string     to_text         (const Animation_Graph & graph);

    /// Throws std::runtime_error that says where it is wrong.
    Animation_Graph graph_from_text (const std::string & text);

    /// What a new file has: one layer with a state that plays the first clip.
    Animation_Graph make_graph      (const std::string & model_path, const Model & model);

    /// In plain words. Without a model, its clips and bones are not looked at.
    std::vector< Graph_Problem > find_problems (const Animation_Graph & graph, const Model * model);

    // What a window that edits graphs does.

    /// `name`, or with the first number that none of `taken` has.
    std::string free_name        (const std::vector< std::string > & taken, const std::string & name);
    void        rename_state     (Animation_Graph & graph, std::size_t layer, const std::string & from, const std::string & to);
    void        remove_state     (Animation_Graph & graph, std::size_t layer, const std::string & name);      // with its arrows
    void        rename_parameter (Animation_Graph & graph, const std::string & from, const std::string & to);
    void        remove_parameter (Animation_Graph & graph, const std::string & name);

}
