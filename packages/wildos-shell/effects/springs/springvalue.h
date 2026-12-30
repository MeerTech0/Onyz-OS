/*
    SPDX-FileCopyrightText: 2026 Onyz OS Developers <dev@wildos.io>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>

namespace WildOS
{

// The feel of a spring, as wildos-ui's springMotion: roughly how long it
// takes in seconds, and how much it settles without swinging.
struct Feel {
    double response;
    double damping;
};

// The same spring as wildos-ui's Spring, for the compositor. It always goes
// on from where it is and as fast as it is moving, whatever it is sent to
// next. Each step is solved rather than added up, so a 60 Hz and a 240 Hz
// screen draw the same movement.
struct SpringValue {
    double value = 0;
    double velocity = 0;
    double to = 0;
    Feel feel{0.36, 1};

    void step(double seconds)
    {
        const double omega = 2 * std::numbers::pi / std::max(0.01, feel.response);
        const double away = value - to;
        if (feel.damping >= 1) {
            const double b = velocity + omega * away;
            const double e = std::exp(-omega * seconds);
            value = to + (away + b * seconds) * e;
            velocity = (velocity - omega * b * seconds) * e;
            return;
        }
        const double z = feel.damping;
        const double swing = omega * std::sqrt(1 - z * z);
        const double e = std::exp(-z * omega * seconds);
        const double s = std::sin(swing * seconds);
        const double c = std::cos(swing * seconds);
        const double before = velocity;
        value = to + e * (away * c + (before + z * omega * away) / swing * s);
        velocity = e * (before * c - (z * omega * before + omega * omega * away) / swing * s);
    }

    bool settled(double near) const
    {
        return std::abs(value - to) < near && std::abs(velocity) < near * 20;
    }
};

// Pulled the wrong way, something gives less the further it goes and never
// past `most`.
inline double rubber(double pulled, double most)
{
    return pulled < 0 ? -(1 - 1 / (-pulled * 0.55 / most + 1)) * most : pulled;
}

}
