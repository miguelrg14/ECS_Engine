// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "editor/Asset_List.hpp"

#include <optional>
#include <string>

namespace engine
{

    // An asset that is carried with the mouse from the browser to a field or to the scene.

    /// Call it after the widget it is taken from.
    void                   offer_asset       (const Asset & asset);

    /// The asset dropped on the last widget, if it is of that type.
    std::optional< Asset > accept_asset      (Asset_Type type);

    /// The same, in any place of the window that is being drawn.
    std::optional< Asset > accept_asset_anywhere (Asset_Type type);

    /// True while an asset of that type is being dragged.
    bool is_dragging (Asset_Type type);

    /// The same with a folder of the assets.
    void                         offer_folder  (const std::string & path);
    std::optional< std::string > accept_folder ();

    /// The one being carried now, or dropped in this frame.
    std::optional< Asset > get_dragged_asset ();

}
