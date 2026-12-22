// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.
//
// Physically based surface: Cook-Torrance with GGX, metallic and roughness. Lit by up to
// 16 point lights, a sun with cascaded shadows, and the light of the sky, which comes from
// cube maps. The output is linear and has no upper limit; the renderer applies tone mapping at the end.

#version 330 core

const int   max_lights        = 16;     // same number as Renderer::max_lights
const int   cascade_count     = 4;      // same number as Renderer::cascade_count
const int   reflection_levels = 6;      // same number as Sky::reflection_levels
const float pi                = 3.14159265;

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
    float normal_strength;
    float metallic;
    float roughness;
    float emission;
    bool  has_emission_map;
};

uniform Light                lights[max_lights];
uniform int                  light_count;

uniform vec3                 sun_direction;
uniform vec3                 sun_color;
uniform bool                 shadows_enabled;
uniform mat4                 shadow_matrices[cascade_count];
uniform float                shadow_texels[cascade_count];      // size of a texel in the world
uniform float                shadow_distance;
uniform sampler2DArrayShadow shadow_map;
uniform bool                 show_cascades;

uniform samplerCube          sky_map;
uniform samplerCube          irradiance_map;
uniform samplerCube          reflection_map;
uniform float                ambient;

uniform bool                 occlusion_enabled;
uniform sampler2D            occlusion_map;                     // visibility, distance to the camera
uniform vec2                 screen_size;

uniform Material             material;
uniform sampler2D            albedo_texture;
uniform sampler2D            normal_map;
uniform sampler2D            surface_map;
uniform sampler2D            emission_map;
uniform vec3                 camera_position;

uniform bool                 fog_enabled;
uniform bool                 fog_from_sky;
uniform float                fog_start;
uniform float                fog_end;
uniform vec3                 fog_color;

in vec3 world_position;
in vec3 world_normal;
in vec2 texture_uv;

out vec4 fragment_color;

/// What the textures and the material say about this point.
struct Surface
{
    vec3  N;
    vec3  albedo;
    vec3  f0;                           // reflectance looking straight at it
    float metallic;
    float roughness;
    float visibility;                   // of the sky, from the texture
};

/// The normal with the relief of the normal map. The axes of the texture come from how it changes
/// on the screen, so the meshes do not store tangents (Christian Schueler, "Followup: Normal
/// Mapping Without Precomputed Tangents").
vec3 relief (vec3 N)
{
    vec3 across = dFdx(world_position), down    = dFdy(world_position);
    vec2 uv_across = dFdx(texture_uv),  uv_down = dFdy(texture_uv);

    vec3 a = cross(down, N), b = cross(N, across);
    vec3 T = a * uv_across.x + b * uv_down.x;
    vec3 B = a * uv_across.y + b * uv_down.y;

    float scale = inversesqrt(max(max(dot(T, T), dot(B, B)), 1e-20));
    vec3  local = texture(normal_map, texture_uv).xyz * 2.0 - 1.0;

    local.xy *= material.normal_strength;

    return normalize(mat3(T * scale, B * scale, N) * local);
}

/// Light that a surface sends to the eye, from light that arrives along L.
vec3 reflected (Surface s, vec3 V, vec3 L, vec3 light)
{
    float n_dot_l = dot(s.N, L);

    if (n_dot_l <= 0.0) return vec3(0.0);

    vec3  H       = normalize(L + V);
    float n_dot_v = max(dot(s.N, V), 1e-4);
    float n_dot_h = max(dot(s.N, H), 0.0);
    float v_dot_h = clamp(dot(V, H), 0.0, 1.0);        // over 1 by rounding, pow would not give a number

    // How many microfacets point to H.
    float a2 = pow(s.roughness, 4.0);
    float d  = n_dot_h * n_dot_h * (a2 - 1.0) + 1.0;
    float D  = a2 / (pi * d * d);

    // How many are not hidden by others (Smith), divided by 4 (N.L) (N.V).
    float k  = (s.roughness + 1.0) * (s.roughness + 1.0) / 8.0;
    float G  = 0.25 / ((n_dot_l * (1.0 - k) + k) * (n_dot_v * (1.0 - k) + k));

    // How much they reflect: everything at grazing angles (Schlick).
    vec3  F  = s.f0 + (1.0 - s.f0) * pow(1.0 - v_dot_h, 5.0);

    // What is not reflected enters the surface and comes out as its colour; not in metals.
    vec3 diffuse = (1.0 - F) * (1.0 - s.metallic) * s.albedo / pi;

    return (diffuse + D * G * F) * light * n_dot_l;
}

/// 0 in the shadow of the sun, 1 in the light, something between at the edges. `cascade` is the
/// shadow map used, or -1.
float sun_visibility (vec3 N, float distance, out int cascade)
{
    cascade = -1;

    if (!shadows_enabled || distance > shadow_distance) return 1.0;

    // The first map that contains the point, which is the most detailed one.
    for (int i = 0; i < cascade_count; ++i)
    {
        // A point a bit off the surface does not shadow itself.
        vec3  p      = (shadow_matrices[i] * vec4(world_position + N * (0.015 + shadow_texels[i] * 1.5), 1.0)).xyz;
        vec2  texel  = 1.0 / vec2(textureSize(shadow_map, 0).xy);
        vec2  inside = 0.5 - abs(p.xy - 0.5);

        if (min(inside.x, inside.y) < texel.x * 2.0) continue;

        float sum = 0.0;

        for (int y = -1; y <= 1; ++y)
        {
            for (int x = -1; x <= 1; ++x) sum += texture(shadow_map, vec4(p.xy + vec2(x, y) * texel, float(i), min(p.z, 1.0)));
        }

        cascade = i;

        // The last shadows fade away instead of ending in a line.
        return mix(sum / 9.0, 1.0, smoothstep(0.85, 1.0, distance / shadow_distance));
    }

    return 1.0;
}

