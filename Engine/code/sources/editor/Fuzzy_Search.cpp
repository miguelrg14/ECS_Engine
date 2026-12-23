// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Fuzzy_Search.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <string>

namespace engine
{

    namespace
    {

        /// A letter of UTF-8, which can have several bytes: it is compared and highlighted whole.
        struct Letter
        {
            std::size_t      place;
            std::string_view bytes;
        };

        std::vector< Letter > split (std::string_view text)
        {
            std::vector< Letter > letters;

            for (std::size_t place = 0; place < text.size ();)
            {
                std::size_t end = place + 1;

                while (end < text.size () && (std::uint8_t(text[end]) & 0xC0) == 0x80) ++end;

                letters.push_back ({ place, text.substr (place, end - place) });
                place = end;
            }

            return letters;
        }

        // Upper and lower case are the same only in ASCII.

        bool same (const Letter & a, const Letter & b)
        {
            if (a.bytes.size () != 1 || b.bytes.size () != 1) return a.bytes == b.bytes;

            return std::tolower (std::uint8_t(a.bytes[0])) == std::tolower (std::uint8_t(b.bytes[0]));
        }

        bool starts_word (const std::vector< Letter > & text, std::size_t i)
        {
            if (i == 0) return true;

            const std::uint8_t before = std::uint8_t(text[i - 1].bytes[0]);

            return before < 0x80 && !std::isalnum (before);
        }

        struct Found
        {
            int                        score = 0;
            std::vector< std::size_t > letters;
        };

        std::optional< Found > find_word (const std::vector< Letter > & word, const std::vector< Letter > & text)
        {
            // Together: better at the start of a word, and better still at the start of the text.

            std::optional< Found > best;

            for (std::size_t start = 0; start + word.size () <= text.size (); ++start)
            {
                if (!std::equal (word.begin (), word.end (), text.begin () + std::ptrdiff_t(start), same)) continue;

                const int score = !starts_word (text, start) ? 60 : start == 0 ? 120 : 100;

                if (best && best->score >= score) continue;

                best = Found{ score, {} };

                for (std::size_t i = 0; i < word.size (); ++i) best->letters.push_back (start + i);
            }

            if (best) return best;

            // Scattered, in order.

            Found scattered { 10, {} };

            std::size_t from = 0;

            for (const Letter & letter : word)
            {
                while (from < text.size () && !same (letter, text[from])) ++from;

                if (from == text.size ()) return std::nullopt;

                if (!scattered.letters.empty () && scattered.letters.back () + 1 == from) scattered.score += 5;
                if (starts_word (text, from)) scattered.score += 8;

                scattered.letters.push_back (from++);
            }

            return scattered;
        }

    }

    std::optional< Match > fuzzy_match (std::string_view query, std::string_view text)
    {
        const std::vector< Letter > letters = split (text);

        Match match;
        bool  has_words = false;

        for (std::size_t from = 0; from < query.size ();)
        {
            const std::size_t space = std::min (query.find (' ', from), query.size ());

            if (space > from)
            {
                const auto found = find_word (split (query.substr (from, space - from)), letters);

                if (!found) return std::nullopt;

                has_words    = true;
                match.score += found->score;

                for (const std::size_t i : found->letters)
                {
                    for (std::size_t byte = 0; byte < letters[i].bytes.size (); ++byte) match.places.push_back (letters[i].place + byte);
                }
            }

            from = space + 1;
        }

        // Of two that match the same, the shorter one first.
        if (has_words) match.score -= int(text.size () / 8);

        std::ranges::sort (match.places);
        const auto repeated = std::ranges::unique (match.places);
        match.places.erase (repeated.begin (), repeated.end ());

        return match;
    }

}
