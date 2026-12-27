#include "Race.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace pk {
namespace {
constexpr double StepSeconds = 1.0 / 120.0;
constexpr double FullTurn = 6.28318530717958647692;
constexpr double GearKmh[] = {0.0, 45.0, 80.0, 120.0, 160.0};
constexpr double GearAccel[] = {0.0, 13.7, 10.3, 7.8, 5.2};
double Bound(double a, double low, double high) {
    return std::max(low, std::min(a, high));
}
double Unit(double a) { return Bound(a, 0.0, 1.0); }
double Blend(double a, double b, double t) { return a + (b - a) * t; }
double Angle(double a) { return std::remainder(a, FullTurn); }
double Stat(double a) { return std::isfinite(a) ? Bound(a, 1.0, 10.0) : 5.0; }
bool ValidDriver(int i) { return i >= 0 && i < Drivers; }
void Decay(double& value) { value = value <= StepSeconds + 1e-10 ? 0.0 : value - StepSeconds; }
double Margin(const Car& c) {
    const double projected = (std::abs(std::cos(c.yaw)) * c.build.width +
        std::abs(std::sin(c.yaw)) * c.build.length) * 0.5;
    return std::max(c.build.bike ? 0.53 : 0.82, projected + 0.06);
}
double LaneLimit(const Car& c, double width) { return std::max(0.0, width - Margin(c)); }
int ItemIndex(Item item) { return static_cast<int>(item); }

// Separate streams for driving choices and rewards. A change in AI frequency,
// number of visible effects, etc. cannot consume a driver's next item draw.
std::uint32_t Mix(std::uint32_t n) {
    n ^= n >> 16;
    n *= 0x7feb352du;
    n ^= n >> 15;
    n *= 0x846ca68bu;
    return n ^ (n >> 16);
}
double Draw01(std::uint32_t& state) {
    state += 0x9e3779b9u;
    return static_cast<double>(Mix(state)) / 4294967296.0;
}

const char* SkipCsvSpace(const char* s) {
    while (*s == ' ' || *s == '\t') ++s;
    return s;
}
const char* NextRow(const char* s) {
    if (std::strncmp(s, "\xef\xbb\xbf", 3) == 0) s += 3;
    for (;;) {
        s = SkipCsvSpace(s);
        if (*s != '\n' && *s != '\r') return s;
        ++s;
    }
}
bool Number(const char*& s, double& value, bool last) {
    s = SkipCsvSpace(s);
    if (!*s || *s == '\r' || *s == '\n') return false;
    char* end = nullptr;
    value = std::strtod(s, &end);
    if (s == end || !std::isfinite(value)) return false;
    s = SkipCsvSpace(end);
    if (last) return !*s || *s == '\n' || *s == '\r';
    if (*s != ',') return false;
    ++s;
    return true;
}
} // namespace

const char* ItemName(Item item) {
    constexpr const char* Names[] = {
        "-", "Burrito", "Cat Burger", "Gorra", "Pizza Sub",
        "Gorro", "Pina", "Varita", "Escoba", "3 Pesos"
    };
    const int index = ItemIndex(item);
    return Names[index >= 0 && index < 10 ? index : 0];
}

Weights ItemWeights(const DrawContext& context) {
    // Position improves immediately on overtaking and deteriorates gradually.
    // Stopping intentionally and dropping several places does not instantly
    // unlock strong items. High-impact items also need an actual gap in time.
    const int rank = std::clamp(context.place, 1, Drivers);
    Weights w{};
    if (rank == 1) {
        w = {0, 0, 0, 13, 0, 0, 10, 0, 12, 65};
    } else {
        const double place = Bound(context.sustainedPlace, 1.0, static_cast<double>(rank));
        const double distanceFactor = Unit((context.gapSeconds - 0.7) / 5.0);
        const double lapFactor = context.lap == 1 ? 0.82 : (context.lap == Laps ? 0.70 : 1.0);
        const double recovery = (place - 1.0) / (Drivers - 1) * distanceFactor
            * lapFactor * (1.0 - Unit(context.stalling));
        const bool behind = place >= 4.0 && context.stalling < 0.45;
        w[ItemIndex(Item::Burrito)]   = 13 + 15 * recovery;
        w[ItemIndex(Item::CatBurger)] = behind ? 20 * recovery : 0;
        w[ItemIndex(Item::Gorra)]     = 19 - 10 * recovery;
        w[ItemIndex(Item::Pizza)]     = behind ? 13 * recovery : 0;
        w[ItemIndex(Item::Gorro)]     = 8 + 8 * recovery;
        w[ItemIndex(Item::Pina)]      = 12 - 6 * recovery;
        w[ItemIndex(Item::Varita)]    = behind && place >= 5.0 ? 8 * recovery : 0;
        w[ItemIndex(Item::Escoba)]    = 13 - 8 * recovery;
        w[ItemIndex(Item::Pesos)]     = 35 - 30 * recovery;
    }
    const int prior = ItemIndex(context.previous);
    if (prior > 0 && prior < 10) w[prior] *= 0.55;
    return w;
}

