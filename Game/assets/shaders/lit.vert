// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.
//
// Physically based surface (see lit.frag). Lighting is computed in world space.

#version 330 core

layout(location = 0) in vec3 vertex_position;
layout(location = 1) in vec3 vertex_normal;
layout(location = 2) in vec2 vertex_uv;
layout(location = 3) in mat4 model_matrix;           // one per instance (locations 3 to 6)
layout(location = 7) in uvec4 joints;                // bones that move the vertex
layout(location = 8) in vec4 weights;

uniform mat4 view_matrix;
uniform mat4 projection_matrix;
uniform samplerBuffer bone_matrices;                 // bones of every object of the frame

struct Material
{
    vec3  color;
    vec2  uv_tiling;
    float normal_strength;
    float metallic;
    float roughness;
    float emission;
    bool  has_emission_map;
};

uniform Material material;

out vec3 world_position;
out vec3 world_normal;
out vec2 texture_uv;

mat4 bone (int i)
{
    return mat4(texelFetch(bone_matrices, i * 4),     texelFetch(bone_matrices, i * 4 + 1),
                texelFetch(bone_matrices, i * 4 + 2), texelFetch(bone_matrices, i * 4 + 3));
}

/// From the mesh to the world. The renderer writes in the last row, always 0 0 0 1, where
/// the bones of the object start; 0 means that it has none.
mat4 placement ()
{
    mat4 model = model_matrix;
    int  first = int(model[0][3]) - 1;

    model[0][3] = 0.0;

    if (first < 0) return model;

    return model * (weights.x * bone (first + int(joints.x)) + weights.y * bone (first + int(joints.y))
                  + weights.z * bone (first + int(joints.z)) + weights.w * bone (first + int(joints.w)));
}

/// Normals need the inverse transpose, so non-uniform scales keep them perpendicular.
/// The cofactor matrix is the same up to a scale, without computing an inverse.
mat3 normal_matrix_of (mat3 m)
{
    mat3 cofactors = mat3(cross(m[1], m[2]), cross(m[2], m[0]), cross(m[0], m[1]));

    return dot(cofactors[0], m[0]) < 0.0 ? -cofactors : cofactors;
}

void main ()
{
    mat4 model    = placement ();
    vec4 position = model * vec4(vertex_position, 1.0);

    world_position = position.xyz;
    world_normal   = normal_matrix_of (mat3(model)) * vertex_normal;
    texture_uv     = vertex_uv * material.uv_tiling;

    gl_Position    = projection_matrix * view_matrix * position;
}
