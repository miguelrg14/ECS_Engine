// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "ui/Ui_Renderer.hpp"

#include "components/Ui_Components.hpp"
#include "renderer/Shader.hpp"
#include "renderer/Texture.hpp"
#include "ui/Font.hpp"

#include <glad/glad.h>

#include <glm/common.hpp>

#include <algorithm>
#include <array>
#include <cstddef>

namespace engine
{

    namespace
    {

        const char * const vertex_shader = R"(
            #version 330 core
            layout(location = 0) in vec4 rect;
            layout(location = 1) in vec4 place;
            layout(location = 2) in vec4 instance_color;
            layout(location = 3) in vec4 instance_color_end;
            layout(location = 4) in vec4 instance_border_color;
            layout(location = 5) in vec4 instance_shape;
            uniform vec2 screen;
            out vec2 point;                     // from the center, in pixels
            out vec2 uv;
            flat out vec2 half_size;
            flat out vec4 limits;
            flat out vec4 color;
            flat out vec4 color_end;
            flat out vec4 border_color;
            flat out vec4 shape;
            void main ()
            {
                vec2 corner = vec2(gl_VertexID & 1, gl_VertexID >> 1);

                // One pixel more at each side, for a soft edge.
                vec2 grown = rect.zw + 2.0;
                half_size  = rect.zw * 0.5;
                point      = (corner - 0.5) * grown;
                uv         = mix(place.xy, place.zw, point / max(rect.zw, vec2(0.001)) + 0.5);

                limits       = vec4(min(place.xy, place.zw), max(place.xy, place.zw));
                color        = instance_color;
                color_end    = instance_color_end;
                border_color = instance_border_color;
                shape        = instance_shape;

                vec2 pixel  = rect.xy + half_size + point;
                gl_Position = vec4(pixel.x / screen.x * 2.0 - 1.0, 1.0 - pixel.y / screen.y * 2.0, 0.0, 1.0);
            }
        )";

        const char * const fragment_shader = R"(
            #version 330 core
            in vec2 point;
            in vec2 uv;
            flat in vec2 half_size;
            flat in vec4 limits;
            flat in vec4 color;
            flat in vec4 color_end;
            flat in vec4 border_color;
            flat in vec4 shape;                 // rounding, border (or what a letter grows), letter
            uniform sampler2D image;
            out vec4 fragment_color;

            // Textures arrive in linear, and what is on the screen by now is not.
            vec3 to_screen (vec3 light)
            {
                return mix(light * 12.92, 1.055 * pow(max(light, vec3(0.0)), vec3(1.0 / 2.4)) - 0.055, step(0.0031308, light));
            }