void Race::Clear() {
    points_.clear();
    layout_.clear();
    events.clear();
    pickups.clear();
    shots.clear();
    cars = {};
    drivers_ = {};
    pending_ = {};
    length = time = countdown = remainder_ = 0;
    finishCount_ = 0;
    done = ready_ = false;
}
void Race::AddPoint(double x, double y, double z, double halfWidth) {
    ready_ = false;
    points_.push_back({x, y, z, halfWidth});
}
void Race::AddPickup(PickupKind kind, double fraction, double lateralFraction) {
    if (!std::isfinite(fraction) || !std::isfinite(lateralFraction)) return;
    layout_.push_back({kind, fraction - std::floor(fraction), Bound(lateralFraction, -1, 1), 0});
}
bool Race::LoadCsv(const char* routeUtf8, const char* itemsUtf8) {
    Clear();
    if (!routeUtf8) return false;
    const char* row = NextRow(routeUtf8);
    while (*row) {
        double x, y, z, w;
        if (!Number(row, x, false) || !Number(row, y, false) ||
                !Number(row, z, false) || !Number(row, w, true) || w <= 0) {
            Clear();
            return false;
        }
        AddPoint(x, y, z, w);
        row = NextRow(row);
    }
    row = itemsUtf8 ? NextRow(itemsUtf8) : "";
    while (*row) {
        PickupKind kind = PickupKind::Box;
        if (!std::strncmp(row, "box,", 4)) row += 4;
        else if (!std::strncmp(row, "pad,", 4)) { kind = PickupKind::Pad; row += 4; }
        else if (!std::strncmp(row, "coin,", 5)) { kind = PickupKind::Coin; row += 5; }
        else { Clear(); return false; }
        double fraction, lateral;
        if (!Number(row, fraction, false) || !Number(row, lateral, true)
            || fraction < 0 || fraction >= 1 || std::abs(lateral) > 1) {
            Clear();
            return false;
        }
        AddPickup(kind, fraction, lateral);
        row = NextRow(row);
    }
    return points_.size() >= 3;
}
bool Race::PrepareTrack() {
    length = 0;
    const auto separation = [](const Point& a, const Point& b) {
        const double x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
        return std::sqrt(x * x + y * y + z * z);
    };
    if (points_.size() > 3 && separation(points_.back(), points_.front()) < 0.001)
        points_.pop_back();
    if (points_.size() < 3) return false;
    for (std::size_t k = 0; k < points_.size(); ++k) {
        Point& p = points_[k];
        const Point& q = points_[(k + 1) % points_.size()];
        const double segment = separation(p, q);
        if (!std::isfinite(segment) || segment < 0.001 || !std::isfinite(p.width) || p.width <= 0) {
            length = 0;
            return false;
        }
        p.s = length;
        length += segment;
    }
    if (length < 40.0 || !std::isfinite(length)) { length = 0; return false; }
    for (Point& p : points_) {
        const Point a = Interpolate(p.s - 2.8), b = Interpolate(p.s + 2.8);
        p.yaw = std::atan2(b.y - a.y, b.x - a.x);
        p.pitch = std::atan2(b.z - a.z, std::hypot(b.y - a.y, b.x - a.x));
    }
    for (Point& p : points_) {
        const Point a = Interpolate(p.s - 5.5), b = Interpolate(p.s + 5.5);
        p.curvature = Angle(b.yaw - a.yaw) / 11.0;
    }
    return true;
}
double Race::Wrap(double s) const {
    return s - length * std::floor(s / length);
}
double Race::Gap(double s1, double s2) const {
    // Separation on the road, irrespective of lap. This also avoids hits
    // between drivers whose roads only cross in plan view (e.g. bridges).
    const double gap = s1 - s2;
    if (std::abs(gap) <= length * 0.5) return gap;
    return Wrap(gap + length * 0.5) - length * 0.5;
}
Race::Point Race::Interpolate(double s) const {
    const double u = Wrap(s);
    const auto hi = std::upper_bound(points_.begin(), points_.end(), u,
        [](double value, const Point& p) { return value < p.s; });
    const Point& a = hi == points_.begin() ? points_.front() : *(hi - 1);
    const Point& b = hi == points_.end() ? points_.front() : *hi;
    const double segment = (hi == points_.end() ? length : b.s) - a.s;
    const double t = segment > 0 ? Unit((u - a.s) / segment) : 0;
    return {Blend(a.x,b.x,t), Blend(a.y,b.y,t), Blend(a.z,b.z,t), Blend(a.width,b.width,t),
        u, a.yaw + Angle(b.yaw - a.yaw) * t, Blend(a.pitch,b.pitch,t), Blend(a.curvature,b.curvature,t)};
}
Pose Race::Sample(double distance, double lateral) const {
    if (length <= 0 || points_.empty() || !std::isfinite(distance) || !std::isfinite(lateral)) return {};
    const Point p = Interpolate(distance);
    const double d = Bound(lateral, -p.width, p.width);
    return {p.x - std::sin(p.yaw) * d, p.y + std::cos(p.yaw) * d, p.z, p.yaw, p.pitch, p.width};
}
bool Race::Start(const std::array<Build, Drivers>& builds, std::uint32_t seed) {
    ready_ = false;
    if (!PrepareTrack()) return false;
    time = remainder_ = 0;
    countdown = 3;
    finishCount_ = 0;
    done = false;
    events.clear();
    events.reserve(40);
    shots.clear();
    shots.reserve(24);
    pickups.clear();
    pickups.reserve(layout_.size());
    for (Pickup p : layout_) {
        p.distance *= length;
        p.lateral *= Interpolate(p.distance).width;
        pickups.push_back(p);
    }
    std::sort(pickups.begin(), pickups.end(),
        [](const Pickup& a, const Pickup& b) { return a.distance < b.distance; });
    cars = {};
    drivers_ = {};
    pending_ = {};
    for (int i = 0; i < Drivers; ++i) {
        const int slot = (i + 3) % Drivers;
        Car& c = cars[i];
        c.build = builds[i];
        Build& b = c.build;
        b.speed = Stat(b.speed);
        b.acceleration = Stat(b.acceleration);
        b.grip = Stat(b.grip);
        b.weight = Stat(b.weight);
        b.invincibility = Stat(b.invincibility);
        b.miniTurbo = Stat(b.miniTurbo);
        if (!(b.length > 0)) b.length = b.bike ? 2.1 : 2.478;
        if (!(b.width > 0)) b.width = b.bike ? 1.041 : 1.300;
        c.distance = -2.5 - slot * 2.1;
        c.lateral = (slot % 2 ? 1.0 : -1.0) *
            std::min(1.6, LaneLimit(c, Interpolate(c.distance).width) * 0.5);
        c.place = slot + 1;
        Driver& d = drivers_[i];
        d.sustainedPlace = c.place;
        d.drawSeed = Mix(seed ^ (0x41ab9271u + i));
        d.brainSeed = Mix(seed ^ (0x2b2ade61u + i));
        d.aiSkill = 0.87 + Draw01(d.brainSeed) * 0.12;
        d.aiLane = (Draw01(d.brainSeed) * 2.0 - 1.0) * 0.48;
    }
    ready_ = true;
    return true;
}
void Race::Emit(Cue cue, int i, Item item, int other) {
    const Car& c = cars[i];
    events.push_back({cue, i, item, c.distance, c.lateral, other});
}
void Race::Step(double dt, const Input& input) {
    events.clear();
    if (!ready_ || done || !std::isfinite(dt) || dt < 0) return;
    pending_.shiftUp |= input.shiftUp;
    pending_.shiftDown |= input.shiftDown;
    if (input.use) pending_.back = input.back;
    pending_.use |= input.use;
    pending_.steer = Bound(input.steer, -1, 1);
    pending_.throttle = Unit(input.throttle);
    pending_.brake = Unit(input.brake);
    pending_.drift = input.drift;
    // Cap CPU catch-up after long stalls or pauses. Never step a kart directly
    // across a pickup, rail or opponent by using the render frame as delta.
    remainder_ += std::min(dt, 0.25);
    while (remainder_ + 1e-11 >= StepSeconds && !done) {
        remainder_ -= StepSeconds;
        if (countdown > 0) {
            countdown -= StepSeconds;
            if (countdown < 1e-9) {
                countdown = 0;
                Emit(Cue::Go, 0);
            }
        } else {
            Tick(pending_);
        }
        pending_.shiftUp = pending_.shiftDown = pending_.use = false;
    }
}

