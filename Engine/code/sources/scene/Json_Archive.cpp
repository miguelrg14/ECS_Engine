// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Json_Archive.hpp"

#include "editor/Asset_List.hpp"
#include "resources/Resource_Manager.hpp"

#include <algorithm>
#include <charconv>
#include <fstream>
#include <stdexcept>
#include <utility>

namespace engine
{

    double shortest (float value)
    {
        char text[32];
        const auto written = std::to_chars (text, text + sizeof(text), value);

        double result = 0.0;
        std::from_chars (text, written.ptr, result);
        return result;
    }

    namespace
    {

        Json to_json (const glm::vec3 & v) { return Json::array ({ shortest (v.x), shortest (v.y), shortest (v.z) }); }

        glm::vec3 to_vec3 (const Json & json)
        {
            return { json.at (0).get< float >(), json.at (1).get< float >(), json.at (2).get< float >() };
        }

        /// A material is not a path: the field says what it is, and renaming a material looks for that.
        Json asset_to_json (const std::string & path, Asset_Type type)
        {
            return type == Asset_Type::material ? Json{ { "material", path } } : Json(path);
        }

        /// A kept link: an object with only "entity".
        bool is_link (const Json & json) { return json.is_object () && json.size () == 1 && json.contains ("entity"); }

        /// A copy of the value in which the content of every link is replaced.
        template< typename Function >
        Json with_links (const Json & json, const Function & change)
        {
            if (is_link (json)) return { { "entity", change (json.at ("entity")) } };

            Json result = json;

            if (result.is_structured ()) for (auto & item : result) item = with_links (item, change);

            return result;
        }

        /// A kept value as it is written to a file, with the identifiers that the entities have there.
        Json to_file (const Json & value, const std::vector< Entity > & links, const std::function< int (Entity) > & id_of)
        {
            return with_links (value, [&] (const Json & place)
            {
                const int id = place.is_number_unsigned () && place.get< std::size_t >() < links.size () && id_of ? id_of (links[place.get< std::size_t >()]) : -1;

                return id >= 0 ? Json(id) : Json(nullptr);
            });
        }

        template< typename T >
        void write_resource (Json & object, const char * name, const std::shared_ptr< T > & value, const Resource_Manager * resources)
        {
            if (!value || !resources) return;

            // Built in code and never given a name: it cannot be found again, so it is left out.
            if (const std::string key = resources->name_of (*value); !key.empty ()) object[name] = key;
        }

    }

    Json curve_to_json (const Curve & curve)
    {
        Json list = Json::array ();

        for (const Curve::Key & key : curve.get_keys ())
        {
            Json item = Json::array ({ shortest (key.time), shortest (key.value) });

            if (key.shape == Curve::Shape::straight) item.push_back ("straight");
            if (key.shape == Curve::Shape::step    ) item.push_back ("step");

            if (key.shape == Curve::Shape::free)
            {
                item.push_back ("free");
                item.push_back (shortest (key.slope_in));
                item.push_back (shortest (key.slope_out));
            }

            list.push_back (std::move(item));
        }

        return list;
    }

    Curve curve_from_json (const Json & json)
    {
        if (!json.is_array ()) throw std::runtime_error ("A curve is a list of keys, not " + json.dump ());

        std::vector< Curve::Key > keys;

        for (const Json & item : json)
        {
            Curve::Key key { item.at (0).get< float >(), item.at (1).get< float >() };

            const std::string shape = item.size () > 2 ? item[2].get< std::string >() : "smooth";

            if (shape == "straight") key.shape = Curve::Shape::straight;
            if (shape == "step"    ) key.shape = Curve::Shape::step;

            if (shape == "free")
            {
                key.shape     = Curve::Shape::free;
                key.slope_in  = item.at (3).get< float >();
                key.slope_out = item.at (4).get< float >();
            }

            keys.push_back (key);
        }

        return Curve (std::move(keys));
    }

    Json gradient_to_json (const Gradient & gradient)
    {
        Json colors = Json::array (), opacities = Json::array ();

        for (const Gradient::Color_Stop & stop : gradient.get_colors ())
        {
            colors.push_back (Json::array ({ shortest (stop.place), shortest (stop.color.r), shortest (stop.color.g), shortest (stop.color.b) }));
        }

        for (const Gradient::Opacity_Stop & stop : gradient.get_opacities ())
        {
            opacities.push_back (Json::array ({ shortest (stop.place), shortest (stop.opacity) }));
        }

        return { { "colors", std::move(colors) }, { "opacity", std::move(opacities) } };
    }

