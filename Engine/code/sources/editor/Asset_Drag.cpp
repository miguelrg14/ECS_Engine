// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Asset_Drag.hpp"

#include <imgui_internal.h>
#include <imgui.h>

#include <string>

namespace engine
{

    namespace
    {

        // The payload is the path, and each type has a name of its own: a field for
        // textures does not light up when a sound goes over it.

        std::string payload_name (Asset_Type type) { return std::string("asset ") + to_text (type); }

        Asset read (const ImGuiPayload & payload, Asset_Type type)
        {
            return { std::string(static_cast< const char * >(payload.Data), std::size_t(payload.DataSize)), type };
        }

    }

    void offer_asset (const Asset & asset)
    {
        if (!ImGui::BeginDragDropSource ()) return;

        ImGui::SetDragDropPayload (payload_name (asset.type).c_str (), asset.path.data (), asset.path.size ());
        ImGui::Text ("%s  %s", to_text (asset.type), asset.get_name ().c_str ());
        ImGui::EndDragDropSource ();
    }

    std::optional< Asset > accept_asset (Asset_Type type)
    {
        std::optional< Asset > asset;

        if (!ImGui::BeginDragDropTarget ()) return asset;

        if (const ImGuiPayload * payload = ImGui::AcceptDragDropPayload (payload_name (type).c_str ())) asset = read (*payload, type);

        ImGui::EndDragDropTarget ();

        return asset;
    }

    bool is_dragging (Asset_Type type)
    {
        const ImGuiPayload * payload = ImGui::GetDragDropPayload ();

        return payload && payload->IsDataType (payload_name (type).c_str ());
    }

    std::optional< Asset > accept_asset_anywhere (Asset_Type type)
    {
        std::optional< Asset > asset;

        const ImGuiWindow * window = ImGui::GetCurrentWindow ();

        // What has a place for it inside the window is smaller, and wins.
        if (!ImGui::BeginDragDropTargetCustom (window->InnerRect, window->ID)) return asset;

        if (const ImGuiPayload * payload = ImGui::AcceptDragDropPayload (payload_name (type).c_str ())) asset = read (*payload, type);

        ImGui::EndDragDropTarget ();

        return asset;
    }

    void offer_folder (const std::string & path)
    {
        if (!ImGui::BeginDragDropSource ()) return;

        // "folder" alone is the one of the hierarchy, which carries an entity.
        ImGui::SetDragDropPayload ("asset folder", path.data (), path.size ());
        ImGui::Text ("Folder  %s", path.substr (path.find_last_of ('/') + 1).c_str ());
        ImGui::EndDragDropSource ();
    }

    std::optional< std::string > accept_folder ()
    {
        std::optional< std::string > folder;

        if (!ImGui::BeginDragDropTarget ()) return folder;

        if (const ImGuiPayload * payload = ImGui::AcceptDragDropPayload ("asset folder")) folder.emplace (static_cast< const char * >(payload->Data), std::size_t(payload->DataSize));

        ImGui::EndDragDropTarget ();

        return folder;
    }

    std::optional< Asset > get_dragged_asset ()
    {
        const ImGuiPayload * payload = ImGui::GetDragDropPayload ();

        if (!payload) return {};

        for (int i = 0; i <= int(Asset_Type::other); ++i)
        {
            if (payload->IsDataType (payload_name (Asset_Type(i)).c_str ())) return read (*payload, Asset_Type(i));
        }

        return {};
    }

}
