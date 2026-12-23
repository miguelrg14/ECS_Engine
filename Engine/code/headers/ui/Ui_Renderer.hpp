// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "ui/Ui_Layout.hpp"

#include <cstdint>
#include <memory>
#include <vector>

#include <glm/vec4.hpp>

namespace engine
{

    class Font;
    class Job_System;
    class Shader;

    struct Ui_Bar;
    struct Ui_Button;
    struct Ui_Image;
    struct Ui_Text;

    /// Draws an interface over what is already in a framebuffer. Everything is a rectangle, an
    /// instance of the same square: the ones in a row with the same texture go in one call.
    class Ui_Renderer
    {
        struct Instance
        {
            glm::vec4 rect;                         // corner and size, in pixels
            glm::vec4 place;                        // two corners in the texture, from 0 to 1
            glm::vec4 color;
            glm::vec4 color_end;                    // at the bottom
            glm::vec4 border_color;
            glm::vec4 shape;                        // rounding, border, pixels of the screen per pixel of the letter (0: not a letter), -
        };

        struct Batch
        {
            std::uint32_t texture;
            std::size_t   first;
        };

        std::unique_ptr< Shader > shader;
        std::shared_ptr< Font   > default_font;     // read the first time that a text needs it
        bool                      font_tried = false;
        Job_System              * jobs       = nullptr;

        std::uint32_t vao    = 0;
        std::uint32_t buffer = 0;
        std::uint32_t white  = 0;

        std::vector< Instance > instances;
        std::vector< Batch    > batches;

    public:

        Ui_Renderer  ();
       ~Ui_Renderer ();

        Ui_Renderer (const Ui_Renderer & ) = delete;
        Ui_Renderer & operator = (const Ui_Renderer & ) = delete;

        /// For the letters of the fonts.
        void set_jobs (Job_System * given_jobs) { jobs = given_jobs; }

        void draw (Registry & registry, const Ui_Screen & screen, std::uint32_t framebuffer, int width, int height);

        std::size_t get_instance_count () const { return instances.size (); }
        std::size_t get_draw_calls     () const { return batches  .size (); }

    private:

        void add       (std::uint32_t texture, const Instance & instance);
        void add_image (const Ui_Item & item, const Ui_Image & image, const Ui_Button * button);
        void add_bar   (const Ui_Item & item, const Ui_Bar   & bar,   const Ui_Button * button);
        void add_text  (const Ui_Item & item, const Ui_Text  & text);
        void add_focus (const Ui_Item & item, float rounding);
        void send      (std::uint32_t framebuffer, int width, int height);
    };

}