    Gradient gradient_from_json (const Json & json)
    {
        std::vector< Gradient::Color_Stop   > colors;
        std::vector< Gradient::Opacity_Stop > opacities;

        for (const Json & item : json.at ("colors"))
        {
            colors.push_back ({ item.at (0).get< float >(), { item.at (1).get< float >(), item.at (2).get< float >(), item.at (3).get< float >() } });
        }

        for (const Json & item : json.at ("opacity")) opacities.push_back ({ item.at (0).get< float >(), item.at (1).get< float >() });

        return Gradient (std::move(colors), std::move(opacities));
    }

    Json_Writer::Json_Writer (Json & given_object, const Resource_Manager * given_resources, std::function< int (Entity) > given_id_of)
    :
        object   (given_object   ),
        resources(given_resources),
        id_of    (std::move(given_id_of))
    {
    }

    void Json_Writer::field (const char * name, bool        & value) { object[name] = value; }
    void Json_Writer::field (const char * name, int         & value) { object[name] = value; }
    void Json_Writer::field (const char * name, float       & value) { object[name] = shortest (value); }
    void Json_Writer::field (const char * name, std::string & value) { object[name] = value; }
    void Json_Writer::field (const char * name, glm::vec2   & value) { object[name] = Json::array ({ shortest (value.x), shortest (value.y) }); }
    void Json_Writer::field (const char * name, glm::vec3   & value) { object[name] = to_json (value); }

    void Json_Writer::field (const char * name, glm::quat & value)
    {
        object[name] = Json::array ({ shortest (value.x), shortest (value.y), shortest (value.z), shortest (value.w) });
    }

    void Json_Writer::field (const char * name, std::vector< glm::vec3 > & value)
    {
        Json list = Json::array ();
        for (const glm::vec3 & item : value) list.push_back (to_json (item));
        object[name] = std::move(list);
    }

    void Json_Writer::field (const char * name, Curve    & value) { object[name] = curve_to_json    (value); }
    void Json_Writer::field (const char * name, Gradient & value) { object[name] = gradient_to_json (value); }

    void Json_Writer::field (const char * name, std::shared_ptr< Mesh     > & value) { write_resource (object, name, value, resources); }
    void Json_Writer::field (const char * name, std::shared_ptr< Material > & value) { write_resource (object, name, value, resources); }
    void Json_Writer::field (const char * name, std::shared_ptr< Model    > & value) { write_resource (object, name, value, resources); }
    void Json_Writer::field (const char * name, std::shared_ptr< Sound    > & value) { write_resource (object, name, value, resources); }
    void Json_Writer::field (const char * name, std::shared_ptr< Shader   > & value) { write_resource (object, name, value, resources); }
    void Json_Writer::field (const char * name, std::shared_ptr< Font     > & value) { write_resource (object, name, value, resources); }
    void Json_Writer::field (const char * name, std::shared_ptr< Texture  > & value, Texture_Use ) { write_resource (object, name, value, resources); }

    void Json_Writer::field (const char * name, std::shared_ptr< Animation_Graph > & value) { write_resource (object, name, value, resources); }

    void Json_Writer::entity (const char * name, Entity & value)
    {
        if (only && !only->contains (name)) return;

        const int id = id_of ? id_of (value) : -1;

        if (id >= 0) object[name] = id;
    }

    void Json_Writer::asset (const char * name, std::string & path, Asset_Type type) { object[name] = asset_to_json (path, type); }

    void Json_Writer::link (const char * name, Entity & value)
    {
        if (only && !only->contains (name)) return;

        const int id = id_of ? id_of (value) : -1;

        if (id >= 0) object[name] = { { "entity", id } };
    }

    void Json_Writer::keep (Kept_Fields & fields)
    {
        const Json all = Json::parse (fields.json);         // named: items () does not keep a temporary alive

        for (const auto & [name, value] : all.items ())
        {
            // An identifier is only asked for what is written: asking gives a part of a prefab one.
            if (!only || only->contains (name)) object[name] = to_file (value, fields.links, id_of);
        }
    }

