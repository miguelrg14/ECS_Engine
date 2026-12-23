// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "core/Log_History.hpp"

namespace engine
{

    Log_History::Log_History ()
    {
        SDL_LogGetOutputFunction (&previous, &previous_data);
        SDL_LogSetOutputFunction (&Log_History::receive, this);
    }

    Log_History::~Log_History ()
    {
        SDL_LogSetOutputFunction (previous, previous_data);
    }

    void SDLCALL Log_History::receive (void * self, int category, SDL_LogPriority priority, const char * message)
    {
        Log_History & history = *static_cast< Log_History * >(self);

        history.add (priority >= SDL_LOG_PRIORITY_ERROR ? Level::error : priority == SDL_LOG_PRIORITY_WARN ? Level::warning : Level::info, message);

        if (history.previous) history.previous (history.previous_data, category, priority, message);
    }

    void Log_History::add (Level level, const std::string & text)
    {
        const std::scoped_lock lock (mutex);

        ++version;

        if (!entries.empty () && entries.back ().level == level && entries.back ().text == text)
        {
            ++entries.back ().count;
            entries.back ().version = version;
            return;
        }

        entries.push_back ({ level, text, 1, version });
        if (entries.size () > max_entries) entries.pop_front ();
    }

    void Log_History::clear ()
    {
        const std::scoped_lock lock (mutex);

        ++version;
        entries.clear ();
    }

    std::vector< Log_History::Entry > Log_History::get_entries () const
    {
        const std::scoped_lock lock (mutex);

        return { entries.begin (), entries.end () };
    }

    std::uint64_t Log_History::get_version () const
    {
        const std::scoped_lock lock (mutex);

        return version;
    }

}
