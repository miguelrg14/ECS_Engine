// Copyright (c) 2026 Miguel Rodriguez Gallego
// This code is released under the MIT License.

#include "Test_Framework.hpp"

#include <editor/Motion.hpp>

#include <cmath>

using namespace engine;

TEST (moving_does_not_depend_on_the_frame_rate)
{
    float slow = 0.f, fast = 0.f;

    for (int i = 0; i <  30; ++i) slow = approach (slow, 1.f, 1.f /  30.f, 5.f);
    for (int i = 0; i < 144; ++i) fast = approach (fast, 1.f, 1.f / 144.f, 5.f);

    CHECK (std::abs (slow - fast) < 0.001f);
}

TEST (it_arrives_and_never_goes_beyond)
{
    float value = 0.f;

    for (int i = 0; i < 600; ++i)
    {
        value = approach (value, 1.f, 1.f / 60.f, 14.f);
        CHECK (value <= 1.f);
    }

    CHECK (value == 1.f);
    CHECK (approach (1.f, 0.f, 10.f, 14.f) == 0.f);             // a very long frame does not pass it
}

TEST (a_pulse_ends_by_itself)
{
    Pulses pulses;

    pulses.start (7);
    CHECK (pulses.get (7) == 1.f);

    pulses.update (Pulses::life * 0.5f);
    CHECK (std::abs (pulses.get (7) - 0.5f) < 0.001f);

    pulses.update (Pulses::life);
    CHECK (pulses.get (7) == 0.f);
}

TEST (what_has_no_pulse_does_not_shine)
{
    Pulses pulses;

    pulses.start (1);
    CHECK (pulses.get (2) == 0.f);
}