    namespace
    {

        bool is_number (const Json & json, float value) { return json.is_number () && json.get< float >() == value; }

        bool are_numbers (const Json & json, const float * values, std::size_t count)
        {
            if (!json.is_array () || json.size () != count) return false;

            for (std::size_t i = 0; i < count; ++i) if (!is_number (json[i], values[i])) return false;

            return true;
        }

    }

    Json_Comparer::Json_Comparer (const Json & given_object, const Resource_Manager * given_resources, const std::function< int (Entity) > & given_id_of, std::size_t known)
    :
        object   (given_object   ),
        resources(given_resources),
        id_of    (given_id_of    ),
        found    (known          )
    {
    }

    const Json * Json_Comparer::find (const char * name)
    {
        if (!same) return nullptr;

        const auto entry = object.find (name);

        if (entry == object.end ()) { same = false; return nullptr; }

        ++found;
        return &*entry;
    }

    template< typename T >
    void Json_Comparer::compare_resource (const char * name, const std::shared_ptr< T > & value)
    {
        // The ones that Json_Writer leaves out are not in the object. If they are, there is one too many.

        if (!same || !value || !resources) return;

        const std::string key = resources->name_of (*value);

        if (key.empty ()) return;

        if (const Json * other = find (name)) same = *other == key;
    }

    void Json_Comparer::field (const char * name, bool        & value) { if (const Json * other = find (name)) same = *other == value; }
    void Json_Comparer::field (const char * name, int         & value) { if (const Json * other = find (name)) same = *other == value; }
    void Json_Comparer::field (const char * name, float       & value) { if (const Json * other = find (name)) same = is_number (*other, value); }
    void Json_Comparer::field (const char * name, std::string & value) { if (const Json * other = find (name)) same = other->is_string () && other->get_ref< const std::string & >() == value; }
    void Json_Comparer::field (const char * name, glm::vec2   & value) { if (const Json * other = find (name)) same = are_numbers (*other, &value.x, 2); }
    void Json_Comparer::field (const char * name, glm::vec3   & value) { if (const Json * other = find (name)) same = are_numbers (*other, &value.x, 3); }

    void Json_Comparer::field (const char * name, glm::quat & value)
    {
        const float values[] = { value.x, value.y, value.z, value.w };

        if (const Json * other = find (name)) same = are_numbers (*other, values, 4);
    }

    void Json_Comparer::field (const char * name, std::vector< glm::vec3 > & value)
    {
        const Json * other = find (name);

        if (!other) return;

        same = other->is_array () && other->size () == value.size ();

        for (std::size_t i = 0; same && i < value.size (); ++i) same = are_numbers ((*other)[i], &value[i].x, 3);
    }

    void Json_Comparer::field (const char * name, Curve    & value) { if (const Json * other = find (name)) same = *other == curve_to_json    (value); }
    void Json_Comparer::field (const char * name, Gradient & value) { if (const Json * other = find (name)) same = *other == gradient_to_json (value); }

    void Json_Comparer::field (const char * name, std::shared_ptr< Mesh     > & value) { compare_resource (name, value); }
    void Json_Comparer::field (const char * name, std::shared_ptr< Material > & value) { compare_resource (name, value); }
    void Json_Comparer::field (const char * name, std::shared_ptr< Model    > & value) { compare_resource (name, value); }
    void Json_Comparer::field (const char * name, std::shared_ptr< Sound    > & value) { compare_resource (name, value); }
    void Json_Comparer::field (const char * name, std::shared_ptr< Shader   > & value) { compare_resource (name, value); }
    void Json_Comparer::field (const char * name, std::shared_ptr< Font     > & value) { compare_resource (name, value); }
    void Json_Comparer::field (const char * name, std::shared_ptr< Texture  > & value, Texture_Use ) { compare_resource (name, value); }

    void Json_Comparer::field (const char * name, std::shared_ptr< Animation_Graph > & value) { compare_resource (name, value); }

    void Json_Comparer::entity (const char * name, Entity & value)
    {
        const int id = id_of ? id_of (value) : -1;

        if (id < 0) return;

        if (const Json * other = find (name)) same = *other == id;
    }

