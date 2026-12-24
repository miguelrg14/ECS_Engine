// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "animation/Model.hpp"

#include "core/Log.hpp"

#include <cgltf.h>

#include <glm/geometric.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/mat3x3.hpp>
#include <glm/matrix.hpp>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <stdexcept>
#include <utility>

namespace engine
{

    namespace
    {

        struct Deleter { void operator () (cgltf_data * data) const { cgltf_free (data); } };

        using Node_Indices = std::map< const cgltf_node *, int >;

        const cgltf_accessor * find_attribute (const cgltf_primitive & primitive, cgltf_attribute_type type)
        {
            for (cgltf_size i = 0; i < primitive.attributes_count; ++i)
            {
                if (primitive.attributes[i].type == type && primitive.attributes[i].index == 0) return primitive.attributes[i].data;
            }

            return nullptr;
        }

        void add_primitive (const cgltf_primitive & primitive, const glm::mat4 & placement, bool has_skin,
                            std::vector< Vertex > & vertices, std::vector< Skin_Vertex > & skin, std::vector< std::uint32_t > & indices)
        {
            const cgltf_accessor * positions = find_attribute (primitive, cgltf_attribute_type_position);
            const cgltf_accessor * normals   = find_attribute (primitive, cgltf_attribute_type_normal);
            const cgltf_accessor * uvs       = find_attribute (primitive, cgltf_attribute_type_texcoord);
            const cgltf_accessor * joints    = find_attribute (primitive, cgltf_attribute_type_joints);
            const cgltf_accessor * weights   = find_attribute (primitive, cgltf_attribute_type_weights);

            if (primitive.type != cgltf_primitive_type_triangles || !positions) return;

            const auto      first          = std::uint32_t(vertices.size ());
            const auto      first_index    = indices.size ();
            const glm::mat3 normal_matrix  = glm::transpose (glm::inverse (glm::mat3(placement)));

            for (cgltf_size i = 0; i < positions->count; ++i)
            {
                Vertex vertex { glm::vec3(0.f), glm::vec3(0.f), glm::vec2(0.f) };

                cgltf_accessor_read_float (positions, i, glm::value_ptr (vertex.position), 3);
                if (normals) cgltf_accessor_read_float (normals, i, glm::value_ptr (vertex.normal), 3);
                if (uvs)     cgltf_accessor_read_float (uvs,     i, glm::value_ptr (vertex.uv),     2);

                vertex.position = glm::vec3(placement * glm::vec4(vertex.position, 1.f));
                if (normals) vertex.normal = glm::normalize (normal_matrix * vertex.normal);

                vertices.push_back (vertex);

                if (!has_skin) continue;

                cgltf_uint  joint [4] {};
                cgltf_float weight[4] { 1.f, 0.f, 0.f, 0.f };
                if (joints)  cgltf_accessor_read_uint  (joints,  i, joint,  4);
                if (weights) cgltf_accessor_read_float (weights, i, weight, 4);

                Skin_Vertex & bound = skin.emplace_back ();
                for (int k = 0; k < 4; ++k) { bound.joints[k] = std::uint8_t(joint[k]); bound.weights[k] = weight[k]; }
            }

            const cgltf_size count = primitive.indices ? primitive.indices->count : positions->count;

            for (cgltf_size i = 0; i < count; ++i)
            {
                indices.push_back (first + std::uint32_t(primitive.indices ? cgltf_accessor_read_index (primitive.indices, i) : i));
            }

            if (normals) return;

            // Without normals in the file: the average of the faces around each vertex.

            for (std::size_t i = first_index; i + 2 < indices.size (); i += 3)
            {
                Vertex & a = vertices[indices[i]], & b = vertices[indices[i + 1]], & c = vertices[indices[i + 2]];
                const glm::vec3 face = glm::cross (b.position - a.position, c.position - a.position);

                for (Vertex * vertex : { &a, &b, &c }) vertex->normal += face;
            }

            for (std::size_t i = first; i < vertices.size (); ++i)
            {
                const float length = glm::length (vertices[i].normal);
                vertices[i].normal = length > 0.f ? vertices[i].normal / length : glm::vec3(0.f, 1.f, 0.f);
            }
        }

