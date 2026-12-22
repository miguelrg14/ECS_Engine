// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "renderer/Render_Target.hpp"

#include <glad/glad.h>

#include <algorithm>
#include <stdexcept>
#include <string>

namespace engine
{

    namespace
    {

        void check_complete (const char * name)
        {
            if (glCheckFramebufferStatus (GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            {
                throw std::runtime_error (std::string("Render_Target: the driver rejects the ") + name);
            }
        }

    }

    // ------------------------------------------------------------------------
    // Hdr_Target

    Hdr_Target::~Hdr_Target ()
    {
        release ();
    }

    void Hdr_Target::release ()
    {
        glDeleteFramebuffers  (1, &scene_buffer   );
        glDeleteFramebuffers  (1, &resolved_buffer);
        glDeleteRenderbuffers (1, &scene_color    );
        glDeleteRenderbuffers (1, &scene_depth    );
        glDeleteTextures      (1, &resolved_color );
    }

    void Hdr_Target::resize (int new_width, int new_height)
    {
        if (new_width == width && new_height == height) return;

        release ();

        width  = new_width;
        height = new_height;

        GLint max_samples = 0;
        glGetIntegerv (GL_MAX_SAMPLES, &max_samples);

        const GLsizei samples = std::min (max_samples, 4);

        glGenFramebuffers  (1, &scene_buffer);
        glBindFramebuffer  (GL_FRAMEBUFFER, scene_buffer);

        glGenRenderbuffers (1, &scene_color);
        glBindRenderbuffer (GL_RENDERBUFFER, scene_color);
        glRenderbufferStorageMultisample (GL_RENDERBUFFER, samples, GL_RGBA16F, width, height);
        glFramebufferRenderbuffer        (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, scene_color);

        glGenRenderbuffers (1, &scene_depth);
        glBindRenderbuffer (GL_RENDERBUFFER, scene_depth);
        glRenderbufferStorageMultisample (GL_RENDERBUFFER, samples, GL_DEPTH_COMPONENT24, width, height);
        glFramebufferRenderbuffer        (GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, scene_depth);

        check_complete ("scene buffer");

        glGenFramebuffers  (1, &resolved_buffer);
        glBindFramebuffer  (GL_FRAMEBUFFER, resolved_buffer);

        glGenTextures   (1, &resolved_color);
        glBindTexture   (GL_TEXTURE_2D, resolved_color);
        glTexImage2D    (GL_TEXTURE_2D, 0, GL_RGBA16F, width, height, 0, GL_RGBA, GL_FLOAT, nullptr);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glFramebufferTexture2D (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, resolved_color, 0);

        check_complete ("resolved buffer");

        glBindFramebuffer (GL_FRAMEBUFFER, 0);
    }

    void Hdr_Target::bind () const
    {
        glBindFramebuffer (GL_FRAMEBUFFER, scene_buffer);
        glViewport        (0, 0, width, height);
    }

    void Hdr_Target::resolve (unsigned unit) const
    {
        glBindFramebuffer (GL_READ_FRAMEBUFFER, scene_buffer   );
        glBindFramebuffer (GL_DRAW_FRAMEBUFFER, resolved_buffer);
        glBlitFramebuffer (0, 0, width, height, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        glBindFramebuffer (GL_FRAMEBUFFER, 0);

        glActiveTexture (GL_TEXTURE0 + unit);
        glBindTexture   (GL_TEXTURE_2D, resolved_color);
    }

    // ------------------------------------------------------------------------
    // Shadow_Map

    Shadow_Map::Shadow_Map (int given_size)
    :
        size(given_size)
    {
        glGenTextures   (1, &texture);
        glBindTexture   (GL_TEXTURE_2D, texture);
        glTexImage2D    (GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, size, size, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);

        // Outside the map everything is lit.
        const float far_away[] = { 1.f, 1.f, 1.f, 1.f };
        glTexParameteri  (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
        glTexParameteri  (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
        glTexParameterfv (GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, far_away);

        // Sampling compares with a depth, and the filter averages the four results.
        glTexParameteri  (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,   GL_LINEAR);
        glTexParameteri  (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER,   GL_LINEAR);
        glTexParameteri  (GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
        glTexParameteri  (GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);

        glGenFramebuffers      (1, &buffer);
        glBindFramebuffer      (GL_FRAMEBUFFER, buffer);
        glFramebufferTexture2D (GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, texture, 0);
        glDrawBuffer           (GL_NONE);
        glReadBuffer           (GL_NONE);

        check_complete ("shadow map");

        glBindFramebuffer (GL_FRAMEBUFFER, 0);
    }

    Shadow_Map::~Shadow_Map ()
    {
        glDeleteFramebuffers (1, &buffer );
        glDeleteTextures     (1, &texture);
    }

    void Shadow_Map::bind () const
    {
        glBindFramebuffer (GL_FRAMEBUFFER, buffer);
        glViewport        (0, 0, size, size);
        glClear           (GL_DEPTH_BUFFER_BIT);
    }

    void Shadow_Map::bind_texture (unsigned unit) const
    {
        glActiveTexture (GL_TEXTURE0 + unit);
        glBindTexture   (GL_TEXTURE_2D, texture);
    }

}