    void Json_Comparer::asset (const char * name, std::string & path, Asset_Type type) { if (const Json * other = find (name)) same = *other == asset_to_json (path, type); }

    void Json_Comparer::link (const char * name, Entity & value)
    {
        const int id = id_of ? id_of (value) : -1;

        if (id < 0) return;

        if (const Json * other = find (name)) same = *other == Json{ { "entity", id } };
    }

    void Json_Comparer::keep (Kept_Fields & fields)
    {
        const Json all = Json::parse (fields.json);         // named: items () does not keep a temporary alive

        for (const auto & [name, value] : all.items ())
        {
            if (const Json * other = find (name.c_str ())) same = *other == to_file (value, fields.links, id_of);
        }
    }

    Json_Reader::Json_Reader (const Json & given_object, Resource_Manager * given_resources, std::function< Entity (int) > given_entity_of)
    :
        object   (given_object   ),
        resources(given_resources),
        entity_of(std::move(given_entity_of))
    {
    }

    void Json_Reader::field (const char * name, bool        & value) { if (object.contains (name)) object[name].get_to (value); }
    void Json_Reader::field (const char * name, int         & value) { if (object.contains (name)) object[name].get_to (value); }
    void Json_Reader::field (const char * name, float       & value) { if (object.contains (name)) object[name].get_to (value); }
    void Json_Reader::field (const char * name, std::string & value) { if (object.contains (name)) object[name].get_to (value); }
    void Json_Reader::field (const char * name, glm::vec3   & value) { if (object.contains (name)) value = to_vec3 (object[name]); }

    void Json_Reader::field (const char * name, glm::vec2 & value)
    {
        if (object.contains (name)) value = { object[name].at (0).get< float >(), object[name].at (1).get< float >() };
    }

    void Json_Reader::field (const char * name, glm::quat & value)
    {
        if (!object.contains (name)) return;

        const Json & q = object[name];

        value = glm::quat (q.at (3).get< float >(), q.at (0).get< float >(), q.at (1).get< float >(), q.at (2).get< float >());
    }

    void Json_Reader::field (const char * name, std::vector< glm::vec3 > & value)
    {
        if (!object.contains (name)) return;

        value.clear ();
        for (const Json & item : object[name]) value.push_back (to_vec3 (item));
    }

    void Json_Reader::field (const char * name, Curve    & value) { if (object.contains (name)) value = curve_from_json    (object[name]); }
    void Json_Reader::field (const char * name, Gradient & value) { if (object.contains (name)) value = gradient_from_json (object[name]); }

    bool Json_Reader::old_field (const char * name, float & value)
    {
        const bool found = object.contains (name);
        if (found) field (name, value);
        return found;
    }

    bool Json_Reader::old_field (const char * name, glm::vec3 & value)
    {
        const bool found = object.contains (name);
        if (found) field (name, value);
        return found;
    }

    void Json_Reader::field (const char * name, std::shared_ptr< Mesh > & value)
    {
        if (resources && object.contains (name)) value = object[name].is_null () ? nullptr : resources->mesh (object[name].get< std::string >());
    }

    void Json_Reader::field (const char * name, std::shared_ptr< Material > & value)
    {
        if (resources && object.contains (name)) value = object[name].is_null () ? nullptr : resources->material (object[name].get< std::string >());
    }

    void Json_Reader::field (const char * name, std::shared_ptr< Model > & value)
    {
        if (resources && object.contains (name)) value = object[name].is_null () ? nullptr : resources->model (object[name].get< std::string >());
    }

    void Json_Reader::field (const char * name, std::shared_ptr< Sound > & value)
    {
        if (resources && object.contains (name)) value = object[name].is_null () ? nullptr : resources->sound (object[name].get< std::string >());
    }

    void Json_Reader::field (const char * name, std::shared_ptr< Shader > & value)
    {
        if (resources && object.contains (name)) value = object[name].is_null () ? nullptr : resources->shader (object[name].get< std::string >());
    }

    void Json_Reader::field (const char * name, std::shared_ptr< Font > & value)
    {
        if (resources && object.contains (name)) value = object[name].is_null () ? nullptr : resources->font (object[name].get< std::string >());
    }

