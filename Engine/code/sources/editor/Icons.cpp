// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "editor/Icons.hpp"

namespace engine
{

    std::string_view get_shapes (Icon icon)
    {
        switch (icon)
        {
            // Panels
            case Icon::scene:     return "B 1.5 3 14.5 13 r 1.5 3 14.5 13 F 3 12 7 6.5 11 12 p 3 12 7 6.5 9.5 10 11 8.5 13.5 12 d 11.2 6 1.1";
            case Icon::hierarchy: return "b 2 2 6.5 5 b 8 6.8 14 9.6 b 8 11.4 14 14.2 p 4 5 4 12.8 8 12.8 p 4 8.2 8 8.2";
            case Icon::inspector: return "p 2 4 14 4 p 2 8 14 8 p 2 12 14 12 d 5 4 2 d 11 8 2 d 7 12 2";
            case Icon::world:     return "D 8 8 6.3 c 8 8 6.3 p 1.7 8 14.3 8 p 8 1.7 5.3 5 5.3 11 8 14.3 10.7 11 10.7 5 8 1.7";
            case Icon::assets:    return "B 1.5 5 14.5 13.5 P 1.5 13.5 1.5 3 6 3 7.5 5 14.5 5 14.5 13.5 p 1.5 7.4 14.5 7.4";
            case Icon::console:   return "B 1.5 2.5 14.5 13.5 r 1.5 2.5 14.5 13.5 p 4 6 6.5 8 4 10 p 8 10.5 12 10.5";
            case Icon::profiler:  return "p 1.5 9 4.5 9 6.2 3.5 9 13 10.8 7 11.8 9 14.5 9";
            case Icon::project:   return "P 3 2 10 2 13 5 13 14 3 14 p 10 2 10 5 13 5 p 5.5 8 10.5 8 p 5.5 11 10.5 11";
            case Icon::stats:     return "B 2 8 5 14 r 2 8 5 14 B 6.5 5 9.5 14 r 6.5 5 9.5 14 B 11 2 14 14 r 11 2 14 14";

            // Time and history
            case Icon::play:      return "f 4 2.5 13.5 8 4 13.5";
            case Icon::pause:     return "b 3.5 3 6.6 13 b 9.4 3 12.5 13";
            case Icon::stop:      return "b 3.2 3.2 12.8 12.8";
            case Icon::step:      return "f 3 3 9.5 8 3 13 b 10.8 3 13 13";
            case Icon::expand:    return "B 2 2 14 14 p 9.5 2 14 2 14 6.5 p 14 2 9.5 6.5 p 6.5 14 2 14 2 9.5 p 2 14 6.5 9.5";
            case Icon::undo:      return "p 5.5 2.5 2.5 5.5 5.5 8.5 p 2.5 5.5 9.5 5.5 12.4 6.6 13.5 9 12.4 11.8 9.5 13 6 13";
            case Icon::redo:      return "p 10.5 2.5 13.5 5.5 10.5 8.5 p 13.5 5.5 6.5 5.5 3.6 6.6 2.5 9 3.6 11.8 6.5 13 10 13";
            case Icon::save:      return "B 2 2 14 14 P 2 2 11.5 2 14 4.5 14 14 2 14 r 4.5 9 11.5 14 p 5 2 5 5.5 10 5.5 10 2";

            // Handles
            case Icon::move:      return "p 8 1.5 8 14.5 p 1.5 8 14.5 8 p 6 3.5 8 1.5 10 3.5 p 6 12.5 8 14.5 10 12.5 p 3.5 6 1.5 8 3.5 10 p 12.5 6 14.5 8 12.5 10";
            case Icon::rotate:    return "p 13.6 8 12.4 11.8 9.2 13.9 5.4 13.4 2.7 10.6 2.3 6.9 4.3 3.6 7.9 2.3 11.6 3.6 13 5.2 p 13.4 1.8 13.2 5.4 9.8 5";
            case Icon::scale:     return "r 2 8.5 7.5 14 p 7.5 8.5 14 2 p 9.5 2 14 2 14 6.5 B 2 8.5 7.5 14";
            case Icon::globe:     return "c 8 8 6.3 p 1.7 8 14.3 8 p 8 1.7 5.3 5 5.3 11 8 14.3 10.7 11 10.7 5 8 1.7";
            case Icon::axes:      return "p 5 11 5 2 p 5 11 14 11 p 5 11 1.8 14.2 p 3.2 3.8 5 2 6.8 3.8 p 12.2 9.2 14 11 12.2 12.8";
            case Icon::magnet:    return "p 3 2.5 3 8.5 4.5 12 8 13.5 11.5 12 13 8.5 13 2.5 p 6.4 2.5 6.4 8.3 8 10 9.6 8.3 9.6 2.5 p 3 2.5 6.4 2.5 p 9.6 2.5 13 2.5 p 3 5.4 6.4 5.4 p 9.6 5.4 13 5.4";
            case Icon::target:    return "c 8 8 5 d 8 8 1.6 p 8 1 8 4.5 p 8 11.5 8 15 p 1 8 4.5 8 p 11.5 8 15 8";

            // Actions
            case Icon::plus:      return "p 8 3 8 13 p 3 8 13 8";
            case Icon::search:    return "c 6.8 6.8 4.4 p 10 10 14 14";
            case Icon::eye:       return "p 1.5 8 4.5 4.8 8 3.6 11.5 4.8 14.5 8 11.5 11.2 8 12.4 4.5 11.2 1.5 8 d 8 8 2";
            case Icon::eye_off:   return "p 1.5 7 4.5 10 8 11.2 11.5 10 14.5 7 p 4.5 10 3.2 12.4 p 8 11.2 8 13.6 p 11.5 10 12.8 12.4";
            case Icon::lock:      return "B 3.5 7.2 12.5 14 r 3.5 7.2 12.5 14 p 5.3 7.2 5.3 4.8 6.3 2.8 8 2.1 9.7 2.8 10.7 4.8 10.7 7.2 d 8 10.6 1.2";
            case Icon::unlock:    return "r 3.5 7.2 12.5 14 p 5.3 7.2 5.3 4.8 6.3 2.8 8 2.1 9.7 2.8 10.7 4.8 d 8 10.6 1.2";
            case Icon::trash:     return "p 2.5 4.2 13.5 4.2 p 6 4.2 6 2.2 10 2.2 10 4.2 P 3.8 4.2 4.6 14 11.4 14 12.2 4.2 p 6.6 6.8 6.8 11.6 p 9.4 6.8 9.2 11.6";
            case Icon::copy:      return "r 2 2 10 10 B 6 6 14 14 r 6 6 14 14";
            case Icon::more:      return "d 8 3.4 1.35 d 8 8 1.35 d 8 12.6 1.35";
            case Icon::down:      return "p 4 6 8 10.4 12 6";
            case Icon::right:     return "p 6 4 10.4 8 6 12";
            case Icon::left:      return "p 10 4 5.6 8 10 12";
            case Icon::up:        return "p 4 10 8 5.6 12 10";
            case Icon::star:      return "P 8 1.8 9.8 6 14.4 6.4 10.9 9.4 12 13.9 8 11.5 4 13.9 5.1 9.4 1.6 6.4 6.2 6 p 8 1.8 9.8 6";
            case Icon::close:     return "p 4 4 12 12 p 12 4 4 12";
            case Icon::palette:   return "P 8 1.8 12.4 3.4 14.2 7.4 12.8 9.8 9.8 9.8 9 11.4 9.6 13.4 8 14.2 3.8 12.6 1.8 8.4 3.4 3.8 d 5 7 1.1 d 7.4 4.6 1.1 d 10.6 5.6 1.1";
            case Icon::layout:    return "r 1.5 2.5 14.5 13.5 p 5.5 2.5 5.5 13.5 p 5.5 9.5 14.5 9.5 B 5.5 2.5 14.5 9.5";
            case Icon::record:    return "d 8 8 4.8";
            case Icon::pencil:    return "P 2.5 13.5 3.2 10.4 10.8 2.8 13.2 5.2 5.6 12.8 p 9 4.6 11.4 7";

            case Icon::folder:    return "P 1.5 3 6 3 7.6 5 14.5 5 14.5 13.5 1.5 13.5 B 1.5 7 14.5 13.5 p 1.5 7 14.5 7";

            // Components and assets
            case Icon::empty:     return "p 8 2 8 5 p 8 11 8 14 p 2 8 5 8 p 11 8 14 8 d 8 8 1.4";
            case Icon::cube:      return "F 8 1.6 14 4.8 8 8 2 4.8 P 8 1.6 14 4.8 14 11.2 8 14.4 2 11.2 2 4.8 p 2 4.8 8 8 14 4.8 p 8 8 8 14.4";
            case Icon::camera:    return "B 1.5 4.5 10 12.5 r 1.5 4.5 10 12.5 P 10 8 14.5 5 14.5 12 10 9.4";
            case Icon::light:     return "D 8 6.4 4.4 p 6 10.6 4.2 8.6 3.6 6.4 4.8 3.4 8 2 11.2 3.4 12.4 6.4 11.8 8.6 10 10.6 6 10.6 p 6.2 12.4 9.8 12.4 p 7 14.2 9 14.2";
            case Icon::sun:       return "d 8 8 3 p 8 1.2 8 3 p 8 13 8 14.8 p 1.2 8 3 8 p 13 8 14.8 8 p 3.2 3.2 4.4 4.4 p 11.6 11.6 12.8 12.8 p 3.2 12.8 4.4 11.6 p 11.6 4.4 12.8 3.2";
            case Icon::sound:     return "F 2 6 5 6 8.5 3 8.5 13 5 10 2 10 P 2 6 5 6 8.5 3 8.5 13 5 10 2 10 p 10.8 5.8 11.8 8 10.8 10.2 p 12.8 3.8 14.4 8 12.8 12.2";
            case Icon::particles: return "d 8 12.6 1.8 d 5 8.6 1.4 d 10.6 8.2 1.6 d 7.8 5.2 1.1 d 3.4 4.4 0.9 d 12.6 3.8 1 d 8.6 2 0.7";
            case Icon::animation: return "d 9.6 2.8 1.7 p 9 5.4 7.4 9 10 11 9 14.4 p 7.4 9 5.6 12 2.6 12.6 p 4.4 7.4 9 5.4 11 8 13.6 7.6";
            case Icon::script:    return "p 5.4 4 1.6 8 5.4 12 p 10.6 4 14.4 8 10.6 12 p 9 2.8 7 13.2";
            case Icon::body:      return "D 8 5.4 3.6 c 8 5.4 3.6 p 2 13.6 14 13.6 p 4.4 11.4 3.4 9.8 p 8 11.6 8 10 p 11.6 11.4 12.6 9.8";
            case Icon::collider:  return "p 2 5 2 2 5 2 p 11 2 14 2 14 5 p 14 11 14 14 11 14 p 5 14 2 14 2 11 B 4.8 4.8 11.2 11.2";
            case Icon::person:    return "D 8 4 2.2 P 4.6 14 4.6 10 6 8 10 8 11.4 10 11.4 14 F 4.6 14 4.6 10 6 8 10 8 11.4 10 11.4 14";
            case Icon::link:      return "c 4.6 11.4 2.8 c 11.4 4.6 2.8 p 6.6 9.4 9.4 6.6";
            case Icon::velocity:  return "p 6 4 14 4 p 2 8 11.6 8 p 5 12 13 12 p 9.4 5.8 11.8 8 9.4 10.2";
            case Icon::tag:       return "F 2 2 8.4 2 14 7.6 7.6 14 2 8.4 P 2 2 8.4 2 14 7.6 7.6 14 2 8.4 d 5.2 5.2 1.1";
            case Icon::texture:   return "r 2 2 14 14 B 2 2 8 8 B 8 8 14 14 p 8 2 8 14 p 2 8 14 8";
            case Icon::material:  return "D 8 8 6.2 c 8 8 6.2 d 5.8 5.6 1.5";
            case Icon::prefab:    return "F 8 1.6 14 4.8 8 8 2 4.8 F 2 4.8 8 8 8 14.4 2 11.2 P 8 1.6 14 4.8 14 11.2 8 14.4 2 11.2 2 4.8 p 2 4.8 8 8 14 4.8 p 8 8 8 14.4 d 11 9.6 1.3";
            case Icon::shader:    return "f 9 1.4 3.4 9 7.6 9 f 8.4 7 12.6 7 7 14.6";

            // The interface of the game
            case Icon::text:      return "p 3 5 3 2.6 13 2.6 13 5 p 8 2.6 8 13.4 p 5.8 13.4 10.2 13.4";
            case Icon::button:    return "B 1.5 4 14.5 11 r 1.5 4 14.5 11 p 5 7.5 9 7.5 f 9.5 8.5 9.5 15 11.2 13.2 13.8 13";
            case Icon::bar:       return "r 1.5 5.5 14.5 10.5 b 3 7 9.5 9";
            case Icon::list:      return "r 2 2 14 5 B 2 2 14 5 r 2 6.5 14 9.5 B 2 6.5 14 9.5 r 2 11 14 14 B 2 11 14 14";

            // Messages
            case Icon::info:      return "D 8 8 6.2 c 8 8 6.2 p 8 7.2 8 11.4 d 8 4.8 0.9";
            case Icon::warning:   return "F 8 2 14.6 13.6 1.4 13.6 P 8 2 14.6 13.6 1.4 13.6 p 8 6.4 8 9.8 d 8 11.8 0.85";
            case Icon::error:     return "D 8 8 6.2 c 8 8 6.2 p 5.8 5.8 10.2 10.2 p 10.2 5.8 5.8 10.2";
            case Icon::check:     return "p 2.5 8.5 6.2 12.2 13.5 4";

            case Icon::count:     break;
        }

        return {};
    }

}
