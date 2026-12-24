// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include <string_view>

namespace engine
{

    enum class Icon
    {
        scene, hierarchy, inspector, world, assets, console, profiler, stats, project,
        play, pause, stop, step, expand, undo, redo, save,
        move, rotate, scale, globe, axes, magnet, target,
        plus, search, eye, eye_off, lock, unlock, trash, copy, more, down, right, left, up, star, close, palette, layout, record, pencil, folder,
        empty, cube, camera, light, sun, sound, particles, animation, script, body, collider, person, link, velocity, tag, texture, material, prefab, shader, text, button, bar, list,
        info, warning, error, check,
        count
    };

    /// The icons are drawn with lines, so they are sharp at any size and take any colour. Each one is
    /// a text with shapes in a square of 16 x 16:
    ///
    ///     p x y x y ...   line            P  the same, closed        f  filled polygon (convex)
    ///     c x y r         circle          d  filled circle
    ///     r x y x y       rectangle       b  filled rectangle
    ///
    /// F, D and B fill with a soft tone of the colour.
    std::string_view get_shapes (Icon icon);

}
