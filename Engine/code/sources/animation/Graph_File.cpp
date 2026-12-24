// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

// The graph as a file: assets/animations/*.json.

#include "animation/Animation_Graph.hpp"

#include "../scene/Json_Archive.hpp"

#include <stdexcept>
#include <utility>

namespace engine
{

    namespace
    {

        using Graph = Animation_Graph;

        constexpr int format = 1;

        constexpr const char * kinds[] { "number", "toggle", "trigger" };
        constexpr const char * tests[] { "greater", "less", "on", "off" };

        // --------------------------------------------------------------------
        // Writing: what has its default value is left out.

        void put (Json & object, const char * name, const std::string & value)
        {
            if (!value.empty ()) object[name] = value;
        }

        void put (Json & object, const char * name, float value, float usual)
        {
            if (value != usual) object[name] = shortest (value);
        }

        void put (Json & object, const char * name, const std::vector< std::string > & values)
        {
            if (!values.empty ()) object[name] = values;
        }

        template< typename T, typename Write >
        void put_list (Json & object, const char * name, const std::vector< T > & values, Write && write)
        {
            if (values.empty ()) return;

            Json list = Json::array ();

            for (const T & value : values)
            {
                Json item = Json::object ();
                write (item, value);
                list.push_back (std::move(item));
            }

            object[name] = std::move(list);
        }

        void write_state (Json & json, const Graph::State & state)
        {
            json["name"] = state.name;

            put_list (json, "clips", state.clips, [] (Json & item, const Graph::Clip_Place & clip)
            {
                item["clip"] = clip.clip;
                put (item, "at",     clip.at,     0.f);
                put (item, "offset", clip.offset, 0.f);
            });

            put (json, "parameter",       state.parameter);
            put (json, "speed",           state.speed, 1.f);
            put (json, "speed_parameter", state.speed_parameter);

            if (!state.loops)                 json["loops"] = false;
            if (state.place != glm::vec2(0.f)) json["place"] = Json::array ({ shortest (state.place.x), shortest (state.place.y) });
        }

        void write_transition (Json & json, const Graph::Transition & transition)
        {
            put (json, "from", transition.from);
            json["to"] = transition.to;
            put (json, "fade",  transition.fade,   0.2f);
            put (json, "after", transition.after, -1.f);

            put_list (json, "if", transition.conditions, [] (Json & item, const Graph::Condition & condition)
            {
                item["parameter"] = condition.parameter;
                item["is"]        = tests[int(condition.test)];
                put (item, "value", condition.value, 0.f);
            });
        }

        // --------------------------------------------------------------------
        // Reading: a mistake says where it is, as in "layers[0].states[1].speed".

        class Node
        {
            const Json & json;
            std::string  where;

        public:

            Node (const Json & given_json, std::string given_where)
            :
                json (given_json),
                where(std::move(given_where))
            {
                if (!json.is_object ()) throw std::runtime_error ((where.empty () ? "the file" : where) + " has to be an object");
            }

            std::string place (const char * name) const { return where.empty () ? name : where + '.' + name; }

            template< typename T >
            void get (const char * name, T & value) const
            {
                const auto found = json.find (name);

                if (found == json.end ()) return;

                try
                {
                    found->get_to (value);
                }
                catch (const Json::exception & )
                {
                    throw std::runtime_error (place (name) + " is not what it has to be: " + found->dump ());
                }
            }

            void need (const char * name, std::string & value) const
            {
                get (name, value);
                if (value.empty ()) throw std::runtime_error (place (name) + " is missing");
            }

            /// The place of the text in the names; the first one if it is not there.
            template< typename Enum, std::size_t count >
            void choose (const char * name, Enum & value, const char * const (& names)[count]) const
            {
                std::string text = names[int(value)];
                get (name, text);

                for (std::size_t i = 0; i < count; ++i) if (text == names[i]) { value = Enum(i); return; }

                throw std::runtime_error (place (name) + " cannot be '" + text + "'");
            }

            template< typename T, typename Read >
            void list (const char * name, std::vector< T > & values, Read && read) const
            {
                const auto found = json.find (name);

                if (found == json.end ()) return;

                if (!found->is_array ()) throw std::runtime_error (place (name) + " has to be a list");

                for (std::size_t i = 0; i < found->size (); ++i)
                {
                    read (Node ((*found)[i], place (name) + '[' + std::to_string (i) + ']'), values.emplace_back ());
                }
            }

            const Json * find (const char * name) const
            {
                const auto found = json.find (name);
                return found == json.end () ? nullptr : &*found;
            }
        };

