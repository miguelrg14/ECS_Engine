// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "core/Console.hpp"

#include "core/Log.hpp"

#include <algorithm>
#include <charconv>
#include <exception>
#include <stdexcept>
#include <utility>

namespace engine
{

    Console::Console ()
    {
        add ({ "help", "[command]", "Lists the commands, or explains one", [this] (const Arguments & arguments)
        {
            if (!arguments.empty () && !find (arguments[0])) throw std::runtime_error ("there is no command '" + arguments[0] + "'");

            for (const Command & command : commands)
            {
                if (!arguments.empty () && command.name != arguments[0]) continue;

                log_info ("%-44s %s", (command.name + " " + command.usage).c_str (), command.help.c_str ());
            }
        },
        [this]
        {
            std::vector< std::string > names;
            for (const Command & command : commands) names.push_back (command.name);
            return names;
        } });
    }

    void Console::add (Command command)
    {
        const auto place = std::ranges::lower_bound (commands, command.name, {}, &Command::name);

        if (place != commands.end () && place->name == command.name) *place = std::move(command);
        else                                                         commands.insert (place, std::move(command));
    }

    const Console::Command * Console::find (std::string_view name) const
    {
        const auto found = std::ranges::find (commands, name, &Command::name);

        return found != commands.end () ? &*found : nullptr;
    }

    bool Console::execute (const std::string & line)
    {
        Arguments words = split (line);

        if (words.empty ()) return true;

        const Command * found = find (words.front ());

        if (!found)
        {
            log_error ("Console: there is no command '%s'. Write help to see them", words.front ().c_str ());
            return false;
        }

        const Command command = *found;             // a copy: it could replace itself

        words.erase (words.begin ());

        try
        {
            command.run (words);
            return true;
        }
        catch (const std::out_of_range & )          // arguments.at ()
        {
            log_error ("Console: %s %s", command.name.c_str (), command.usage.c_str ());
        }
        catch (const std::exception & exception)
        {
            log_error ("Console: %s: %s", command.name.c_str (), exception.what ());
        }

        return false;
    }

    void Console::submit (std::string line)
    {
        if (split (line).empty ()) return;

        std::erase (history, line);
        history.push_back (line);
        pending.push_back (std::move(line));
    }

    void Console::run_pending ()
    {
        for (const std::string & line : std::exchange (pending, {})) execute (line);
    }

    std::vector< std::string > Console::complete (const std::string & line) const
    {
        std::vector< std::string > result;

        const std::size_t space = line.find (' ');

        if (space == std::string::npos)
        {
            for (const Command & command : commands) if (command.name.starts_with (line)) result.push_back (command.name);
            return result;
        }

        const Command * command = find (std::string_view(line).substr (0, space));

        if (!command || !command->options) return result;

        const std::string start = line.substr (space + 1);

        for (const std::string & option : command->options ())
        {
            const std::string word = option.find (' ') == std::string::npos ? option : '"' + option + '"';

            if (word.starts_with (start) || option.starts_with (start)) result.push_back (command->name + " " + word);
        }

        return result;
    }

    Console::Arguments Console::split (std::string_view line)
    {
        Arguments   words;
        std::string word;
        bool        in_word = false, in_quotes = false;

        for (const char c : line)
        {
            if (c == '"') { in_quotes = !in_quotes; in_word = true; continue; }        // "" is an empty word

            if (!in_quotes && (c == ' ' || c == '\t'))
            {
                if (in_word) words.push_back (std::exchange (word, {}));
                in_word = false;
                continue;
            }

            word   += c;
            in_word = true;
        }

        if (in_word) words.push_back (std::move(word));

        return words;
    }

    float Console::to_float (const std::string & text)
    {
        float      value  = 0.f;
        const auto result = std::from_chars (text.data (), text.data () + text.size (), value);

        if (result.ec != std::errc () || result.ptr != text.data () + text.size ()) throw std::runtime_error ("'" + text + "' is not a number");

        return value;
    }

    bool Console::to_bool (const std::string & text)
    {
        if (text == "on"  || text == "true"  || text == "1") return true;
        if (text == "off" || text == "false" || text == "0") return false;

        throw std::runtime_error ("'" + text + "' is not on or off");
    }

}
