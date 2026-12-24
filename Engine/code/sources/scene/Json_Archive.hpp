// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

// Private to the engine's sources: no public header depends on the JSON library.

#include "core/Curve.hpp"
#include "core/Gradient.hpp"
#include "scene/Archive.hpp"

#include <nlohmann/json.hpp>

#include <functional>

namespace engine
{

    class Resource_Manager;

    using Json = nlohmann::ordered_json;            // keeps the fields in the order they are described

    /// The double with the fewest digits that is still the same float: 0.3, not 0.30000001192092896.
    double shortest (float value);

    /// A curve is a list of keys, each one a list: [time, value], with the shape after them if it is not
    /// smooth, and the slopes if it is free. Reading throws if it is not that.
    Json  curve_to_json   (const Curve & curve);
    Curve curve_from_json (const Json  & json);

    /// { "colors": [ [place, r, g, b] ], "opacity": [ [place, opacity] ] }
    Json     gradient_to_json   (const Gradient & gradient);
    Gradient gradient_from_json (const Json     & json);

    /// Writes the visited fields to a JSON object.
    class Json_Writer final : public Archive
    {
        Json                              & object;
        const Resource_Manager            * resources;
        std::function< int (Entity) >       id_of;          // -1 for an entity outside the file
        const Json                        * only = nullptr;

    public:

        Json_Writer (Json & object, const Resource_Manager * resources, std::function< int (Entity) > id_of = {});

        /// Asks for the identifiers of these fields only (the keys of an object). Null: all of them.
        void write_only (const Json * names) { only = names; }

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
        void asset  (const char * name, std::string & path, Asset_Type type) override;
        void link   (const char * name, Entity & value) override;
        void keep   (Kept_Fields & fields) override;
    };

    /// Compares the visited fields with what Json_Writer wrote, without making another object: in a big
    /// scene almost nothing is different.
    class Json_Comparer final : public Archive
    {
        const Json                        & object;
        const Resource_Manager            * resources;
        const std::function< int (Entity) > & id_of;
        std::size_t                         found = 0;          // fields of the object that have been seen
        bool                                same  = true;

    public:

        /// `known` is how many fields of the object are not visited.
        Json_Comparer (const Json & object, const Resource_Manager * resources, const std::function< int (Entity) > & id_of, std::size_t known = 0);

        bool is_equal () const { return same && found == object.size (); }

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
        void asset  (const char * name, std::string & path, Asset_Type type) override;
        void link   (const char * name, Entity & value) override;
        void keep   (Kept_Fields & fields) override;

    private:

        /// The value with that name, or null once something is different.
        const Json * find (const char * name);

        template< typename T >
        void compare_resource (const char * name, const std::shared_ptr< T > & value);
    };

    /// Fills the visited fields from a JSON object; the missing ones keep their value. A null
    /// empties a reference to an asset or to an entity.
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
        void asset  (const char * name, std::string & path, Asset_Type type) override;
        void link   (const char * name, Entity & value) override;
        void keep   (Kept_Fields & fields) override;

        bool old_field (const char * name, float     & value) override;
        bool old_field (const char * name, glm::vec3 & value) override;
    };

    /// One field per line, with the vectors in a single one: short, and easy to compare in Git.
    std::string to_pretty_text (const Json & json);

    /// Reads and parses a file; both failures throw std::runtime_error with the path.
    Json read_json_file  (const std::string & path);
    void write_json_file (const std::string & path, const Json & json);

}
