// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Screen_Pass.hpp"

#include <glad/glad.h>

#include <stdexcept>
#include <string>

namespace engine
{

    const char * const screen_vertex_shader = R"(
        #version 330 core
        out vec2 uv;
        void main ()
        {
            uv          = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0;
            gl_Position = vec4(uv * 2.0 - 1.0, 1.0, 1.0);
        }
    )";

    void draw_screen_triangle (std::uint32_t empty_vao)
    {
        glBindVertexArray (empty_vao);
        glDrawArrays      (GL_TRIANGLES, 0, 3);
    }

    std::uint32_t create_target_texture (unsigned internal_format, int width, int height)
    {
        const bool is_depth = internal_format == GL_DEPTH_COMPONENT24;

        GLuint texture = 0;
        glGenTextures   (1, &texture);
        glBindTexture   (GL_TEXTURE_2D, texture);
        glTexImage2D    (GL_TEXTURE_2D, 0, GLint(internal_format), width, height, 0, is_depth ? GL_DEPTH_COMPONENT : GL_RGBA, GL_FLOAT, nullptr);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, is_depth ? GL_NEAREST : GL_LINEAR);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, is_depth ? GL_NEAREST : GL_LINEAR);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        return texture;
    }

    void check_framebuffer (const char * name)
    {
        if (glCheckFramebufferStatus (GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        {
            throw std::runtime_error (std::string("Renderer: the driver rejects the ") + name);
        }
    }

}