        std::optional< Image > read_image (const cgltf_texture_view & view, const std::string & path)
        {
            if (!view.texture || !view.texture->image) return std::nullopt;

            const cgltf_image & image = *view.texture->image;

            // Rows are not turned over: glTF counts them from the top.

            if (image.buffer_view)
            {
                const auto * bytes = static_cast< const std::uint8_t * >(image.buffer_view->buffer->data) + image.buffer_view->offset;
                return Image::from_memory (bytes, image.buffer_view->size, path);
            }

            if (image.uri) return Image::from_file ((std::filesystem::path (path).parent_path () / image.uri).string (), false);

            return std::nullopt;
        }

        /// Changes one channel (0 to 3) of every pixel.
        template< typename Function >
        void for_each_pixel (const Image & image, int channel, Function && change)
        {
            for (int i = 0; i < image.width * image.height; ++i)
            {
                std::uint8_t & value = image.pixels.get ()[i * 4 + channel];
                value = change (value);
            }
        }

        void load_textures (const cgltf_data & data, const std::string & path, Model & model)
        {
            for (cgltf_size i = 0; i < data.materials_count; ++i)
            {
                const cgltf_material               & material = data.materials[i];
                const cgltf_pbr_metallic_roughness & pbr      = material.pbr_metallic_roughness;

                if (!model.texture)
                {
                    if (const auto image = read_image (pbr.base_color_texture, path)) model.texture = std::make_shared< Texture >(*image);
                }

                if (!model.normal_map)
                {
                    if (const auto image = read_image (material.normal_texture, path))
                    {
                        // Its green points to the top of the image, which here is where v is 0.
                        for_each_pixel (*image, 1, [] (std::uint8_t green) { return std::uint8_t(255 - green); });
                        model.normal_map = std::make_shared< Texture >(*image, Texture_Use::normal);
                    }
                }

                if (!model.surface_map)
                {
                    if (const auto image = read_image (pbr.metallic_roughness_texture, path))
                    {
                        // Red is the occlusion only when the file says that it is the same image.
                        const bool has_occlusion = material.occlusion_texture.texture && material.occlusion_texture.texture->image == pbr.metallic_roughness_texture.texture->image;

                        if (!has_occlusion) for_each_pixel (*image, 0, [] (std::uint8_t ) { return std::uint8_t(255); });
                        model.surface_map = std::make_shared< Texture >(*image, Texture_Use::surface);
                    }
                }

                if (!model.emission_map)
                {
                    if (const auto image = read_image (material.emissive_texture, path)) model.emission_map = std::make_shared< Texture >(*image, Texture_Use::emission);
                }
            }
        }

        void add_node (const cgltf_node & node, int parent, Skeleton & skeleton, Node_Indices & indices)
        {
            const int index = int(skeleton.parents.size ());

            Joint_Pose rest;
            if (node.has_translation) rest.position = glm::make_vec3 (node.translation);
            if (node.has_scale)       rest.scale    = glm::make_vec3 (node.scale);
            if (node.has_rotation)    rest.rotation = glm::quat (node.rotation[3], node.rotation[0], node.rotation[1], node.rotation[2]);

            skeleton.parents.push_back (parent);
            skeleton.rest   .push_back (rest);
            skeleton.names  .push_back (node.name ? node.name : "");
            indices.emplace (&node, index);

            for (cgltf_size i = 0; i < node.children_count; ++i) add_node (*node.children[i], index, skeleton, indices);
        }

