#pragma once

#include "ParticleData.h"
#include <cmath>

// Visual state only. These routines never modify physics or the network stream.
namespace pkfx {
constexpr double MeshScale(int vehicle) { return vehicle == 7 ? .90 : 1.; }
constexpr int Segments = 8;
constexpr int DropCount = sizeof(Spray[0]) / sizeof(Spray[0][0]);
constexpr int FlameCount = sizeof(Embers) / sizeof(Embers[0]);
constexpr double Spacing = .025;
constexpr double Lifetime = Spacing * Segments;

inline double Unit(double x) { return x < 0. ? 0. : (x > 1. ? 1. : x); }

struct Charge {
    int stage = 0, jet = 0;
    void Tick(bool drifting, double level, bool boosting, bool item) {
        // The simulation clears driftCharge when the button is released.
        // Capture that edge once, keeping item and starting bursts independent.
        if (!boosting || item) jet = 0;
        else if (!drifting && stage > 0) jet = stage == 3 ? 2 : 1;
        stage = drifting ? static_cast<int>(Unit(level / 3.) * 3.) : 0;
    }
};

inline double WaterAmount(bool visible, bool grounded, double hop, double speed, double roof) {
    if (!visible || !grounded || hop >= .03 || roof >= .15) return 0.;
    return Unit((speed - 5.) / 26.) * Unit(1. - roof / .15);
}

struct Droplet { double age, lateral, lift, size; };
inline Droplet SampleDrop(double time, int index) {
    const double frame = std::fmod(time * 24. / Lifetime, 24.);
    const int k = static_cast<int>(frame);
    const auto& a = Spray[k][index];
    const auto& b = Spray[(k + 1) % 24][index];
    // Avoid an interpolated streak when a channel wraps to the emitter.
    const double t = std::abs(int(b.phase) - int(a.phase)) > 85 ? 0. : frame - k;
    const auto lerp = [t](double from, double to) { return (from + (to - from) * t) / 255.; };
    return {lerp(a.phase,b.phase), 2. * lerp(a.lateral,b.lateral) - 1.,
            2. * lerp(a.lift,b.lift) - 1., lerp(a.size,b.size)};
}

struct Flame { double along, lateral, height, extent, width, rise; };
inline Flame SampleFlame(double time, const Ember& stream) {
    const double rotation = stream.spin * time + stream.phase;
    const double t = std::fmod(stream.phase + time * (2.65 + stream.length), 1.);
    const double arc = 4. * t * (1. - t);
    return {99. * t, 14. * stream.radial + 3. * std::cos(rotation),
            3. + arc * (10. + stream.height * 8. + 3. * std::sin(rotation)),
            6. + 41. * stream.length, (.6 + 6. * stream.width) * arc,
            4. + 12. * std::abs(stream.height)};
}
} // namespace pkfx
