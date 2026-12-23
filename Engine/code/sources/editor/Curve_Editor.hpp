// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "core/Curve.hpp"
#include "core/Gradient.hpp"

#include <cstddef>
#include <functional>

/// The fields of a curve and of a gradient: a drawing of the value that opens its editor in a popup.
/// A popup and not a window: undo makes every object again, and the field that draws it always has a
/// valid reference.
namespace engine::ui
{

    /// For a value that several selected objects edit at once.
    struct Shared_Value
    {
        std::size_t             objects = 1;
        std::function< bool () > is_different;              // asked only when the popup appears
    };

    /// Both go in the place of the widget of a property. True when the value changes.
    bool edit_curve    (const char * label, Curve    & value, const Shared_Value & shared = {});
    bool edit_gradient (const char * label, Gradient & value, const Shared_Value & shared = {});

    /// In this frame or in the last one. Undo and redo work while it is.
    bool is_value_popup_open ();

}
