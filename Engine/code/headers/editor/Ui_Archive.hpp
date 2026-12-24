// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "ecs/Registry.hpp"
#include "editor/Asset_List.hpp"
#include "scene/Archive.hpp"

#include <cstddef>
#include <functional>

namespace engine
{

    class Resource_Manager;
    class Thumbnails;

    /// Draws a widget of the editor for every field it visits, so any type with a `reflect`
    /// function can be edited without writing an editor for it.
    class Ui_Archive final : public Archive
    {
        Registry         & registry;
        Resource_Manager * resources;
        Thumbnails       * thumbnails;

        std::size_t                               objects = 1;          // that are edited at once
        std::function< bool (const char * field) > is_different;

    public:

        Ui_Archive (Registry & given_registry, Resource_Manager * given_resources, Thumbnails * given_thumbnails = nullptr)
        :
            registry  (given_registry  ),
            resources (given_resources ),
            thumbnails(given_thumbnails)
        {
        }

        /// With several objects: how many, and whether a field is not the same in all. The editors of
        /// curves and gradients say so.
        void share_with (std::size_t given_objects, std::function< bool (const char * field) > given_is_different)
        {
            objects      = given_objects;
            is_different = std::move(given_is_different);
        }

        void field  (const char * name, bool                       & value) override;
        void field  (const char * name, int                        & value) override;
        void field  (const char * name, float                      & value) override;
        void field  (const char * name, std::string                & value) override;
        void field  (const char * name, glm::vec2                  & value) override;
        void field  (const char * name, glm::vec3                  & value) override;
        void field  (const char * name, glm::quat                  & value) override;
        void field  (const char * name, std::vector< glm::vec3 >   & value) override;
        void field  (const char * name, Curve                      & value) override;
        void field  (const char * name, Gradient                   & value) override;
        void field  (const char * name, std::shared_ptr< Mesh     > & value) override;
        void field  (const char * name, std::shared_ptr< Material > & value) override;
        void field  (const char * name, std::shared_ptr< Model    > & value) override;
        void field  (const char * name, std::shared_ptr< Sound    > & value) override;
        void field  (const char * name, std::shared_ptr< Shader   > & value) override;
        void field  (const char * name, std::shared_ptr< Font     > & value) override;
        void field  (const char * name, std::shared_ptr< Texture  > & value, Texture_Use use) override;
        void field  (const char * name, std::shared_ptr< Animation_Graph > & value) override;
        void entity (const char * name, Entity & value) override;
        void color  (const char * name, glm::vec3 & value) override;
        void choice (const char * name, int & value, const std::vector< const char * > & names) override;
        void range  (const char * name, float & value, float min, float max) override;
        void asset  (const char * name, std::string & path, Asset_Type type) override;
        void keep   (Kept_Fields & fields) override;

    private:

        /// A field for an asset, with its image. True when another one was chosen or dropped.
        bool choose (const char * name, Asset_Type type, std::string & current, const std::vector< std::string > & names) const;
    };

}