double Race::Limit(const Car& c, int gear) const {
    // The first three gear markers are common across builds. Only the top
    // speed varies with the engine and coin bonus. 5/10 and 0 coins = 160.
    const double top = gear == 4 ? 1.0 + (c.build.speed - 5) * 0.012 + c.coins * 0.005 : 1.0;
    return GearKmh[gear] / 3.6 * top;
}
double Race::SafeSpeed(const Car& c) const {
    // Lateral acceleration v² / r. Preview braking distance, not just the
    // current corner, so there is time to anticipate a gear recommendation.
    const double turnBudget = (19.0 + c.build.grip * 1.6) * (c.build.bike ? 1.08 : 1.0);
    double target = Limit(c, 4);
    for (double ahead : {0.0, 9.0, 19.0, 30.0, 44.0, 60.0}) {
        const double bend = std::abs(Interpolate(c.distance + ahead).curvature);
        if (bend < 0.0001) continue;
        const double safeSquared = turnBudget / bend + 2.0 * 15.5 * ahead;
        if (safeSquared < target * target) target = std::sqrt(safeSquared);
    }
    return std::max(12.0, target);
}
Input Race::Think(int i, double targetSpeed) {
    Driver& d = drivers_[i];
    const Car& c = cars[i];
    Decay(d.aiDelay);
    Decay(d.aiUseDelay);
    if (d.aiDelay > 0) return d.ai;
    d.aiDelay = 0.065 + Draw01(d.brainSeed) * 0.065;
    Input act{};
    const double laneWidth = LaneLimit(c, Interpolate(c.distance + 9).width);
    const double curve = Interpolate(c.distance + std::max(4.0, c.speed * 0.32)).curvature;
    double target = laneWidth * Bound(d.aiLane + curve * 6.0, -0.68, 0.68);
    // Choose one reachable incentive. A held item reduces pressure on boxes.
    double best = 0;
    for (const Pickup& p : pickups) {
        if (p.cooldown > 0 || (p.kind == PickupKind::Box && c.item != Item::None)
            || (p.kind == PickupKind::Coin && c.coins >= 10)) continue;
        const double ahead = Gap(p.distance, c.distance);
        if (ahead < 0.1 || ahead > 16 + c.speed * 0.72) continue;
        const double cost = std::abs(p.lateral - c.lateral);
        if (cost > ahead * 0.27 + 1.2) continue;
        const double priority = p.kind == PickupKind::Box ? 12.0 : (p.kind == PickupKind::Pad ? 10.0 : 4.0);
        const double score = priority - cost * 0.55 - ahead * 0.075;
        if (score > best) { target = p.lateral; best = score; }
    }
    // Do not lock into an opponent's lane when approaching from behind.
    for (int j = 0; j < Drivers; ++j) {
        if (i == j || cars[j].finished) continue;
        const double ahead = Gap(cars[j].distance, c.distance);
        if (ahead > 0 && ahead < 7 && cars[j].speed <= c.speed + 0.5 &&
            std::abs(cars[j].lateral - target) < 1.7) {
            const double side = cars[j].lateral > 0 ? -1 : 1;
            target = cars[j].lateral + side * 2.15;
        }
    }
    target = Bound(target, -0.82 * laneWidth, 0.82 * laneWidth);
    const double anticipation = c.speed * std::sin(c.slip) * 0.27;
    const double steering = (target - c.lateral - anticipation) / (2.6 + c.speed * 0.13);
    const double turn = Bound(curve * c.speed * c.speed * 0.014, -0.75, 0.75);
    act.steer = Bound(steering + turn, -1.0, 1.0);
    act.drift = c.speed > 15.0 && std::abs(curve) > (c.drifting ? 0.016 : 0.024) &&
        (c.drifting || std::abs(act.steer) > 0.21) && std::abs(c.lateral) < laneWidth * 0.84;
    const double desired = targetSpeed * d.aiSkill * (act.drift ? 1.08 : 1.0);
    act.throttle = Unit((desired - c.speed + 1.7) / 2.2);
    if (c.boost > 0 && std::abs(curve) < 0.015) act.throttle = 1;
    else act.brake = Unit((c.speed - desired - 1.5) / 5.0);
    if (c.item != Item::None && d.aiUseDelay <= 0) {
        const int j = Ahead(i);
        const bool aligned = j >= 0 && std::abs(cars[j].lateral - c.lateral) < 3.0;
        const bool near = std::any_of(cars.begin(), cars.end(), [&](const Car& other) {
            return &other != &c && !other.finished && std::abs(Gap(other.distance,c.distance)) < 4.2
                && std::abs(other.lateral - c.lateral) < 3.0;
        });
        act.back = c.item == Item::Pina || (c.item == Item::Gorra && !aligned);
        act.use = c.item == Item::Escoba ? near :
            (c.item == Item::Varita ? aligned && cars[j].distance - c.distance < 55.0 :
            (c.item == Item::Gorro ? j >= 0 : true));
        if (act.use) d.aiUseDelay = 0.7 + Draw01(d.brainSeed) * 0.8;
    }
    d.ai = act;
    d.ai.use = false;
    return act;
}
void Race::Drive(int i, const Input& input, double targetSpeed) {
    Car& c = cars[i];
    Driver& d = drivers_[i];
    Decay(d.shiftDelay);
    Decay(d.gearHold);
    Decay(d.driftDelay);
    d.spam = std::max(0.0, d.spam - 2.0 * StepSeconds);
    Decay(d.warnDelay);
    Decay(d.pickupDelay);
    Decay(d.useDelay);
    Decay(c.shield);
    Decay(c.stun);
    Decay(c.boost);
    if (c.boost <= 0) d.boostPower = 0;
    const bool blocked = c.stun > 0;
    const double gas = blocked ? 0 : input.throttle;
    const double brake = blocked ? 0 : input.brake;
    const bool automatic = i != 0 || autopilot || autoShift;
    // Holding the brake from rest selects reverse on the human kart only.
    // Keep the speed magnitude non-negative for the RPM/audio/HUD interfaces.
    const bool human = i == 0 && !autopilot;
    // Count real button edges even if a request would be rejected at a stop
    // or ignored while shifting. Normal downshifts in sequence remain possible.
    const bool pressed = human && (input.shiftUp || input.shiftDown);
    if (pressed) {
        d.spam += input.shiftUp && input.shiftDown ? 2.0 : 1.0;
        if (d.spam >= 2.32) {
            if (c.penalty <= 0) {
                c.speed *= 0.85;
                Emit(Cue::Penalty, i);
            }
            c.penalty = 1.0;
            d.spam = 1.7;
        }
    }
    if (!human && c.reverse) {
        c.reverse = false;
        c.speed = 0;
    }
    const bool wantsReverse = human && brake > 0.45 && gas < 0.15 && !blocked;
    if (wantsReverse && c.speed < 0.35 && !c.reverse) d.reverseHold += StepSeconds;
    else d.reverseHold = 0;
    if (d.reverseHold >= 0.32) {
        c.reverse = true;
        c.gear = c.recommended = 1;
        c.boost = c.driftCharge = d.boostPower = d.driftSide = 0;
        c.drifting = false;
        d.reclaimAfter = std::max(d.reclaimAfter, c.distance + 2.5);
        Emit(Cue::Shift, i);
    }
    if (c.reverse) {
        const double force = wantsReverse ? brake * 5.6 : -(8.0 + gas * 10.0);
        c.speed = Bound(c.speed + force * StepSeconds, 0.0, 6.0);
        c.rpm = c.speed / 6.0;
        c.steer = Blend(c.steer, blocked ? 0 : input.steer, StepSeconds * 8.0);
        c.yaw = Blend(c.yaw, c.steer * 0.49, StepSeconds * 9.0);
        c.slip = Blend(c.slip, c.yaw, StepSeconds * 8.0);
        c.lean = Blend(c.lean, 0, StepSeconds * 9.0);
        c.distance = std::max(-55.0, c.distance - c.speed * std::cos(c.slip) * StepSeconds);
        if (c.distance <= -55.0) c.speed = c.rpm = 0;
        c.lateral -= c.speed * std::sin(c.slip) * StepSeconds;
        d.stalling = Unit(d.stalling + StepSeconds * 0.70);
        Contain(i);
        if (c.speed <= 0 && !wantsReverse) {
            c.reverse = false;
            Emit(Cue::Shift, i);
        }
        return;
    }
    if (input.use && !blocked) Use(i, input.back);
    const Point road = Interpolate(c.distance);
    const double grip = 0.8 + 0.04 * c.build.grip;
    const double maxLateral = LaneLimit(c, road.width);
    const double verge = Unit((std::abs(c.lateral) - maxLateral * 0.83) /
        std::max(0.1, maxLateral * 0.17));
    double steeringRate = c.build.bike ? 10.0 : 7.7;
    steeringRate *= (1.0 - 0.023 * (c.build.weight - 5));
    c.steer = Blend(c.steer, blocked ? 0 : input.steer, steeringRate * StepSeconds);
    const bool canDrift = !blocked && input.drift && c.speed > 10.0 && brake < 0.85;
    if (!c.drifting && canDrift && std::abs(c.steer) > 0.18 && d.driftDelay <= 0) {
        c.drifting = true;
        d.driftSide = c.steer < 0 ? -1 : 1;
        c.driftCharge = 0;
        c.kick = 0.28;
        d.driftDelay = 0.54;
        c.yaw += d.driftSide * (c.build.bike ? 0.16 : 0.21);
        c.slip -= d.driftSide * 0.055 / grip;
        c.speed *= 0.984;
        Emit(Cue::Drift, i);
    }
    if (c.drifting && !canDrift) {
        const int level = static_cast<int>(c.driftCharge);
        if (!blocked && !input.drift && level >= 1) {
            const double scale = 0.8 + 0.04 * c.build.miniTurbo;
            Boost(i, (0.32 + level * 0.39) * scale, 0.075 + level * 0.035 * scale, Item::None);
        }
        c.drifting = false;
        c.driftCharge = d.driftSide = 0;
    }
    if (c.drifting) {
        const double load = Unit(std::abs(c.steer) * 1.35 + std::abs(road.curvature) * 7.0);
        const double chargeRate = load * Unit(c.speed / 19.0) * (1.0 - verge) *
            (0.89 + 0.041 * c.build.miniTurbo);
        c.driftCharge = std::min(3.0, c.driftCharge + chargeRate * StepSeconds);
    }

    const int current = c.gear;
    const double cap = Limit(c, current);
    const double ideal = targetSpeed * (c.drifting ? 1.09 : 1.0);
    // Dead band between third and fourth: hold a gear through short bends.
    // Require a sustained slowdown, not just a tight bend in the look-ahead.
    const bool down = current > 1 && (c.speed < Limit(c, current - 1) * (current==4 ? .825 : .76) ||
        (ideal < Limit(c, current - 1) * 0.88 && c.speed < Limit(c, current - 1) * 0.84));
    const bool up = current < 4 && c.speed >= cap * (current == 3 ? 0.955 : 0.925)
        && ideal > cap * (current == 3 ? 1.05 : 1.02);
    if (down) d.shiftTrend = std::min(d.shiftTrend,0.0) - StepSeconds;
    else if (up) d.shiftTrend = std::max(d.shiftTrend,0.0) + StepSeconds;
    else d.shiftTrend = 0;
    c.recommended = current;
    if (down && (current != 4 || c.speed < 20.0 || (d.shiftTrend <= -0.32 && d.gearHold <= 0)))
        c.recommended = current - 1;
    if (up && (current != 3 || (d.shiftTrend >= 0.18 && d.gearHold <= 0)))
        c.recommended = current + 1;
    int request = automatic ? c.recommended : current;
    if (input.shiftUp != input.shiftDown) request = current + (input.shiftUp ? 1 : -1);
    if (!blocked && c.penalty <= 0 && request != current && d.shiftDelay <= 0) {
        const bool invalid = request < 1 || request > 4 ||
            (request < current && c.speed > 1.17 * Limit(c, request)) ||
            (request > current && c.speed < 0.54 * cap);
        if (invalid) {
            if (d.warnDelay <= 0) {
                Emit(Cue::Error, i);
                d.warnDelay = 0.85;
            }
        } else {
            c.gear = c.recommended = request;
            d.shiftTrend = 0;
            d.gearHold = current + request == 7 ? 1.25 : 0;
            d.shiftDelay = 0.21;
            d.speedCapDelay = 0;
            Emit(Cue::Shift, i);
        }
    }
    const double baseLimit = Limit(c, c.gear);
    const bool limiter = c.gear < 4 && c.speed >= baseLimit * 0.985 && gas > 0.55;
    const bool labour = c.gear > 1 && c.speed < Limit(c, c.gear - 1) * 0.63 && gas > 0.55;
    if (limiter || labour) d.speedCapDelay += StepSeconds;
    else d.speedCapDelay = 0;
    if (!automatic && d.speedCapDelay > 0.38 && d.warnDelay <= 0 && c.boost <= 0) {
        Emit(Cue::Error, i);
        d.warnDelay = 2.4;
    }
    c.rpm = Unit(c.speed / baseLimit);
    const double acceleration = GearAccel[c.gear] * (0.78 + 0.044 * c.build.acceleration)
        * (1.0 - 0.018 * (c.build.weight - 5.0)) * (c.build.bike ? 1.035 : 1.0);
    const double engine = acceleration * (1.0 - 0.26 * c.rpm * c.rpm)
        * (d.shiftDelay > 0.135 ? 0.32 : 1.0) * (labour ? 0.62 : 1.0);
    const double loss = (1 - gas) * (1.9 + c.speed * 0.046) + brake * 24.0 + verge * 6.0 / grip;
    const double boostCap = c.boost > 0 ? std::max(baseLimit, Limit(c, 4) * (1.0 + d.boostPower)) : baseLimit;
    const double thrust = c.penalty > 0 ? 0.18 * gas * engine - 5.0 :
        gas * engine + (c.boost > 0 ? 17.0 + d.boostPower * 36 : 0);
    const double downhill = -3.8 * std::sin(road.pitch);
    if (c.speed > boostCap) c.speed = std::max(boostCap, c.speed - (10.0 + loss) * StepSeconds);
    else c.speed = Bound(c.speed + (thrust + downhill - loss) * StepSeconds, 0.0, boostCap);

    // Karts on this spline follow the general bearing of the road. Cornering
    // load produces an outward slip, and steering counters it. A drift rotates
    // the body before the velocity aligns, retaining a wider sliding arc.
    const double bendLoad = road.curvature * c.speed * c.speed / (29.0 * grip);
    const double angleRange = (c.build.bike ? 0.48 : 0.43) / (1.0 + c.speed * 0.014);
    const double turnBias = c.drifting ? d.driftSide * 0.13 : 0.0;
    const double angle = (c.steer * angleRange + turnBias) * Unit(c.speed / 4.0);
    const double outward = Bound(bendLoad * (c.drifting ? 0.11 : 0.15), -0.40, 0.40);
    const double bite = c.kick / 0.28;
    const double heading = angle + (c.drifting ? d.driftSide * (0.30 + bite * 0.28) : 0);
    const double velocity = angle - outward - (c.drifting ? d.driftSide * (0.105 + bite * 0.15) : 0);
    const double traction = grip * (c.drifting ? 4.7 - 2.8 * bite : 11.5) * (1.0 - 0.21 * verge);
    c.yaw = Blend(c.yaw, heading, StepSeconds * (10.0 + 15.0 * bite));
    c.slip = Blend(c.slip, velocity, StepSeconds * traction);
    c.lean = Blend(c.lean, c.yaw * (c.build.bike ? 1.03 : -0.16), StepSeconds * 7.6);
    const double overload = std::max(0.0, std::abs(bendLoad) - (c.drifting ? 1.5 : 1.13));
    c.speed *= 1.0 - StepSeconds * std::min(1.2, 0.32 * overload);
    const double radiusAdjust = Bound(1.0 - c.lateral * road.curvature, 0.88, 1.12);
    c.distance += c.speed * std::cos(c.slip) / radiusAdjust * StepSeconds;
    c.lateral += (c.speed * std::sin(c.slip) + d.bumper) * StepSeconds;
    d.bumper *= 1.0 - StepSeconds * 5.9;
    Contain(i);

    // Better places count straight away. A worse position must be sustained.
    d.sustainedPlace = std::min<double>(c.place,
        Blend(d.sustainedPlace, c.place, StepSeconds / 6.0));
    const bool hangingBack = time > 2.5 && !blocked && c.invincible <= 0 && c.speed < 8.0 &&
        (gas < 0.28 || brake > 0.7);
    d.stalling = Unit(d.stalling + StepSeconds * (hangingBack ? 0.70 : -0.075));
}
void Race::Contain(int i) {
    Car& c = cars[i];
    const double edge = LaneLimit(c, Interpolate(c.distance).width);
    if (std::abs(c.lateral) <= edge) return;
    const double side = c.lateral > 0 ? 1 : -1;
    c.lateral = side * edge;
    if (c.slip * side > 0) c.slip *= -0.12;
    if (drivers_[i].bumper * side > 0) drivers_[i].bumper = 0;
    c.speed *= 1.0 - StepSeconds * 0.33;
}
void Race::Contacts() {
    // Project both oriented footprints into the same road frame. Nearby s
    // values on the inside of a hairpin need more clearance than on a straight.
    // Resolve the shortest penetration first. A pinned kart transfers its
    // unused correction to the other one. Repeat only when a pair moved.
    for (int pass=0; pass<9; ++pass) {
        bool moved=false;
        for (int i=0; i<Drivers; ++i) for (int j=i+1; j<Drivers; ++j) {
            Car& a=cars[i];
            Car& b=cars[j];
            if (a.finished || b.finished) continue;
            const double ds=Gap(a.distance,b.distance);
            bool& touching = drivers_[i].touching[j];
            if (std::abs(ds)>8.0 || std::abs(a.lateral-b.lateral)>5.0) {
                touching=false;
                continue;
            }
            const Pose pa=Sample(a.distance,a.lateral), pb=Sample(b.distance,b.lateral);
            const double yaw=pa.yaw + 0.5*Angle(pb.yaw-pa.yaw);
            const double cs=std::cos(yaw), sn=std::sin(yaw);
            const double dx=(pa.x-pb.x)*cs+(pa.y-pb.y)*sn;
            const double dy=(pa.y-pb.y)*cs-(pa.x-pb.x)*sn;
            const double ax=std::abs(std::cos(pa.yaw+a.yaw-yaw)), ay=std::abs(std::sin(pa.yaw+a.yaw-yaw));
            const double bx=std::abs(std::cos(pb.yaw+b.yaw-yaw)), by=std::abs(std::sin(pb.yaw+b.yaw-yaw));
            const double overlapX=.5*(a.build.length*ax+a.build.width*ay+b.build.length*bx+b.build.width*by)
                +.09-std::abs(dx);
            const double overlapY=.5*(a.build.width*ax+a.build.length*ay+b.build.width*bx+b.build.length*by)
                +.09-std::abs(dy);
            if (overlapX<.0001 || overlapY<.0001) {
                // The separation solver may run every tick. Rearm an impact
                // only after a real gap, never on a timer while still rubbing.
                if (overlapX<-.22 || overlapY<-.22) touching=false;
                continue;
            }
            const double side=dy>=0?1.0:-1.0;
            const double along=ds>=0?1.0:-1.0;
            const double roomA=std::max(0.0,LaneLimit(a,pa.halfWidth)-side*a.lateral);
            const double roomB=std::max(0.0,LaneLimit(b,pb.halfWidth)+side*b.lateral);
            const double moveA=(2.0+b.build.weight)/(4.0+a.build.weight+b.build.weight);
            const bool flanks=overlapY<overlapX && roomA+roomB>overlapY+.015;
            if (flanks) {
                const double amount=overlapY+.012;
                const double partA=Bound(amount*moveA,std::max(0.0,amount-roomB),roomA);
                a.lateral+=side*partA;
                b.lateral-=side*(amount-partA);
            } else {
                // Convert metres of longitudinal overlap into arc distance.
                const double ratio=std::abs(ds)>.1?Bound(std::abs(dx/ds),.45,1.45):1.0;
                const double amount=(overlapX+.012)/ratio;
                a.distance+=along*amount*moveA;
                b.distance-=along*amount*(1.0-moveA);
                Contain(i);
                Contain(j);
            }
            moved=true;
            Driver& da=drivers_[i];
            Driver& db=drivers_[j];
            if (touching) continue;
            touching=true;
            if (da.contactDelay[j]>0) continue;
            da.contactDelay[j]=.52;
            const double relative=Bound(std::abs(a.speed-b.speed),0.0,20.0);
            const double shove=(flanks?7.8:3.6)+relative*.17;
            da.bumper=Bound(da.bumper+side*moveA*shove,-8,8);
            db.bumper=Bound(db.bumper-side*(1.0-moveA)*shove,-8,8);
            if (!flanks && !a.reverse && !b.reverse) {
                const double impulse=Bound((a.speed-b.speed)*.82,-10,10);
                if (impulse*along<0) {
                    a.speed-=impulse*moveA;
                    b.speed+=impulse*(1.0-moveA);
                }
            }
            a.speed*=1.0-.10*moveA;
            b.speed*=1.0-.10*(1.0-moveA);
            a.impact=std::max(a.impact,.40);
            b.impact=std::max(b.impact,.40);
            Emit(Cue::Contact,i,Item::None,j);
            if (a.shield>0) Hit(j,i,Item::Pizza,.65);
            if (b.shield>0) Hit(i,j,Item::Pizza,.65);
        }
        if (!moved) break;
    }
}
void Race::Rank() {
    std::array<int, Drivers> order{};
    for (int i = 0; i < Drivers; ++i) {
        Car& c = cars[i];
        order[i] = i;
        if (c.finished) continue;
        const int lap = std::clamp(1 + static_cast<int>(std::floor(c.distance / length)), 1, Laps);
        if (c.distance >= drivers_[i].reclaimAfter) {
            if (lap > c.lap) Emit(Cue::Lap, i);
            c.lap = lap;
        }
        if (c.distance >= Laps * length) {
            c.finished = true;
            c.finishTime = time;
            ++finishCount_;
            Emit(Cue::Finish, i);
        }
    }
    std::sort(order.begin(), order.end(), [&](int a, int b) {
        const Car& lhs = cars[a];
        const Car& rhs = cars[b];
        if (lhs.finished != rhs.finished) return lhs.finished;
        if (lhs.finishTime != rhs.finishTime) return lhs.finishTime < rhs.finishTime;
        if (lhs.distance != rhs.distance) return lhs.distance > rhs.distance;
        return a < b;
    });
    for (int k = 0; k < Drivers; ++k) cars[order[k]].place = k + 1;
    done = cars[0].finished;
}
void Race::Tick(const Input& input) {
    time += StepSeconds;
    int leaderLap = 1;
    for (int i = 0; i < Drivers; ++i) {
        Car& c = cars[i];
        leaderLap = std::max(leaderLap, c.lap);
        Decay(c.impact); Decay(c.cast); Decay(c.confirm); Decay(c.swap);
        Decay(c.penalty); Decay(c.kick); Decay(c.invincible);
        for (double& t : drivers_[i].contactDelay) Decay(t);
    }
    for (Pickup& p : pickups) {
        if (p.cooldown > 0) Decay(p.cooldown);
        // Pads are shared across racers. Defer a lane change if anyone is
        // approaching or crossing the pad so it cannot move under a driver.
        if (p.kind != PickupKind::Pad || p.padLap >= leaderLap) continue;
        const bool occupied = std::any_of(cars.begin(), cars.end(), [&](const Car& c) {
            const double ahead = Gap(p.distance, c.distance);
            return !c.finished && ahead > -15.0 && ahead < 70.0;
        });
        if (!occupied) {
            if ((leaderLap - p.padLap) % 2 && std::abs(p.lateral) <= Interpolate(p.distance).width * .58)
                p.lateral *= -1;
            p.padLap = leaderLap;
        }
    }
    for (int i = 0; i < Drivers; ++i) {
        if (cars[i].finished) continue;
        const double safe = SafeSpeed(cars[i]);
        const Input act = (i == 0 && !autopilot) ? input : Think(i, safe);
        Drive(i, act, safe);
    }
    Contacts();
    Rank();
    if (done) return;
    UpdateShots();
    for (int i = 0; i < Drivers; ++i) if (!cars[i].finished) Collect(i);
}