        void load_skeleton (const cgltf_data & data, const cgltf_skin & skin, Model & model)
        {
            Skeleton   & skeleton = model.skeleton;
            Node_Indices indices;

            for (cgltf_size i = 0; i < data.nodes_count; ++i) if (!data.nodes[i].parent) add_node (data.nodes[i], -1, skeleton, indices);

            for (cgltf_size i = 0; i < skin.joints_count; ++i)
            {
                glm::mat4 inverse { 1.f };
                if (skin.inverse_bind_matrices) cgltf_accessor_read_float (skin.inverse_bind_matrices, i, glm::value_ptr (inverse), 16);

                skeleton.joints      .push_back (indices.at (skin.joints[i]));
                skeleton.inverse_bind.push_back (inverse);
            }

            for (cgltf_size i = 0; i < data.animations_count; ++i)
            {
                const cgltf_animation & animation = data.animations[i];

                Animation_Clip & clip = model.clips.emplace_back ();
                clip.name = animation.name ? animation.name : "clip " + std::to_string (i);

                for (cgltf_size k = 0; k < animation.channels_count; ++k)
                {
                    const cgltf_animation_channel & channel = animation.channels[k];

                    Animation_Clip::Target target;

                    switch (channel.target_path)
                    {
                        case cgltf_animation_path_type_translation: target = Animation_Clip::Target::position; break;
                        case cgltf_animation_path_type_rotation:    target = Animation_Clip::Target::rotation; break;
                        case cgltf_animation_path_type_scale:       target = Animation_Clip::Target::scale;    break;
                        default: continue;                                      // morph targets: not supported
                    }

                    if (!channel.target_node) continue;

                    const cgltf_animation_sampler & sampler = *channel.sampler;

                    Animation_Clip::Track track { indices.at (channel.target_node), target, sampler.interpolation == cgltf_interpolation_type_step, {}, {} };

                    // Cubic splines store tangent, value, tangent: only the value is used.
                    const bool       cubic      = sampler.interpolation == cgltf_interpolation_type_cubic_spline;
                    const cgltf_size components = target == Animation_Clip::Target::rotation ? 4 : 3;

                    for (cgltf_size key = 0; key < sampler.input->count; ++key)
                    {
                        float     time = 0.f;
                        glm::vec4 value { 0.f };
                        cgltf_accessor_read_float (sampler.input,  key, &time, 1);
                        cgltf_accessor_read_float (sampler.output, cubic ? key * 3 + 1 : key, glm::value_ptr (value), components);

                        track.times .push_back (time);
                        track.values.push_back (value);
                    }

                    if (!track.times.empty ()) clip.duration = std::max (clip.duration, track.times.back ());

                    clip.tracks.push_back (std::move(track));
                }
            }
        }

    }

    std::shared_ptr< Model > load_gltf (const std::string & path)
    {
        cgltf_options options {};
        cgltf_data  * raw = nullptr;

        const cgltf_result parsed = cgltf_parse_file (&options, path.c_str (), &raw);

        const std::unique_ptr< cgltf_data, Deleter > data (raw);

        if (parsed != cgltf_result_success || cgltf_load_buffers (&options, raw, path.c_str ()) != cgltf_result_success || cgltf_validate (raw) != cgltf_result_success)
        {
            throw std::runtime_error ("Model: cannot load '" + path + "'");
        }

        auto model = std::make_shared< Model >();

        const cgltf_skin * skin = nullptr;

        std::vector< Vertex >        vertices;
        std::vector< Skin_Vertex >   skin_vertices;
        std::vector< std::uint32_t > indices;

        for (cgltf_size i = 0; i < data->nodes_count; ++i) if (data->nodes[i].mesh && data->nodes[i].skin) skin = data->nodes[i].skin;

        for (cgltf_size i = 0; i < data->nodes_count; ++i)
        {
            const cgltf_node & node = data->nodes[i];

            // With a skeleton, only what it moves; the node of a skinned mesh has no effect.
            if (!node.mesh || (skin && node.skin != skin)) continue;

            glm::mat4 placement { 1.f };
            if (!skin) cgltf_node_transform_world (&node, glm::value_ptr (placement));

            for (cgltf_size k = 0; k < node.mesh->primitives_count; ++k)
            {
                add_primitive (node.mesh->primitives[k], placement, skin != nullptr, vertices, skin_vertices, indices);
            }
        }

        if (vertices.empty ()) throw std::runtime_error ("Model: '" + path + "' has no triangles");

        if (skin)
        {
            if (skin->joints_count > 256) throw std::runtime_error ("Model: '" + path + "' has more than 256 bones");
            load_skeleton (*data, *skin, *model);
        }

        model->mesh = std::make_shared< Mesh >(vertices, indices, skin_vertices);

        load_textures (*data, path, *model);

        log_info ("Model: %s (%zu vertices, %zu triangles, %zu bones, %zu clips)",
                  path.c_str (), vertices.size (), indices.size () / 3, model->skeleton.joints.size (), model->clips.size ());

        return model;
    }

}
