// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "editor/Asset_List.hpp"

#include <algorithm>
#include <filesystem>
#include <system_error>

namespace engine
{

    std::string Asset::get_name () const
    {
        if (type == Asset_Type::material) return path;

        const std::size_t slash = path.find_last_of ('/');
        const std::string file  = slash == std::string::npos ? path : path.substr (slash + 1);

        return file.substr (0, file.find_last_of ('.'));
    }

    const char * to_text (Asset_Type type)
    {
        switch (type)
        {
            case Asset_Type::texture:  return "Texture";
            case Asset_Type::model:    return "Model";
            case Asset_Type::material: return "Material";
            case Asset_Type::prefab:   return "Prefab";
            case Asset_Type::scene:    return "Scene";
            case Asset_Type::sound:    return "Sound";
            case Asset_Type::shader:   return "Shader";
            case Asset_Type::font:     return "Font";
            case Asset_Type::script:   return "Script";
            case Asset_Type::animation: return "Animation";
            case Asset_Type::other:    break;
        }

        return "File";
    }

    Asset_Type asset_type_of (const std::string & path)
    {
        const std::size_t dot = path.find_last_of ('.');

        std::string extension = dot == std::string::npos ? "" : path.substr (dot);
        for (char & c : extension) if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');

        const auto is_one_of = [&extension] (auto ... options) { return ((extension == options) || ...); };

        if (is_one_of (".png", ".jpg", ".jpeg", ".tga", ".bmp")) return Asset_Type::texture;
        if (is_one_of (".obj", ".glb", ".gltf"))                 return Asset_Type::model;
        if (is_one_of (".wav"))                                  return Asset_Type::sound;
        if (is_one_of (".vert", ".frag"))                        return Asset_Type::shader;
        if (is_one_of (".ttf", ".otf"))                          return Asset_Type::font;
        if (is_one_of (".lua"))                                  return Asset_Type::script;

        // Scenes and prefabs have the same format: the folder tells them apart.
        if (is_one_of (".json") && path.starts_with ("scenes/"))  return Asset_Type::scene;
        if (is_one_of (".json") && path.starts_with ("prefabs/")) return Asset_Type::prefab;

        if (is_one_of (".json") && path.starts_with ("animations/")) return Asset_Type::animation;

        return Asset_Type::other;
    }

    std::vector< Asset > list_assets (const std::string & folder)
    {
        namespace fs = std::filesystem;

        std::vector< Asset > assets;
        std::error_code      error;

        const auto options = fs::directory_options::skip_permission_denied;

        for (fs::recursive_directory_iterator entry (folder, options, error), end; !error && entry != end; entry.increment (error))
        {
            std::error_code file_error;
            if (!entry->is_regular_file (file_error)) continue;

            const std::u8string text = entry->path ().lexically_relative (folder).generic_u8string ();
            const std::string   path (text.begin (), text.end ());

            assets.push_back ({ path, asset_type_of (path) });
        }

        std::ranges::sort (assets, {}, &Asset::path);

        return assets;
    }

}
