// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "resources/Resource_Manager.hpp"

#include "../scene/Json_Archive.hpp"
#include "core/Log.hpp"
#include "editor/Asset_List.hpp"
#include "core/Platform.hpp"
#include "renderer/Model_Loader.hpp"
#include "ui/Font.hpp"

#include <algorithm>
#include <chrono>
#include <exception>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace engine
{

    namespace
    {

        std::string read_text_file (const std::string & path)
        {
            std::ifstream file (path, std::ios::binary);

            if (!file)
            {
                throw std::runtime_error ("Resources: cannot open '" + path + "'");
            }

            std::ostringstream content;
            content << file.rdbuf ();
            return content.str ();
        }

        bool is_gltf (const std::string & path) { return path.ends_with (".glb") || path.ends_with (".gltf"); }

        std::string with_slash (std::string folder)
        {
            if (!folder.empty () && folder.back () != '/' && folder.back () != '\\') folder += '/';
            return folder;
        }

        /// What is loaded, with its new path.
        template< typename Map >
        void rename_keys (Map & map, const std::string & from, const std::string & to)
        {
            Map renamed;

            // The ones that move first: a file that was at the new path and is gone does not keep its name.
            for (auto & [key, value] : map) if (value && follow_move (key, from, to) != key) renamed.emplace (follow_move (key, from, to), std::move(value));
            for (auto & [key, value] : map) if (value && follow_move (key, from, to) == key) renamed.emplace (key, std::move(value));

            map = std::move(renamed);
        }

        template< typename Map, typename T >
        std::string key_of (const Map & map, const T & asset)
        {
            for (const auto & [key, value] : map) if (value.get () == &asset) return key;
            return {};
        }

        template< typename Map >
        std::vector< std::string > sorted_keys (const Map & map)
        {
            std::vector< std::string > keys;
            for (const auto & [key, value] : map) keys.push_back (key);
            std::ranges::sort (keys);
            return keys;
        }

    }

    Resource_Manager::Resource_Manager (std::string assets_folder)
    :
        root (with_slash (std::move(assets_folder))),
        paths(root)
    {
    }

    std::shared_ptr< Shader > Resource_Manager::shader (const std::string & name)
    {
        if (auto found = shaders.find (name); found != shaders.end ()) return found->second;

        const std::string base = root + "shaders/" + name;

        auto loaded = std::make_shared< Shader >(read_text_file (base + ".vert"), read_text_file (base + ".frag"), name);

        log_info ("Resources: shader %s", name.c_str ());

        return shaders.emplace (name, std::move(loaded)).first->second;
    }

    std::shared_ptr< Texture > Resource_Manager::texture (const std::string & path, Texture_Use use)
    {
        auto & cache = textures[std::size_t(use)];

        if (auto found = cache.find (path); found != cache.end ()) return found->second;

        if (const std::string now = find_file (path); now != path) return texture (now, use);

        if (is_gltf (path))
        {
            const auto loaded   = model (path);
            const auto embedded = use == Texture_Use::normal   ? loaded->normal_map
                                : use == Texture_Use::surface  ? loaded->surface_map
                                : use == Texture_Use::emission ? loaded->emission_map
                                :                                loaded->texture;

            if (!embedded) throw std::runtime_error ("Resources: '" + path + "' has no texture of that kind");
            return cache.emplace (path, embedded).first->second;
        }

        if (jobs)
        {
            // A missing file is a mistake in the scene: better to know now.
            if (!std::filesystem::exists (root + path)) throw std::runtime_error ("Resources: cannot open '" + root + path + "'");

            auto blank = Texture::neutral (use);

            loads.push_back ({ path, blank, use, jobs->run ([file = root + path] { return Image::from_file (file); }, "Read texture") });

            return cache.emplace (path, std::move(blank)).first->second;
        }

        auto loaded = Texture::from_file (root + path, use);

        log_info ("Resources: texture %s (%dx%d)", path.c_str (), loaded->get_width (), loaded->get_height ());

        return cache.emplace (path, std::move(loaded)).first->second;
    }

    std::shared_ptr< Texture > Resource_Manager::any_texture (const std::string & path)
    {
        for (const auto & cache : textures) if (auto found = cache.find (path); found != cache.end ()) return found->second;

        return texture (path);
    }

    void Resource_Manager::finish (Load & load)
    {
        try
        {
            Texture loaded (load.image.get (), load.use);
            load.texture->take (loaded);

            log_info ("Resources: texture %s (%dx%d)", load.path.c_str (), load.texture->get_width (), load.texture->get_height ());
        }
        catch (const std::exception & exception)
        {
            log_error ("%s", exception.what ());                // it stays neutral
        }
    }

    void Resource_Manager::finish_one_load ()
    {
        const auto ready = std::ranges::find_if (loads, [] (const Load & load)
        {
            return load.image.wait_for (std::chrono::seconds (0)) == std::future_status::ready;
        });

        if (ready == loads.end ()) return;

        finish (*ready);
        loads.erase (ready);
    }

    void Resource_Manager::finish_loads ()
    {
        for (Load & load : loads) finish (load);

        loads.clear ();
    }

    std::shared_ptr< Mesh > Resource_Manager::mesh (const std::string & path)
    {
        if (auto found = meshes.find (path); found != meshes.end ()) return found->second;

        if (path == "cube" ) return meshes.emplace (path, Mesh::create_cube  ()   ).first->second;
        if (path == "plane") return meshes.emplace (path, Mesh::create_plane (1.f)).first->second;
        if (path == "sphere")   return meshes.emplace (path, Mesh::create_sphere   ()).first->second;
        if (path == "capsule")  return meshes.emplace (path, Mesh::create_capsule  ()).first->second;
        if (path == "cylinder") return meshes.emplace (path, Mesh::create_cylinder ()).first->second;

        if (const std::string now = find_file (path); now != path) return mesh (now);

        if (is_gltf (path)) return meshes.emplace (path, model (path)->mesh).first->second;

        return meshes.emplace (path, load_obj (root + path)).first->second;
    }

    std::shared_ptr< Mesh > Resource_Manager::add_mesh (const std::string & name, std::shared_ptr< Mesh > mesh)
    {
        meshes[name] = mesh;
        return mesh;
    }

    std::shared_ptr< Model > Resource_Manager::model (const std::string & path)
    {
        if (auto found = models.find (path); found != models.end ()) return found->second;

        if (const std::string now = find_file (path); now != path) return model (now);

        return models.emplace (path, load_gltf (root + path)).first->second;
    }

    std::shared_ptr< Sound > Resource_Manager::sound (const std::string & path)
    {
        if (auto found = sounds.find (path); found != sounds.end ()) return found->second;

        if (const std::string now = find_file (path); now != path) return sound (now);

        return sounds.emplace (path, Sound::from_file (root + path)).first->second;
    }

    std::shared_ptr< Font > Resource_Manager::font (const std::string & path)
    {
        if (auto found = fonts.find (path); found != fonts.end ()) return found->second;

        if (const std::string now = find_file (path); now != path) return font (now);

        return fonts.emplace (path, Font::from_file (root + path)).first->second;
    }

    std::shared_ptr< Animation_Graph > Resource_Manager::animation (const std::string & path)
    {
        if (auto found = animations.find (path); found != animations.end ()) return found->second;

        // Only to another animation: a scene with the same name is not where it went.
        if (const std::string now = find_file (path); now != path && asset_type_of (now) == Asset_Type::animation) return animation (now);

        auto graph = std::make_shared< Animation_Graph >();

        try
        {
            *graph = graph_from_text (read_text_file (root + path));

            log_info ("Resources: animation %s", path.c_str ());
        }
        catch (const std::exception & exception)
        {
            const std::string why = exception.what ();

            graph->problem = why.starts_with ("Resources:") ? why : "Resources: " + path + " " + why;
            log_error ("%s", graph->problem.c_str ());
        }

        return animations.emplace (path, std::move(graph)).first->second;
    }

    std::shared_ptr< Material > Resource_Manager::material (const std::string & name)
    {
        if (auto found = materials.find (name); found != materials.end ()) return found->second;

        // With the name it had before.
        if (const std::string now = paths.find_material (name); !now.empty () && materials.contains (now)) return materials.at (now);

        throw std::runtime_error ("Resources: no material '" + name + "'");
    }

    void Resource_Manager::add_material (const std::string & name, std::shared_ptr< Material > material)
    {
        materials[name] = std::move(material);
    }

    void Resource_Manager::move_file (const std::string & from, const std::string & to)
    {
        finish_loads ();                            // the workers have the files open

        paths.move (from, to);

        for (auto & cache : textures) rename_keys (cache, from, to);

        rename_keys (meshes, from, to);
        rename_keys (models, from, to);
        rename_keys (sounds, from, to);
        rename_keys (fonts,  from, to);
        rename_keys (animations, from, to);

        // What the loaded graphs name too, as their files now say.
        for (auto & [path, graph] : animations) graph->model = follow_move (graph->model, from, to);

        file_times.clear ();                        // they are taken again
    }

    bool Resource_Manager::remove_file (const std::string & path)
    {
        // Never the folder of all the assets, nor something out of it.
        if (path.empty () || path.find ("..") != std::string::npos) return false;

        finish_loads ();                            // the workers have the files open

        return platform::recycle (platform::from_utf8 (root + path));
    }

    void Resource_Manager::rename_material (const std::string & from, const std::string & to)
    {
        if (to.empty () || materials.contains (to)) throw std::runtime_error ("Resources: there is already a material '" + to + "'");

        const auto material = materials.extract (from);

        if (material.empty ()) throw std::runtime_error ("Resources: no material '" + from + "'");

        materials.emplace      (to, material.mapped ());
        paths.rename_material  (from, to);
        save_materials         ("materials.json");
    }

    void Resource_Manager::remove_material (const std::string & name, const std::string & replacement)
    {
        if (!materials.contains (name)) throw std::runtime_error ("Resources: no material '" + name + "'");

        if (name == replacement || !materials.contains (replacement)) throw std::runtime_error ("Resources: no other material '" + replacement + "'");

        // The files, and the code that asks for it by name, receive the other one.
        paths.rename_material (name, replacement);
        materials.erase       (name);
        save_materials        ("materials.json");
    }

    void Resource_Manager::load_materials (const std::string & path)
    {
        materials_from_text (read_text_file (root + path));

        log_info ("Resources: %zu materials", materials.size ());
    }

    void Resource_Manager::materials_from_text (const std::string & text, bool only_these)
    {
        const Json library = Json::parse (text);

        if (only_these) std::erase_if (materials, [&library] (const auto & entry) { return !library.contains (entry.first); });

        for (const auto & [name, object] : library.items ())
        {
            // Fill the existing one if it is there: whoever holds it sees the change.
            auto & material = materials[name];

            // Read into a new one: a value that the text does not have goes back to its default, so that undo
            // can take a texture away. The shader is not written by every library.
            Material read;
            if (material) read.shader = material->shader;

            Json_Reader reader (object, this);
            reflect (reader, read);

            if (!material) material = std::make_shared< Material >();
            *material = std::move(read);
        }
    }

    void Resource_Manager::save_materials (const std::string & path) const
    {
        std::ofstream file (root + path, std::ios::binary);

        file << materials_to_text ();

        if (!file) throw std::runtime_error ("Resources: cannot write '" + root + path + "'");
    }

    std::string Resource_Manager::materials_to_text () const
    {
        Json library = Json::object ();

        for (const std::string & name : material_names ())
        {
            Json object = Json::object ();
            Json_Writer writer (object, this);
            reflect (writer, *materials.at (name));
            library[name] = std::move(object);
        }

        return to_pretty_text (library);
    }

    bool Resource_Manager::has_changed (const std::string & path, std::size_t reader)
    {
        std::error_code error;
        const auto time = std::filesystem::last_write_time (path, error);

        if (error) return false;                    // being replaced by an editor: next time

        const auto [entry, is_new] = file_times.try_emplace (std::to_string (reader) + path, time);

        return !is_new && std::exchange (entry->second, time) != time;
    }

    void Resource_Manager::reload_changed ()
    {
        for (auto & [name, shader] : shaders)
        {
            const std::string base = root + "shaders/" + name;

            const bool vertex   = has_changed (base + ".vert");
            const bool fragment = has_changed (base + ".frag");

            if (!vertex && !fragment) continue;

            try
            {
                Shader fresh (read_text_file (base + ".vert"), read_text_file (base + ".frag"), name);
                shader->take (fresh);
                log_info ("Resources: shader %s reloaded", name.c_str ());
            }
            catch (const std::exception & exception)
            {
                log_error ("%s", exception.what ());
            }
        }

        for (std::size_t use = 0; use < textures.size (); ++use)
        {
            for (auto & [path, texture] : textures[use])
            {
                if (is_gltf (path) || !has_changed (root + path, use)) continue;

                try
                {
                    texture->take (*Texture::from_file (root + path, Texture_Use(use)));
                    log_info ("Resources: texture %s reloaded", path.c_str ());
                }
                catch (const std::exception & exception)
                {
                    log_error ("%s", exception.what ());
                }
            }
        }
    }

    std::string Resource_Manager::name_of (const Shader   & shader  ) const { return key_of (shaders,   shader  ); }
    std::string Resource_Manager::name_of (const Texture  & texture ) const
    {
        for (const auto & cache : textures) if (std::string key = key_of (cache, texture); !key.empty ()) return key;
        return {};
    }
    std::string Resource_Manager::name_of (const Mesh     & mesh    ) const { return key_of (meshes,    mesh    ); }
    std::string Resource_Manager::name_of (const Model    & model   ) const { return key_of (models,    model   ); }
    std::string Resource_Manager::name_of (const Sound    & sound   ) const { return key_of (sounds,    sound   ); }
    std::string Resource_Manager::name_of (const Font     & font    ) const { return key_of (fonts,     font    ); }
    std::string Resource_Manager::name_of (const Animation_Graph & graph) const { return key_of (animations, graph); }
    std::string Resource_Manager::name_of (const Material & material) const { return key_of (materials, material); }

    std::vector< std::string > Resource_Manager::material_names () const { return sorted_keys (materials); }
    std::vector< std::string > Resource_Manager::model_names    () const { return sorted_keys (models);    }
    std::vector< std::string > Resource_Manager::sound_names    () const { return sorted_keys (sounds);    }
    std::vector< std::string > Resource_Manager::font_names     () const { return sorted_keys (fonts);     }
    std::vector< std::string > Resource_Manager::animation_names () const { return sorted_keys (animations); }
    std::vector< std::string > Resource_Manager::mesh_names     () const { return sorted_keys (meshes);    }
    std::vector< std::string > Resource_Manager::texture_names  (Texture_Use use) const { return sorted_keys (textures[std::size_t(use)]); }

    void Resource_Manager::clear ()
    {
        loads    .clear ();
        materials.clear ();
        models   .clear ();
        sounds   .clear ();
        fonts    .clear ();
        animations.clear ();
        shaders  .clear ();
        for (auto & cache : textures) cache.clear ();
        meshes   .clear ();
    }

}