            void main ()
            {
                // Half a pixel inside, or the other side of the texture would show at the edge.
                vec2 margin = min(0.5 / vec2(textureSize(image, 0)), (limits.zw - limits.xy) * 0.5);
                vec4 texel  = texture(image, clamp(uv, limits.xy + margin, limits.zw - margin));

                if (shape.z > 0.0)
                {
                    // The distance to the edge of the letter, in pixels of the screen.
                    float inside   = (texel.r - 128.0 / 255.0) * 255.0 / 128.0 * 8.0 * shape.z;
                    fragment_color = vec4(color.rgb, 1.0) * clamp(inside + shape.y + 0.5, 0.0, 1.0) * color.a;
                    return;
                }

                float rounding = min(shape.x, min(half_size.x, half_size.y));
                vec2  away     = abs(point) - half_size + rounding;
                float outside  = length(max(away, 0.0)) + min(max(away.x, away.y), 0.0) - rounding;
                float covered  = clamp(0.5 - outside, 0.0, 1.0);

                vec4 tone = mix(color, color_end, clamp(point.y / max(half_size.y * 2.0, 0.001) + 0.5, 0.0, 1.0));
                tone     *= vec4(to_screen(texel.rgb), texel.a);

                if (shape.y > 0.0) tone = mix(border_color, tone, clamp(0.5 - (outside + shape.y), 0.0, 1.0));

                fragment_color = vec4(tone.rgb, 1.0) * tone.a * covered;
            }
        )";

        constexpr glm::vec4 whole { 0.f, 0.f, 1.f, 1.f };

        /// Lighter under the mouse, darker when it is pressed.
        glm::vec3 react (const glm::vec3 & color, const Ui_Button * button)
        {
            return button ? glm::mix (color, glm::vec3(1.f), 0.22f * button->hover) * (1.f - 0.2f * button->press) : color;
        }

        float opacity_of (const Ui_Button * button) { return button && !button->enabled ? 0.4f : 1.f; }

    }

    Ui_Renderer::Ui_Renderer () = default;

    Ui_Renderer::~Ui_Renderer ()
    {
        if (!shader) return;

        glDeleteVertexArrays (1, &vao);
        glDeleteBuffers      (1, &buffer);
        glDeleteTextures     (1, &white);
    }

    void Ui_Renderer::draw (Registry & registry, const Ui_Screen & screen, std::uint32_t framebuffer, int width, int height)
    {
        instances.clear ();
        batches  .clear ();

        if (screen.items.empty ()) return;

        if (!shader)
        {
            shader = std::make_unique< Shader >(vertex_shader, fragment_shader, "ui");

            glGenVertexArrays (1, &vao);
            glGenBuffers      (1, &buffer);
            glBindVertexArray (vao);
            glBindBuffer      (GL_ARRAY_BUFFER, buffer);

            for (GLuint location = 0; location < 6; ++location)
            {
                glEnableVertexAttribArray (location);
                glVertexAttribPointer     (location, 4, GL_FLOAT, GL_FALSE, sizeof(Instance), reinterpret_cast< const void * >(std::size_t(location) * sizeof(glm::vec4)));
                glVertexAttribDivisor     (location, 1);
            }

            glBindVertexArray (0);

            constexpr std::array< std::uint8_t, 4 > pixel { 255, 255, 255, 255 };

            glGenTextures   (1, &white);
            glBindTexture   (GL_TEXTURE_2D, white);
            glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexImage2D    (GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data ());
        }

        for (const Ui_Item & item : screen.items)
        {
            const Ui_Button * button = registry.try_get< Ui_Button >(item.entity);
            const Ui_Image  * image  = registry.try_get< Ui_Image  >(item.entity);

            if (image)                                                     add_image (item, *image, button);
            if (const auto * bar  = registry.try_get< Ui_Bar  >(item.entity)) add_bar  (item, *bar, button);
            if (const auto * text = registry.try_get< Ui_Text >(item.entity)) add_text (item, *text);
            if (button && button->focused)                                 add_focus (item, image ? image->rounding : 8.f);
        }

        send (framebuffer, width, height);
    }

    void Ui_Renderer::add (std::uint32_t texture, const Instance & instance)
    {
        if (batches.empty () || batches.back ().texture != texture) batches.push_back ({ texture, instances.size () });

        instances.push_back (instance);
    }

    void Ui_Renderer::add_image (const Ui_Item & item, const Ui_Image & image, const Ui_Button * button)
    {
        const float opacity = image.opacity * item.opacity * opacity_of (button);

        const glm::vec3 color = react (image.color, button);

        Instance instance;
        instance.rect         = { item.rect.position, item.rect.size };
        instance.place        = whole;
        instance.color        = { color, opacity };
        instance.color_end    = { image.gradient ? react (image.color_end, button) : color, opacity };
        instance.border_color = { react (image.border_color, button), opacity };
        instance.shape        = { image.rounding * item.scale, image.border * item.scale, 0.f, 0.f };

        if (!image.texture) { add (white, instance); return; }

        const glm::vec2     pixels  = glm::max (glm::vec2(image.texture->get_width (), image.texture->get_height ()), glm::vec2(1.f));
        const std::uint32_t texture = image.texture->get_id ();

        if (image.slice > 0.f && pixels.x > 1.f)
        {
            // Nine parts: the corners keep their size, and only what is between them is stretched.

            const float corner = std::min (image.slice * item.scale, std::min (item.rect.size.x, item.rect.size.y) * 0.5f);
            const glm::vec2 cut = glm::min (glm::vec2(image.slice) / pixels, glm::vec2(0.5f));

            const std::array< float, 4 > x { 0.f, corner, item.rect.size.x - corner, item.rect.size.x };
            const std::array< float, 4 > y { 0.f, corner, item.rect.size.y - corner, item.rect.size.y };
            const std::array< float, 4 > u { 0.f, cut.x, 1.f - cut.x, 1.f };
            const std::array< float, 4 > v { 0.f, cut.y, 1.f - cut.y, 1.f };

            instance.shape = glm::vec4(0.f);

            const glm::vec4 top = instance.color, bottom = instance.color_end;

            for (std::size_t row = 0; row < 3; ++row)
            {
                for (std::size_t column = 0; column < 3; ++column)
                {
                    if (x[column + 1] - x[column] <= 0.f || y[row + 1] - y[row] <= 0.f) continue;

                    instance.rect      = { item.rect.position.x + x[column], item.rect.position.y + y[row], x[column + 1] - x[column], y[row + 1] - y[row] };
                    instance.place     = { u[column], 1.f - v[row], u[column + 1], 1.f - v[row + 1] };
                    instance.color     = glm::mix (top, bottom, y[row    ] / item.rect.size.y);
                    instance.color_end = glm::mix (top, bottom, y[row + 1] / item.rect.size.y);
                    add (texture, instance);
                }
            }
            return;
        }

        if (image.keep_aspect)
        {
            const glm::vec2 size = pixels * std::min (item.rect.size.x / pixels.x, item.rect.size.y / pixels.y);

            instance.rect = { item.rect.center () - size * 0.5f, size };
        }

        instance.place = { 0.f, 1.f, 1.f, 0.f };                // the first row is the one at the bottom
        add (texture, instance);
    }

    void Ui_Renderer::add_bar (const Ui_Item & item, const Ui_Bar & bar, const Ui_Button * button)
    {
        const float   value  = std::clamp (bar.value, 0.f, 1.f);
        const Ui_Rect inside = item.rect.grown (glm::vec2(-bar.padding * item.scale));

        if (inside.size.x <= 0.f || inside.size.y <= 0.f) return;

        const float opacity = item.opacity * opacity_of (button);

        Instance instance;
        instance.place        = whole;
        instance.color        = { react (bar.color,     button), opacity };
        instance.color_end    = { react (bar.color_end, button), opacity };
        instance.border_color = glm::vec4(0.f);
        instance.shape        = { bar.rounding * item.scale, 0.f, 0.f, 0.f };
        instance.rect         = bar.vertical ? glm::vec4(inside.position.x, inside.position.y + inside.size.y * (1.f - value), inside.size.x, inside.size.y * value)
                                             : glm::vec4(inside.position, inside.size.x * value, inside.size.y);

        if (value > 0.f) add (white, instance);

        if (!button) return;

        // What the player drags.

        const float     thick = (bar.vertical ? item.rect.size.x : item.rect.size.y) * 1.25f;
        const glm::vec2 along = bar.vertical ? glm::vec2(inside.center ().x, instance.rect.y) : glm::vec2(inside.position.x + inside.size.x * value, inside.center ().y);

        instance.rect  = { along - thick * 0.5f, thick, thick };
        instance.color = instance.color_end = { react (glm::vec3(1.f), button), opacity };
        instance.shape = { thick * 0.5f, 0.f, 0.f, 0.f };
        add (white, instance);
    }

    void Ui_Renderer::add_text (const Ui_Item & item, const Ui_Text & text)
    {
        if (!text.font && !font_tried) { default_font = Font::from_system (); font_tried = true; }

        Font * const font = text.font ? text.font.get () : default_font.get ();

        if (!font || text.text.empty () || text.size <= 0.f) return;

        font->prepare (jobs);

        const float size = text.size * item.scale;

        const Text_Layout layout = lay_out_text (*font, text.text, size, text.wrap ? item.rect.size.x : 0.f, text.alignment.x);

        // At a whole pixel, or small letters would be blurred.
        const glm::vec2 corner = glm::floor (item.rect.position + (item.rect.size - layout.size) * text.alignment + 0.5f);

        const std::uint32_t texture = font->get_texture ();
        const glm::vec2     atlas   (Font::atlas_width, font->get_atlas_height ());
        const float         scale   = size / Font::base_size;

        Instance instance;
        instance.border_color = glm::vec4(0.f);

        const auto add_letters = [&] (const glm::vec3 & color, float grown)
        {
            instance.color = instance.color_end = { color, item.opacity };
            instance.shape = { 0.f, grown, scale, 0.f };

            for (const Text_Layout::Letter & letter : layout.letters)
            {
                instance.rect  = { corner + letter.position, letter.size };
                instance.place = { letter.place / atlas, (letter.place + letter.place_size) / atlas };
                add (texture, instance);
            }
        };

        // The outlines first, or the one of each letter would cover the letter before.
        if (text.outline > 0.f) add_letters (text.outline_color, std::min (text.outline * item.scale, float(Font::border - 1) * scale));

        add_letters (text.color, 0.f);
    }

    void Ui_Renderer::add_focus (const Ui_Item & item, float rounding)
    {
        const float   gap  = 7.f * item.scale;
        const Ui_Rect ring = item.rect.grown (glm::vec2(gap));

        Instance instance;
        instance.rect         = { ring.position, ring.size };
        instance.place        = whole;
        instance.color        = glm::vec4(1.f, 1.f, 1.f, 0.f);
        instance.color_end    = instance.color;
        instance.border_color = glm::vec4(1.f, 1.f, 1.f, 0.95f * item.opacity);
        instance.shape        = { rounding * item.scale + gap, std::max (3.f * item.scale, 1.f), 0.f, 0.f };
        add (white, instance);
    }

    void Ui_Renderer::send (std::uint32_t framebuffer, int width, int height)
    {
        if (instances.empty ()) return;

        glBindFramebuffer (GL_FRAMEBUFFER, framebuffer);
        glViewport        (0, 0, width, height);

        glBindBuffer (GL_ARRAY_BUFFER, buffer);
        glBufferData (GL_ARRAY_BUFFER, GLsizeiptr(instances.size () * sizeof(Instance)), instances.data (), GL_STREAM_DRAW);

        shader->bind ();
        shader->set  ("screen", glm::vec2(width, height));
        shader->set  ("image",  0);

        glDisable       (GL_DEPTH_TEST);
        glDisable       (GL_CULL_FACE);
        glEnable        (GL_BLEND);
        glBlendFunc     (GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        glActiveTexture (GL_TEXTURE0);

        glBindVertexArray (vao);

        for (std::size_t i = 0; i < batches.size (); ++i)
        {
            const std::size_t end = i + 1 < batches.size () ? batches[i + 1].first : instances.size ();

            // Without glDrawArraysInstancedBaseInstance (OpenGL 4.2), the attributes start where the batch does.
            for (GLuint location = 0; location < 6; ++location)
            {
                glVertexAttribPointer (location, 4, GL_FLOAT, GL_FALSE, sizeof(Instance),
                                       reinterpret_cast< const void * >(batches[i].first * sizeof(Instance) + std::size_t(location) * sizeof(glm::vec4)));
            }

            glBindTexture         (GL_TEXTURE_2D, batches[i].texture);
            glDrawArraysInstanced (GL_TRIANGLE_STRIP, 0, 4, GLsizei(end - batches[i].first));
        }

        glBindVertexArray (0);
        glDisable         (GL_BLEND);
        glEnable          (GL_DEPTH_TEST);
        glEnable          (GL_CULL_FACE);
        glBindFramebuffer (GL_FRAMEBUFFER, 0);
    }

}