    void Json_Reader::field (const char * name, std::shared_ptr< Texture > & value, Texture_Use use)
    {
        if (resources && object.contains (name)) value = object[name].is_null () ? nullptr : resources->texture (object[name].get< std::string >(), use);
    }

    void Json_Reader::field (const char * name, std::shared_ptr< Animation_Graph > & value)
    {
        if (resources && object.contains (name)) value = object[name].is_null () ? nullptr : resources->animation (object[name].get< std::string >());
    }

    void Json_Reader::entity (const char * name, Entity & value)
    {
        if (entity_of && object.contains (name)) value = object[name].is_null () ? null_entity : entity_of (object[name].get< int >());
    }

    void Json_Reader::asset (const char * name, std::string & path, Asset_Type type)
    {
        if (!object.contains (name)) return;

        const Json & stored = object[name];
        const bool   is_material = type == Asset_Type::material && stored.is_object () && stored.contains ("material");
        const Json & text = is_material ? stored["material"] : stored;

        if (text.is_null   ()) path.clear ();
        if (text.is_string ()) path = text.get< std::string >();
    }

    void Json_Reader::link (const char * name, Entity & value)
    {
        if (!object.contains (name)) return;

        const Json & stored = object[name];
        const bool   is_known = is_link (stored) && stored["entity"].is_number_integer ();

        value = is_known && entity_of ? entity_of (stored["entity"].get< int >()) : null_entity;
    }

    void Json_Reader::keep (Kept_Fields & fields)
    {
        Json all = Json::parse (fields.json);

        // Only the fields that are there change. A null takes one away: a copy of a prefab says so like that.
        std::vector< Entity > links;

        const auto place_of = [&links] (Entity entity)
        {
            links.push_back (entity);
            return Json(links.size () - 1);
        };

        for (auto & [name, value] : all.items ())
        {
            if (object.contains (name)) continue;

            value = with_links (value, [&] (const Json & place)
            {
                const bool is_known = place.is_number_unsigned () && place.get< std::size_t >() < fields.links.size ();
                return place_of (is_known ? fields.links[place.get< std::size_t >()] : null_entity);
            });
        }

        for (const auto & [name, value] : object.items ())
        {
            if (name == "type") continue;

            if (value.is_null ()) { all.erase (name); continue; }

            all[name] = with_links (value, [&] (const Json & id)
            {
                return place_of (id.is_number_integer () && entity_of ? entity_of (id.get< int >()) : null_entity);
            });
        }

        fields.json  = all.dump ();
        fields.links = std::move(links);
    }

    Json read_json_file (const std::string & path)
    {
        std::ifstream file (path, std::ios::binary);

        if (!file) throw std::runtime_error ("JSON: cannot open '" + path + "'");

        try
        {
            return Json::parse (file);
        }
        catch (const Json::exception & exception)
        {
            throw std::runtime_error ("JSON: '" + path + "': " + exception.what ());
        }
    }

    namespace
    {

        void print (std::string & text, const Json & json, std::size_t indent)
        {
            // Numbers, maybe with a word among them, such as a key of a curve: in one line.
            const bool of_numbers = json.is_array () && std::ranges::none_of (json, [] (const Json & item) { return item.is_structured (); })
                                                     && std::ranges::any_of  (json, [] (const Json & item) { return item.is_number     (); });

            if (!json.is_structured () || json.empty () || of_numbers)
            {
                text += json.dump ();
                return;
            }

            const std::string margin (indent + 2, ' ');
            bool              first = true;

            text += json.is_object () ? "{" : "[";

            for (const auto & [key, value] : json.items ())
            {
                text += first ? "\n" : ",\n";
                text += margin;
                if (json.is_object ()) text += Json(key).dump () + ": ";
                print (text, value, indent + 2);
                first = false;
            }

            text += '\n' + std::string(indent, ' ') + (json.is_object () ? '}' : ']');
        }

    }

    std::string to_pretty_text (const Json & json)
    {
        std::string text;
        print (text, json, 0);
        return text + '\n';
    }

    void write_json_file (const std::string & path, const Json & json)
    {
        std::ofstream file (path, std::ios::binary);

        file << to_pretty_text (json);

        if (!file) throw std::runtime_error ("JSON: cannot write '" + path + "'");
    }

}
