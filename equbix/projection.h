// SPDX-License-Identifier: GPL-2.0-or-later
// Perspective projection of the 4x4x4 board, independent of FLTK.

#ifndef EQUBIX_PROJECTION_H
#define EQUBIX_PROJECTION_H

#include <cmath>
#include <numbers>

struct Point2 {
    double x = 0.0;
    double y = 0.0;
};

// The board is turned by two angles, given in degrees from the sliders.
struct Projection {
    static constexpr double view_distance = 12.0;

    double sinx = 0.0;
    double cosx = 1.0;
    double siny = 0.0;
    double cosy = 1.0;

    [[nodiscard]] static Projection from_angles(double xangle_deg, double yangle_deg) noexcept
    {
        constexpr double to_rad = std::numbers::pi / 180.0;
        const double x = (90.0 - xangle_deg) * to_rad;
        const double y = (90.0 - yangle_deg) * to_rad;
        return Projection{std::sin(x), std::cos(x), std::sin(y), std::cos(y)};
    }

    // Projects a point of the cube to the plane, before the vertical flip
    // used for drawing.
    [[nodiscard]] Point2 project(double x, double y, double z) const noexcept
    {
        const double zscale = view_distance / (view_distance - (siny * y + sinx * cosy * x + cosx * cosy * z));
        return {(cosx * x - sinx * z) * zscale,
                (cosy * y - sinx * siny * x - cosx * siny * z) * zscale};
    }

    // Manhattan distance on the plane between a point and a projected cell.
    [[nodiscard]] double distance(double mx, double my, double x, double y, double z) const noexcept
    {
        const Point2 p = project(x, y, z);
        return std::fabs(p.x - mx) + std::fabs(p.y - my);
    }
};

#endif // EQUBIX_PROJECTION_H
