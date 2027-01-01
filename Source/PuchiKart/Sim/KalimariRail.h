#pragma once
#include <cmath>

// Measured centre of the kd_senro01 strip. Distances in metres. The origin
// is the NW tangent to the long straight and positive progress is clockwise.
// Verify both intersections with Tools/Tracks/kalimari.py after mesh edits.
namespace pk { namespace rail {
struct Pose { double x, y, z, yaw; };
inline constexpr double Radius = 88.7406;
inline constexpr double StraightHalf = 95.4681;
inline constexpr double HalfCircle = 3.14159265358979323846 * Radius;
inline constexpr double Length = 4. * StraightHalf + 2. * HalfCircle;
inline constexpr double Crossings[2][2] = {
    {377.21694581, 133.57620559}, // driving distance, train distance
    {631.62813516, 804.86820974}
};
inline Pose Sample(double distance) {
    constexpr double halfPi = 1.57079632679489661923;
    double s = std::fmod(distance, Length);
    if (s < 0.) s += Length;
    // Lift wheels only over the two pads rebuilt over the original track.
    // z is already in visual world space, including the road skin offset.
    double height = 78.078;
    for (const auto& crossing : Crossings) {
        const double gap = std::abs(s - crossing[1]);
        if (gap >= 26.) continue;
        const double t = gap <= 14. ? 1. : (26. - gap) / 12.;
        height += .223 * t * t * (3. - 2. * t);
    }
    if (s < HalfCircle) {
        const double a = s / Radius;
        return {-Radius * std::cos(a), -StraightHalf - Radius * std::sin(a), height, a - halfPi};
    }
    s -= HalfCircle;
    if (s < 2. * StraightHalf) return {Radius, s - StraightHalf, height, halfPi};
    s -= 2. * StraightHalf;
    if (s < HalfCircle) {
        const double a = s / Radius;
        return {Radius * std::cos(a), StraightHalf + Radius * std::sin(a), height, a + halfPi};
    }
    return {-Radius, StraightHalf - (s - HalfCircle), height, -halfPi};
}
}} // namespace pk::rail