/// How much light from the sky reaches this point, from the ambient occlusion of the screen. It has half
/// the resolution: of the four nearest values, counts the ones at the same distance as this point.
float sky_visibility ()
{
    if (!occlusion_enabled) return 1.0;

    ivec2 last  = textureSize(occlusion_map, 0) - 1;
    vec2  p     = gl_FragCoord.xy / screen_size * vec2(last + 1) - 0.5;
    vec2  part  = fract(p);
    float own   = 1.0 / gl_FragCoord.w;
    vec2  sum   = vec2(0.0);

    for (int i = 0; i < 4; ++i)
    {
        ivec2 corner = ivec2(i & 1, i >> 1);
        vec2  here   = texelFetch(occlusion_map, clamp(ivec2(floor(p)) + corner, ivec2(0), last), 0).rg;
        vec2  near   = mix(1.0 - part, part, vec2(corner));

        sum += vec2(here.r, 1.0) * (near.x * near.y + 0.01) / (0.01 + abs(here.g - own) / own);
    }

    return sum.x / sum.y;
}

/// Light from the sky: from every direction for the matte part, and from the mirrored one.
vec3 sky_light (Surface s, vec3 V, float visibility)
{
    float n_dot_v    = max(dot(s.N, V), 0.0);
    vec3  irradiance = texture(irradiance_map, s.N).rgb;
    vec3  reflection = textureLod(reflection_map, reflect(-V, s.N), s.roughness * float(reflection_levels - 1)).rgb;

    // How much the microfacets reflect in total: curve by Brian Karis, "Physically Based Shading on Mobile".
    vec4  r     = s.roughness * vec4(-1.0, -0.0275, -0.572, 0.022) + vec4(1.0, 0.0425, 1.04, -0.04);
    float a     = min(r.x * r.x, exp2(-9.28 * n_dot_v)) * r.x + r.y;
    vec2  scale = vec2(-1.04, 1.04) * a + r.zw;
    vec3  mirror = s.f0 * scale.x + scale.y;

    // A corner hides less from a mirror than from a matte surface (Sebastien Lagarde).
    float mirror_visibility = clamp(pow(n_dot_v + visibility, exp2(-16.0 * s.roughness - 1.0)) - 1.0 + visibility, 0.0, 1.0);

    return ((1.0 - mirror) * (1.0 - s.metallic) * s.albedo * irradiance * visibility + mirror * reflection * mirror_visibility) * ambient;
}

void main ()
{
    vec4 texel     = texture(albedo_texture, texture_uv);
    vec3 values    = texture(surface_map,    texture_uv).rgb;
    vec3 to_camera = camera_position - world_position;
    vec3 V         = normalize(to_camera);
    vec3 N         = normalize(world_normal);

    // Lights both faces of thin geometry (leaves, cloth).
    if (!gl_FrontFacing) N = -N;

    Surface s;
    s.N          = relief (N);
    s.albedo     = texel.rgb * material.color;
    s.metallic   = material.metallic * values.b;
    s.visibility = values.r;
    s.f0         = mix(vec3(0.04), s.albedo, s.metallic);           // 4 % for most materials, the colour itself for metals

    // Relief smaller than a pixel would sparkle: it counts as roughness (Kaplanyan and Tokuyoshi).
    vec3  change = fwidth(s.N);
    float rough  = clamp(material.roughness * values.g, 0.05, 1.0);
    s.roughness  = pow(clamp(pow(rough, 4.0) + min(dot(change, change) * 0.25, 0.18), 0.0, 1.0), 0.25);

    vec3 color = (material.has_emission_map ? texture(emission_map, texture_uv).rgb : s.albedo) * material.emission;

    int cascade = -1;

    if (dot(sun_color, sun_color) > 0.0)
    {
        color += reflected (s, V, -sun_direction, sun_color) * sun_visibility (N, 1.0 / gl_FragCoord.w, cascade);
    }

    for (int i = 0; i < light_count; ++i)
    {
        vec3  to_light = lights[i].position - world_position;
        float distance = length(to_light);

        // Inverse square, brought to exactly zero at the radius.
        float window      = clamp(1.0 - pow(distance / lights[i].radius, 4.0), 0.0, 1.0);
        float attenuation = window * window / (distance * distance + 1.0);

        color += reflected (s, V, to_light / distance, lights[i].color * attenuation);
    }

    color += sky_light (s, V, s.visibility * sky_visibility ());

    if (show_cascades && cascade >= 0) color *= mix(vec3(1.0), vec3(cascade == 0 || cascade == 3, cascade == 1 || cascade == 3, cascade == 2), 0.6);

    if (fog_enabled)
    {
        float fog = clamp((length(to_camera) - fog_start) / (fog_end - fog_start), 0.0, 1.0);

        // With a sky, the colour that it has at the horizon in that direction: the same as in Sky.cpp.
        vec3 far_color = fog_from_sky ? textureLod(sky_map, normalize(vec3(-V.x, max(-V.y, 0.06), -V.z)), 3.0).rgb : fog_color;

        color = mix(color, far_color, fog);
    }

    fragment_color = vec4(color, texel.a);
}