        void read_state (const Node & node, Graph::State & state)
        {
            node.need ("name", state.name);

            node.list ("clips", state.clips, [] (const Node & item, Graph::Clip_Place & clip)
            {
                item.need ("clip",   clip.clip);
                item.get  ("at",     clip.at);
                item.get  ("offset", clip.offset);
            });

            node.get ("parameter",       state.parameter);
            node.get ("speed",           state.speed);
            node.get ("speed_parameter", state.speed_parameter);
            node.get ("loops",           state.loops);

            if (const Json * place = node.find ("place"))
            {
                if (!place->is_array () || place->size () != 2 || !(*place)[0].is_number () || !(*place)[1].is_number ())
                {
                    throw std::runtime_error (node.place ("place") + " has to be two numbers");
                }

                state.place = { (*place)[0].get< float >(), (*place)[1].get< float >() };
            }
        }

        void read_transition (const Node & node, Graph::Transition & transition)
        {
            node.get  ("from",  transition.from);
            node.need ("to",    transition.to);
            node.get  ("fade",  transition.fade);
            node.get  ("after", transition.after);

            node.list ("if", transition.conditions, [] (const Node & item, Graph::Condition & condition)
            {
                item.need   ("parameter", condition.parameter);
                item.choose ("is",        condition.test, tests);
                item.get    ("value",     condition.value);
            });
        }

    }

    std::string to_text (const Animation_Graph & graph)
    {
        Json json = Json::object ();

        json["format"] = format;

        put (json, "model", graph.model);

        put_list (json, "parameters", graph.parameters, [] (Json & item, const Graph::Parameter & parameter)
        {
            item["name"] = parameter.name;
            item["kind"] = kinds[int(parameter.kind)];
            put (item, "value", parameter.value, 0.f);
        });

        put_list (json, "layers", graph.layers, [] (Json & item, const Graph::Layer & layer)
        {
            item["name"] = layer.name;
            put (item, "bones",            layer.bones);
            put (item, "weight",           layer.weight, 1.f);
            put (item, "weight_parameter", layer.weight_parameter);
            put (item, "first",            layer.first);
            put_list (item, "states",      layer.states,      write_state);
            put_list (item, "transitions", layer.transitions, write_transition);
        });

        put_list (json, "events", graph.events, [] (Json & item, const Graph::Event & event)
        {
            item["clip"] = event.clip;
            put (item, "at", event.at, 0.f);
            item["name"] = event.name;
        });

        Json body = Json::object ();
        put (body, "feet",       graph.body.feet);
        put (body, "left_hand",  graph.body.left_hand);
        put (body, "right_hand", graph.body.right_hand);
        put (body, "look",       graph.body.look);

        if (!body.empty ()) json["body"] = std::move(body);

        return to_pretty_text (json);
    }

    Animation_Graph graph_from_text (const std::string & text)
    {
        Json json;

        try
        {
            json = Json::parse (text);
        }
        catch (const Json::exception & exception)
        {
            // It says the line and the column.
            throw std::runtime_error (std::string("is not a valid JSON file: ") + exception.what ());
        }

        const Node root (json, "");

        // A scene or a prefab is not an empty animation.
        if (!root.find ("format")) throw std::runtime_error ("is not an animation: it has no \"format\"");

        int version = 0;
        root.get ("format", version);

        if (version > format) throw std::runtime_error ("was made with a newer version of the engine (format " + std::to_string (version) + ")");

        Graph graph;

        root.get ("model", graph.model);

        root.list ("parameters", graph.parameters, [] (const Node & item, Graph::Parameter & parameter)
        {
            item.need   ("name",  parameter.name);
            item.choose ("kind",  parameter.kind, kinds);
            item.get    ("value", parameter.value);
        });

        root.list ("layers", graph.layers, [] (const Node & item, Graph::Layer & layer)
        {
            item.need ("name",             layer.name);
            item.get  ("bones",            layer.bones);
            item.get  ("weight",           layer.weight);
            item.get  ("weight_parameter", layer.weight_parameter);
            item.get  ("first",            layer.first);
            item.list ("states",           layer.states,      read_state);
            item.list ("transitions",      layer.transitions, read_transition);
        });

        root.list ("events", graph.events, [] (const Node & item, Graph::Event & event)
        {
            item.need ("clip", event.clip);
            item.get  ("at",   event.at);
            item.need ("name", event.name);
        });

        if (const Json * body = root.find ("body"))
        {
            const Node node (*body, "body");

            node.get ("feet",       graph.body.feet);
            node.get ("left_hand",  graph.body.left_hand);
            node.get ("right_hand", graph.body.right_hand);
            node.get ("look",       graph.body.look);
        }

        return graph;
    }

}
