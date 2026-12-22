// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.
//
// Physically based surface: Cook-Torrance with GGX, metallic and roughness. Lit by up to
// 16 point lights, a sun with shadows, and a sky and ground ambient. The output is linear
// and has no upper limit; the renderer applies tone mapping at the end.

#version 330 core

const int   max_lights = 16;            // same number as Renderer::max_lights
const float pi         = 3.14159265;

struct Light
{
    vec3  position;
    vec3  color;                        // times the intensity
    float radius;
};

struct Material
{
    vec3  color;
    vec2  uv_tiling;
    float metallic;
    float roughness;
    float emission;
};

uniform Light           lights[max_lights];
uniform int             light_count;

uniform vec3            sun_direction;
uniform vec3            sun_color;
uniform bool            shadows_enabled;
uniform mat4            shadow_matrix;
uniform sampler2DShadow shadow_map;

uniform vec3            sky_color;
uniform vec3            ground_color;

uniform Material        material;
uniform sampler2D       albedo_texture;
uniform vec3            camera_position;

uniform bool            fog_enabled;
uniform float           fog_start;
uniform float           fog_end;
uniform vec3            fog_color;

in vec3 world_position;
in vec3 world_normal;
in vec2 texture_uv;

out vec4 fragment_color;

/// Light that a surface sends to the eye, from light that arrives along L.
vec3 reflected (vec3 N, vec3 V, vec3 L, vec3 light, vec3 albedo, vec3 f0, float roughness)
{
    float n_dot_l = dot(N, L);

    if (n_dot_l <= 0.0) return vec3(0.0);

    vec3  H       = normalize(L + V);
    float n_dot_v = max(dot(N, V), 1e-4);
    float n_dot_h = max(dot(N, H), 0.0);
    float v_dot_h = max(dot(V, H), 0.0);

    // How many microfacets point to H.
    float a2 = pow(roughness, 4.0);
    float d  = n_dot_h * n_dot_h * (a2 - 1.0) + 1.0;
    float D  = a2 / (pi * d * d);

    // How many are not hidden by others (Smith), divided by 4 (N.L) (N.V).
    float k  = (roughness + 1.0) * (roughness + 1.0) / 8.0;
    float G  = 0.25 / ((n_dot_l * (1.0 - k) + k) * (n_dot_v * (1.0 - k) + k));

    // How much they reflect: everything at grazing angles (Schlick).
    vec3  F  = f0 + (1.0 - f0) * pow(1.0 - v_dot_h, 5.0);

    // What is not reflected enters the surface and comes out as its colour; not in metals.
    vec3 diffuse = (1.0 - F) * (1.0 - material.metallic) * albedo / pi;

    return (diffuse + D * G * F) * light * n_dot_l;
}

/// 0 in the shadow of the sun, 1 in the light, something between at the edges.
float sun_visibility (vec3 N)
{
    if (!shadows_enabled) return 1.0;

    // A point a bit off the surface does not shadow itself.
    vec3 p = (shadow_matrix * vec4(world_position + N * 0.04, 1.0)).xyz;

    if (p.z > 1.0) return 1.0;

    vec2  texel = 1.0 / vec2(textureSize(shadow_map, 0));
    float sum   = 0.0;

    for (int y = -1; y <= 1; ++y)
    {
        for (int x = -1; x <= 1; ++x) sum += texture(shadow_map, vec3(p.xy + vec2(x, y) * texel, p.z));
    }

    return sum / 9.0;
}

void main ()
{
    vec4 texel     = texture(albedo_texture, texture_uv);
    vec3 albedo    = texel.rgb * material.color;
    float roughness = clamp(material.roughness, 0.05, 1.0);

    vec3 to_camera = camera_position - world_position;
    vec3 V         = normalize(to_camera);
    vec3 N         = normalize(world_normal);

    // Lights both faces of thin geometry (leaves, cloth).
    if (!gl_FrontFacing) N = -N;

    // Reflectance looking straight at it: 4 % for most materials, the colour itself for metals.
    vec3 f0    = mix(vec3(0.04), albedo, material.metallic);
    vec3 color = albedo * material.emission;

    if (dot(sun_color, sun_color) > 0.0)
    {
        color += reflected (N, V, -sun_direction, sun_color, albedo, f0, roughness) * sun_visibility (N);
    }

    for (int i = 0; i < light_count; ++i)
    {
        vec3  to_light = lights[i].position - world_position;
        float distance = length(to_light);

        // Inverse square, brought to exactly zero at the radius.
        float window      = clamp(1.0 - pow(distance / lights[i].radius, 4.0), 0.0, 1.0);
        float attenuation = window * window / (distance * distance + 1.0);

        color += reflected (N, V, to_light / distance, lights[i].color * attenuation, albedo, f0, roughness);
    }

    // Ambient: sky above and ground below, for the diffuse part and for the reflection.
    vec3 fresnel    = f0 + (max(vec3(1.0 - roughness), f0) - f0) * pow(1.0 - max(dot(N, V), 0.0), 5.0);
    vec3 irradiance = mix(ground_color, sky_color, N.y * 0.5 + 0.5);
    vec3 reflection = mix(ground_color, sky_color, smoothstep(-roughness - 0.05, roughness + 0.05, reflect(-V, N).y));

    color += (1.0 - fresnel) * (1.0 - material.metallic) * albedo * irradiance + fresnel * reflection;

    if (fog_enabled)
    {
        float fog = clamp((length(to_camera) - fog_start) / (fog_end - fog_start), 0.0, 1.0);

        color = mix(color, fog_color, fog);
    }

    fragment_color = vec4(color, texel.a);
}
