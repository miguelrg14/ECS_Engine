// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.
//
// Physically based surface (see lit.frag). Lighting is computed in world space.

#version 330 core

layout(location = 0) in vec3 vertex_position;
layout(location = 1) in vec3 vertex_normal;
layout(location = 2) in vec2 vertex_uv;
layout(location = 3) in mat4 model_matrix;           // one per instance (locations 3 to 6)

uniform mat4 view_matrix;
uniform mat4 projection_matrix;

struct Material
{
    vec3  color;
    vec2  uv_tiling;
    float metallic;
    float roughness;
    float emission;
};

uniform Material material;

out vec3 world_position;
out vec3 world_normal;
out vec2 texture_uv;

/// Normals need the inverse transpose, so non-uniform scales keep them perpendicular.
/// The cofactor matrix is the same up to a scale, without computing an inverse.
mat3 normal_matrix_of (mat3 m)
{
    mat3 cofactors = mat3(cross(m[1], m[2]), cross(m[2], m[0]), cross(m[0], m[1]));

    return dot(cofactors[0], m[0]) < 0.0 ? -cofactors : cofactors;
}

void main ()
{
    vec4 position = model_matrix * vec4(vertex_position, 1.0);

    world_position = position.xyz;
    world_normal   = normal_matrix_of (mat3(model_matrix)) * vertex_normal;
    texture_uv     = vertex_uv * material.uv_tiling;

    gl_Position    = projection_matrix * view_matrix * position;
}