DrawContext Race::DrawState(int i) const {
    if (!ValidDriver(i)) return {};
    const Car& c = cars[i];
    const Driver& d = drivers_[i];
    double front = c.distance;
    for (const Car& other : cars) front = std::max(front, other.distance);
    return {c.place, c.lap, d.sustainedPlace, (front - c.distance) / 34.0, d.stalling, d.previous};
}
Item Race::Draw(int i) {
    Driver& d = drivers_[i];
    const Weights weights = ItemWeights(DrawState(i));
    double total = 0;
    for (double weight : weights) total += weight;
    double roll = Draw01(d.drawSeed) * total;
    for (int k = 1; k < static_cast<int>(weights.size()); ++k) {
        if (roll < weights[k]) {
            d.previous = static_cast<Item>(k);
            return d.previous;
        }
        roll -= weights[k];
    }
    return Item::Pesos;
}
void Race::Give(int i, Item item) {
    if (!ValidDriver(i) || ItemIndex(item) < 0 || ItemIndex(item) > 9) return;
    Car& c = cars[i];
    c.item = item;
    c.uses = item == Item::Escoba ? 5 : (item == Item::None ? 0 : 1);
    drivers_[i].aiUseDelay = 0.5 + Draw01(drivers_[i].brainSeed) * 1.3;
}
void Race::ResetCar(int i) {
    if (!ready_ || !ValidDriver(i) || cars[i].finished) return;
    Car& c = cars[i];
    c.lateral = c.steer = c.yaw = c.slip = c.lean = c.stun = 0;
    c.speed = c.rpm = c.boost = c.driftCharge = 0;
    c.drifting = false;
    c.reverse = false;
    c.gear = c.recommended = 1;
    c.invincible = 1.4;
    Driver& d = drivers_[i];
    d.bumper = d.driftSide = d.aiDelay = d.boostPower = d.reverseHold = 0;
}
void Race::Collect(int i) {
    Car& c = cars[i];
    Driver& d = drivers_[i];
    if (c.distance < 0 || c.stun > 0 || c.reverse || c.distance < d.reclaimAfter) return;
    for (Pickup& p : pickups) {
        if (p.cooldown > 0) continue;
        const double dx = std::abs(Gap(p.distance, c.distance));
        if (dx > 2.5) continue;
        const double dy = std::abs(p.lateral - c.lateral);
        switch (p.kind) {
        case PickupKind::Pad:
            if (dy <= 1.8 + Margin(c) && c.distance - d.lastPad > 8.0) {
                d.lastPad = c.distance;
                Boost(i, 0.85, 0.14, Item::None);
            }
            break;
        case PickupKind::Box:
            if (dx <= 1.4 && dy <= 0.68 + Margin(c) && c.item == Item::None && d.pickupDelay <= 0) {
                Give(i, Draw(i));
                d.pickupDelay = 0.8;
                p.cooldown = 1.6;
                Emit(Cue::Pickup, i, c.item);
            }
            break;
        case PickupKind::Coin:
            if (dx <= 1.1 && dy <= 0.46 + Margin(c) && c.coins < 10) {
                ++c.coins;
                p.cooldown = 2.5;
                Emit(Cue::Coin, i, Item::Pesos);
            }
            break;
        }
    }
}
int Race::Ahead(int i) const {
    int nearest = -1;
    for (int j = 0; j < Drivers; ++j) {
        if (cars[j].finished || cars[j].distance <= cars[i].distance) continue;
        if (nearest < 0 || cars[j].distance < cars[nearest].distance) nearest = j;
    }
    return nearest;
}
void Race::Boost(int i, double duration, double power, Item item) {
    Car& c = cars[i];
    // No stacking durations or powers by repeatedly hitting the same pad.
    if (duration >= c.boost) {
        c.boost = duration;
        drivers_[i].boostPower = power;
        Emit(Cue::Boost, i, item);
    }
}
bool Race::Hit(int i, int source, Item item, double strength) {
    Car& c = cars[i];
    if (c.finished || i == source || (i == 0 && god) || c.shield > 0 || c.invincible > 0) return false;
    const double factor = strength * (1.0 - 0.027 * (c.build.weight - 5.0));
    c.speed *= Bound(1.0 - 0.39 * factor, 0.5, 0.94);
    c.stun = 0.35 * factor * (1.0 - 0.035 * (c.build.invincibility - 5.0));
    c.invincible = 1.2;
    c.impact = .40;
    c.kick = 0;
    cars[source].confirm = .55;
    c.coins = std::max(0, c.coins - 3);
    c.drifting = false;
    c.boost = c.driftCharge = 0;
    Driver& d = drivers_[i];
    d.driftSide = d.boostPower = 0;
    d.bumper = (c.lateral < cars[source].lateral ? -1.0 : 1.0) * 4 * factor;
    Emit(Cue::Hit, i, item, source);
    return true;
}
void Race::Use(int i, bool back) {
    Car& c = cars[i];
    Driver& d = drivers_[i];
    const Item item = c.item;
    if (item == Item::None || !c.uses || d.useDelay > 0) return;
    const int target = Ahead(i);
    if ((item == Item::Gorro || item == Item::Varita) && target < 0) return;
    if (--c.uses == 0) c.item = Item::None;
    d.useDelay = 0.23;
    c.thrown = item;
    c.cast = .40;
    Emit(Cue::Launch, i, item, item == Item::Varita || item == Item::Gorro ? target : -1);
    switch (item) {
    case Item::Burrito: Boost(i, 1.45, 0.19, item); break;
    case Item::CatBurger: Boost(i, 6.0, 0.19, item); break;
    case Item::Pizza:
        c.shield = 4.0;
        Boost(i, 4.0, 0.17, item);
        break;
    case Item::Pesos:
        c.coins = std::min(10, c.coins + 3);
        Emit(Cue::Coin, i, item);
        break;
    case Item::Escoba:
        for (int j = 0; j < Drivers; ++j) {
            if (j == i) continue;
            const double dx = Gap(cars[j].distance, c.distance), dy = cars[j].lateral - c.lateral;
            if (dx * dx + dy * dy <= 5.5 * 5.5) Hit(j, i, item, 0.72);
        }
        break;
    case Item::Gorra: {
        // A slight correction at launch, then a straight, bouncing projectile.
        const double launchSpeed = back ? -24.0 : std::min(64.0, std::max(29.0, c.speed+19.0));
        double aim = c.steer * 5.0;
        if (!back && target>=0) {
            const Car& victim = cars[target];
            const double lateral = victim.lateral-c.lateral;
            const double gap = victim.distance-c.distance;
            if (gap < 55.0 && std::abs(lateral) < 3.2) {
                aim = Bound(lateral * std::max(4.0,launchSpeed-victim.speed)/std::max(2.0,gap),-12,12);
            }
        }
        shots.push_back({item, i, c.distance + (back ? -1.2 : 1.2), c.lateral,
            4.0, launchSpeed, aim, -1});
        break;
    }
    case Item::Gorro:
        shots.push_back({item, i, c.distance + .9, c.lateral, 6.0, 70.0, 0, target});
        break;
    case Item::Pina:
        shots.push_back({item, i, c.distance + (back ? -1.45 : 1.45), c.lateral,
            back ? 1.3 : 2.7, back ? 0.0 : std::max(29.0,c.speed+17), back ? 0.0 : c.steer * 4.0, -1});
        break;
    case Item::Varita:
        shots.push_back({item, i, c.distance, c.lateral, .87, 112.0,
            Bound((cars[target].lateral-c.lateral)*3.5,-8.5,8.5) + c.steer * 2.0, target});
        break;
    case Item::None: break;
    }
}
void Race::UpdateShots() {
    for (Shot& shot : shots) {
        const int owner = shot.owner;
        shot.age += StepSeconds;
        Decay(shot.life);
        if (shot.life < 1e-9) shot.life = 0;
        const bool tracking = shot.item == Item::Gorro;
        const bool wand = shot.item == Item::Varita;
        const bool explosive = shot.item == Item::Pina;
        if (tracking || wand) {
            if (!ValidDriver(shot.target) || cars[shot.target].finished ||
                (wand && (cars[owner].finished || Ahead(owner) != shot.target))) {
                shot.life = 0;
                continue;
            }
            if (tracking) {
                const double toTarget = cars[shot.target].lateral - shot.lateral;
                shot.lateralSpeed = Bound(toTarget * 18.0, -32.0, 32.0);
                const double gap = cars[shot.target].distance - shot.distance;
                if (gap < -2.0) { shot.life = 0; continue; }
                // Allow lateral homing to finish even at point-blank range.
                shot.speed = Bound(cars[shot.target].speed + gap * 8.0, 0.0, 70.0);
            } else {
                // A visible ray with an initial aim cone. A target can dodge it.
                const double gap = cars[shot.target].distance - shot.distance;
                if (gap < -2.0) { shot.life=0; continue; }
                const double closing = std::max(shot.age < .18 ? 0.0 : 24.0,gap/std::max(.04,.26-shot.age));
                shot.speed = Bound(cars[shot.target].speed + closing,0,112);
            }
        } else if (shot.item == Item::Gorra) {
            shot.speed = shot.speed>0 ? std::min(68.0,shot.speed+15.0*StepSeconds) :
                std::max(-42.0,shot.speed-16.0*StepSeconds);
        }
        shot.distance += shot.speed * StepSeconds;
        shot.lateral += shot.lateralSpeed * StepSeconds;
        const double edge = std::max(0.0, Interpolate(shot.distance).width - 0.32);
        if (std::abs(shot.lateral) > edge) {
            shot.lateral = Bound(shot.lateral, -edge, edge);
            if (wand) { shot.life = 0; continue; }
            shot.lateralSpeed *= -0.92;
        }
        for (int j = 0; j < Drivers; ++j) {
            if (j == owner || cars[j].finished || (shot.target >= 0 && j != shot.target)) continue;
            Car& target = cars[j];
            const double dx = shot.target >= 0 ? target.distance - shot.distance : Gap(target.distance, shot.distance);
            if ((tracking || wand) && shot.age < .18) continue;
            const double radius = explosive ? .95 : (wand ? .88 : .80);
            if (std::abs(dx) > .5*target.build.length + radius ||
                std::abs(target.lateral - shot.lateral) > Margin(target) + radius) continue;
            if (wand) {
                Car& source = cars[owner];
                const double gap = target.distance - source.distance;
                if (gap > 0 && gap <= 55.0 && target.invincible <= 0 && target.shield <= 0 &&
                    !(j == 0 && god)) {
                    std::swap(source.distance, target.distance);
                    std::swap(source.lateral, target.lateral);
                    source.invincible = target.invincible = 1.2;
                    source.swap = target.swap = .70;
                    source.partner = j;
                    target.partner = owner;
                    source.confirm = .55;
                    target.impact = .40;
                    Contain(owner);
                    Contain(j);
                    Emit(Cue::Swap, owner, Item::Varita, j);
                    Contacts();
                    Rank();
                }
            } else if (!explosive) {
                Hit(j, owner, shot.item, tracking ? 1.0 : 0.93);
            }
            shot.life = 0;
            break;
        }
        if (explosive && shot.life <= 0) {
            events.push_back({Cue::Explosion, owner, Item::Pina, shot.distance, shot.lateral});
            for (int j = 0; j < Drivers; ++j) {
                const double dx = Gap(cars[j].distance, shot.distance);
                const double dy = cars[j].lateral - shot.lateral;
                if (dx * dx + dy * dy <= 5.3 * 5.3) Hit(j, owner, Item::Pina, 1.06);
            }
        }
    }
    shots.erase(std::remove_if(shots.begin(), shots.end(),
        [](const Shot& p) { return p.life <= 0; }), shots.end());
}
} // namespace pk
