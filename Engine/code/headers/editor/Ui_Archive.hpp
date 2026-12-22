// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "ecs/Registry.hpp"
#include "scene/Archive.hpp"

namespace engine
{

    class Resource_Manager;

    /// Draws an ImGui widget for every field it visits, so any type with a `reflect`
    /// function can be edited without writing an editor for it.
    class Ui_Archive final : public Archive
    {
        Registry         & registry;
        Resource_Manager * resources;

    public:

        Ui_Archive (Registry & given_registry, Resource_Manager * given_resources)
        :
            registry (given_registry ),
            resources(given_resources)
        {
        }

        void field  (const char * name, bool                       & value) override;
        void field  (const char * name, int                        & value) override;
        void field  (const char * name, float                      & value) override;
        void field  (const char * name, std::string                & value) override;
        void field  (const char * name, glm::vec2                  & value) override;
        void field  (const char * name, glm::vec3                  & value) override;
        void field  (const char * name, glm::quat                  & value) override;
        void field  (const char * name, std::vector< glm::vec3 >   & value) override;
        void field  (const char * name, std::shared_ptr< Mesh     > & value) override;
        void field  (const char * name, std::shared_ptr< Material > & value) override;
        void field  (const char * name, std::shared_ptr< Model    > & value) override;
        void field  (const char * name, std::shared_ptr< Sound    > & value) override;
        void field  (const char * name, std::shared_ptr< Shader   > & value) override;
        void field  (const char * name, std::shared_ptr< Texture  > & value, Texture_Use use) override;
        void entity (const char * name, Entity & value) override;
        void color  (const char * name, glm::vec3 & value) override;
    };

}
