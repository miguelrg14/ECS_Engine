// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#pragma once

#include "ecs/Entity.hpp"

#include <memory>
#include <string>
#include <vector>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/gtc/quaternion.hpp>

namespace engine
{

    enum class Asset_Type;
    enum class Texture_Use;

    class Curve;
    class Font;
    class Gradient;
    class Mesh;
    class Shader;
    class Texture;

    struct Animation_Graph;
    struct Material;
    struct Model;
    struct Sound;

    /// The fields of a script that cannot be read, kept as they were to be written back.
    struct Kept_Fields
    {
        std::string           json = "{}";              // an entity is { "entity": its place in links }
        std::vector< Entity > links;
    };

    /// Visits the fields of a component or a script. Each type describes itself once:
    ///
    ///     void reflect (Archive & archive, Velocity & velocity)
    ///     {
    ///         archive.field ("linear",  velocity.linear);
    ///         archive.field ("angular", velocity.angular);
    ///     }
    ///
    /// and that one function saves it, loads it and draws its editor, depending on the
    /// archive it is given. A field that is missing when loading keeps its value.
    class Archive
    {
    public:

        virtual ~Archive () = default;

        virtual void field  (const char * name, bool                       & value) = 0;
        virtual void field  (const char * name, int                        & value) = 0;
        virtual void field  (const char * name, float                      & value) = 0;
        virtual void field  (const char * name, std::string                & value) = 0;
        virtual void field  (const char * name, glm::vec2                  & value) = 0;
        virtual void field  (const char * name, glm::vec3                  & value) = 0;
        virtual void field  (const char * name, glm::quat                  & value) = 0;
        virtual void field  (const char * name, std::vector< glm::vec3 >   & value) = 0;
        virtual void field  (const char * name, Curve                      & value) = 0;
        virtual void field  (const char * name, Gradient                   & value) = 0;
        virtual void field  (const char * name, std::shared_ptr< Mesh     > & value) = 0;
        virtual void field  (const char * name, std::shared_ptr< Material > & value) = 0;
        virtual void field  (const char * name, std::shared_ptr< Model    > & value) = 0;
        virtual void field  (const char * name, std::shared_ptr< Sound    > & value) = 0;
        virtual void field  (const char * name, std::shared_ptr< Shader   > & value) = 0;
        virtual void field  (const char * name, std::shared_ptr< Font     > & value) = 0;
        virtual void field  (const char * name, std::shared_ptr< Texture  > & value, Texture_Use use) = 0;
        virtual void field  (const char * name, std::shared_ptr< Animation_Graph > & value) = 0;

        /// An Entity is a number, so it needs a name of its own: in a file it is the
        /// identifier of the entity inside that file, not its handle.
        virtual void entity (const char * name, Entity & value) = 0;

        /// One of several names, saved as text. A name that is not there leaves the value as it was.
        virtual void choice (const char * name, int & value, const std::vector< const char * > & names)
        {
            std::string text = value >= 0 && value < int(names.size ()) ? names[std::size_t(value)] : "";
            field (name, text);
            for (std::size_t i = 0; i < names.size (); ++i) if (text == names[i]) value = int(i);
        }

        /// Like `field` for a vec3, with the hint that it is a colour.
        virtual void color  (const char * name, glm::vec3 & value) { field (name, value); }

        /// Like `field` for a float, with the limits that an editor keeps to.
        virtual void range (const char * name, float & value, float /*min*/, float /*max*/) { field (name, value); }

        /// The path of a file of the assets, or the name of a material.
        virtual void asset (const char * name, std::string & path, Asset_Type /*type*/) { field (name, path); }

        /// Like `entity`, but a file says by itself that it is one: who reads it may not know the script.
        virtual void link (const char * name, Entity & value) { entity (name, value); }

        /// All the fields of a script that nobody can describe. Only the archives of files and the editor care.
        virtual void keep (Kept_Fields & /*fields*/) {}

        /// Fields that files had before. Only a reader looks for them. True if it was there.
        virtual bool old_field (const char * , float     & ) { return false; }
        virtual bool old_field (const char * , glm::vec3 & ) { return false; }
    };

    /// The same for an enum whose values are 0, 1, 2...
    template< typename Enum >
    void choose (Archive & archive, const char * name, Enum & value, const std::vector< const char * > & names)
    {
        int number = int(value);
        archive.choice (name, number, names);
        value = Enum(number);
    }

    void reflect (Archive & archive, Material & material);

}
