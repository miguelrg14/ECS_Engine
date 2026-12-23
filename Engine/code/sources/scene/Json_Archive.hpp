// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

// Private to the engine's sources: no public header depends on the JSON library.

#include "scene/Archive.hpp"

#include <nlohmann/json.hpp>

#include <functional>

namespace engine
{

    class Resource_Manager;

    using Json = nlohmann::ordered_json;            // keeps the fields in the order they are described

    /// Writes the visited fields to a JSON object.
    class Json_Writer final : public Archive
    {
        Json                              & object;
        const Resource_Manager            * resources;
        std::function< int (Entity) >       id_of;          // -1 for an entity outside the file

    public:

        Json_Writer (Json & object, const Resource_Manager * resources, std::function< int (Entity) > id_of = {});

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
        void field  (const char * name, std::shared_ptr< Font     > & value) override;
        void field  (const char * name, std::shared_ptr< Texture  > & value, Texture_Use use) override;
        void entity (const char * name, Entity & value) override;
    };

    /// Fills the visited fields from a JSON object; the missing ones keep their value.
    class Json_Reader final : public Archive
    {
        const Json                        & object;
        Resource_Manager                  * resources;
        std::function< Entity (int) >       entity_of;

    public:

        Json_Reader (const Json & object, Resource_Manager * resources, std::function< Entity (int) > entity_of = {});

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
        void field  (const char * name, std::shared_ptr< Font     > & value) override;
        void field  (const char * name, std::shared_ptr< Texture  > & value, Texture_Use use) override;
        void entity (const char * name, Entity & value) override;
    };

    /// One field per line, with the vectors in a single one: short, and easy to compare in Git.
    std::string to_pretty_text (const Json & json);

    /// Reads and parses a file; both failures throw std::runtime_error with the path.
    Json read_json_file  (const std::string & path);
    void write_json_file (const std::string & path, const Json & json);

}
