#include "Race.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace pk {
namespace {
constexpr double StepSeconds = 1.0 / 120.0;
constexpr double FullTurn = 6.28318530717958647692;
constexpr double HopDuration = 0.30;
constexpr double SpinDuration = 0.46;
constexpr double ScaleFromV2 = 69.0 / 84.0;
constexpr double GearAccel[] = {0.0, 15.8, 12.1, 9.2, 6.4};
constexpr unsigned AllDrivers = (1u << Drivers) - 1u;
bool Selected(unsigned mask, int i) { return (mask & (1u << i)) != 0; }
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
    const double angle = c.yaw + c.hitSpin;
    const double projected = (std::abs(std::cos(angle)) * c.build.width +
        std::abs(std::sin(angle)) * c.build.length) * 0.5;
    return MiniScale(c) * std::max((c.build.bike ? 0.53 : 0.82) * ScaleFromV2, projected + 0.06);
}
double LaneLimit(const Car& c, double width) { return std::max(0.0, width - Margin(c)); }
int ItemIndex(Item item) { return static_cast<int>(item); }

void PopItem(Car& c) {
    c.item=c.reserve;
    c.uses=c.reserveUses;
    c.face=c.reserveFace;
    c.reserve=Item::None;
    c.reserveUses=0;
    c.reserveFace={};
    if (c.rouletteSlot==1) c.rouletteSlot=0;
}
void ExpireFaces(Car& c) {
    // Start on reveal. The second slot has its own timer and moving it to
    // the first slot never rolls another duration or grants extra time.
    if (c.reserve==Item::Buddha && c.rouletteSlot!=1) {
        Decay(c.reserveFace.left);
        if (c.reserveFace.left<=0.) {
            c.reserve=Item::None;
            c.reserveUses=0;
            c.reserveFace={};
        }
    }
    if (c.item==Item::Buddha && c.rouletteSlot!=0) {
        Decay(c.face.left);
        if (c.face.left<=0.) PopItem(c);
    }
}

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

Build TuneBuild(Build base, int pilot, int vehicle) {
    // Columns match the garage. Each pilot changes several attributes. Keep
    // collision dimensions independent of the driver, even for the special duo.
    static constexpr double profile[PilotCount][6] = {
        // accel, speed, mass, grip, recovery, turbo
        { 1.1, 0.,-.4, .3, 0., .2}, // Chavo
        {  .4,-.3,-.6, .5, .2,1.4},
        { -.3, .4, .2,1.3, 0.,-.1},
        { -.5,1.3, .7, .2,-.2,-.2},
        {  .2, .1, .4, .1,1.3,-.4},
        { -.8, .5,1.8,-.2, .8, .1}, // Edgar
        { -.4, .2, .2, .9,1.5,-.3},
        { -.5, .5,1.5, .2, .4, .2},
        {  .2,1.1, .1,-.3, .1, .3},
        {  .3, .3,-.2, .6,-.4,1.1},
        { -.1, .2, .7,1.2, .3,-.3},
        { 1.2,-.4, .8, .6, .3,-.5},
        { 1.5,-.2,-.9, .5, .1, .4},
        {  .1, .3,-.1, .3,1.1, .5},
        {  .3, .3, .2,1.0, .1,-.2},
        {  .6, .6,-.3, .6,-.2, .8}, // Jenny
        { 1.4,1.1,-.5,1.3, .7,1.4}, // Nermal
        { -.3, .8, .6, .7,-.2, .1}, // Harry
        {  .9,-.3,-.6, .4, .1,1.2}, // Tori
        {  .3,-.2, .9,1.1, .2,-.4}, // emanem
        { -.6, .4,1.7, .4, .1, .8}, // Sahur
        {  .3, .2, .2, .6, .1, .3}, // Subaru
        { 1.0,-.2,-.8, .8, 0.,1.0}  // Bart Simpson
    };
    if (pilot<0 || pilot>=PilotCount || vehicle<0 || vehicle>=VehicleCount) return base;
    double* values[]={&base.acceleration,&base.speed,&base.weight,&base.grip,&base.invincibility,&base.miniTurbo};
    for (int k=0;k<6;++k) *values[k]=Stat(*values[k]+profile[pilot][k]);
    // Compress performance differences around the fleet median. Keep mass
    // intact for the collision solver, partially compensate inertia on launch.
    base.acceleration=7.+.48*(base.acceleration-7.)+.20*(base.weight-5.);
    base.speed=7.+.46*(base.speed-7.);
    base.grip=7.+.60*(base.grip-7.);
    base.invincibility=6.+.60*(base.invincibility-6.);
    base.miniTurbo=7.+.54*(base.miniTurbo-7.);
    base.glider=vehicle==7;
    if (pilot==16 && vehicle==6) {
        base.acceleration=base.speed=base.grip=base.miniTurbo=10.;
        base.invincibility=9.5;
        base.weight=5.;
    }
    return base;
}
double MiniScale(const Car& c) {
    if (c.mini<=0.) return 1.;
    const double t=Unit(std::min((MiniDuration-c.mini)/.14,c.mini/.25));
    return 1.-.48*t*t*(3.-2.*t);
}
double TortaHeight(const Shot& shot) {
    const double rise=Unit(shot.age/.42);
    const double dive=shot.target<0?1.:Unit(shot.remaining/23.);
    return .68 + 2.52*rise*rise*(3.-2.*rise)*dive*dive*(3.-2.*dive);
}

const char* ItemName(Item item) {
    constexpr const char* Names[] = {
        "-", "Burrito", "BK", "Gorra", "Torta de Jam\xc3\xb3n",
        "Gorro", "Pina", "Varita", "Escoba", "3 Pesos", "Viagra", "Torta de H\xc3\xadgado", "Cuatro caras"
    };
    const int index = ItemIndex(item);
    static_assert(sizeof(Names)/sizeof(Names[0])==ItemCount,"item names");
    return Names[index >= 0 && index < ItemCount ? index : 0];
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
        // Pizza was effectively absent in a tight pack. Give the last three
        // places a floor once earned, even without a large time gap.
        const double tail = Unit((place - 5.0) / 3.0);
        w[ItemIndex(Item::Pizza)]     = behind ? 25 * tail + 18 * recovery : 0;
        w[ItemIndex(Item::Pill)]      = behind && !context.pillLocked ? 5 * tail + 6 * recovery : 0;
        w[ItemIndex(Item::Torta)]     = behind ? 4 * tail + 9 * recovery : 0;
        w[ItemIndex(Item::Gorro)]     = 8 + 8 * recovery;
        w[ItemIndex(Item::Pina)]      = 12 - 6 * recovery;
        w[ItemIndex(Item::Varita)]    = behind && place >= 5.0 ? 8 * recovery : 0;
        w[ItemIndex(Item::Escoba)]    = 13 - 8 * recovery;
        w[ItemIndex(Item::Pesos)]     = 35 - 30 * recovery;
    }
    // The back of a close pack needs a useful draw even at a small gap.
    // Don't reward deliberately stopping or hand out a second coin bundle.
    const double tailHelp = Unit((rank-4.)/4.)*(1.-Unit(context.stalling));
    if (rank>=5) {
        w[ItemIndex(Item::Pesos)] *= .38*(1.-tailHelp);
        w[ItemIndex(Item::Burrito)] += 11.*tailHelp;
        if(context.sustainedPlace>=5. && context.stalling<.45)
            w[ItemIndex(Item::Pizza)] += 9.*tailHelp;
    }
    if (context.coins>=10 || context.previous==Item::Pesos)
        w[ItemIndex(Item::Pesos)]=0.;
    const int prior = ItemIndex(context.previous);
    if (prior > 0 && prior < ItemCount) w[prior] *= 0.55;
    // Allocate a probability, not a constant weight: the other weights vary
    // with the pack. Last place must keep the highest chance even at small gaps.
    if (rank>=5 && context.stalling<.45) {
        constexpr double chance[4]={.03,.06,.10,.16};
        const double p=chance[rank-5]*(context.previous==Item::Buddha?.55:1.);
        double base=0.;
        for(double weight:w)base+=weight;
        w[ItemIndex(Item::Buddha)]=base*p/(1.-p);
    }
    return w;
}

void Race::Clear() {
    trafficEnabled=false;
    chorros=false;
    rockSlide={};
    traffic.clear();
    points_.clear();
    layout_.clear();
    events.clear();
    pickups.clear();
    shots.clear();
    cars = {};
    drivers_ = {};
    pending_ = {};
    humanMask_ = controlMask_ = 0;
    length = time = countdown = remainder_ = pillTimer_ = 0;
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
    const double d = lateral;
    return {p.x - std::sin(p.yaw) * d, p.y + std::cos(p.yaw) * d, p.z, p.yaw, p.pitch, p.width};
}
bool Race::Start(const std::array<Build, Drivers>& builds, std::uint32_t seed) {
    ready_ = false;
    if (!PrepareTrack()) return false;
    surfaces.Identify(points_[0].x,points_[0].y,points_[0].z);
    lapsToRun = std::clamp(lapsToRun, 1, Laps);
    time = remainder_ = pillTimer_ = 0;
    countdown = 3;
    finishCount_ = 0;
    done = false;
    events.clear();
    events.reserve(40);
    shots.clear();
    shots.reserve(24);
    traffic.clear();
    chorros=surfaces.IsChorros();
    rockSlide={};
    train={};
    if(trafficEnabled && surfaces.IsKalimari()) {
        std::uint32_t rng=Mix(seed^0x83472ba1u);
        train.enabled=true;
        train.lead=rail::Crossings[0][1]-TrainState::Speed*(8.05+Draw01(rng)*.95);
        for(double& seconds:train.eta)seconds=100.;
    } else if (trafficEnabled && chorros) {
        // Equal spacing and speed per stream leave the centre lane free.
        // This generator is independent of the AI and pickup random streams.
        std::uint32_t rng=Mix(seed ^ 0x7a4ce237u);
        rockSlide.progress=.76*length+(Draw01(rng)-.5)*11.;
        rockSlide.trigger=length+rockSlide.progress-106.-Draw01(rng)*13.;
        rockSlide.lane=4.39+.09*Draw01(rng);
        rockSlide.roll=Draw01(rng)*FullTurn;
        constexpr double lengths[]={.56,4.1,5.2,6.8}, widths[]={.56,1.9,2.,2.25};
        const int count=std::max(3,int(length/205.));
        for(int n=0;n<count;++n) {
            for(int flow:{-1,1}) {
                const int model=1+int(Mix(seed+unsigned(2*n+(flow+1)/2))%3);
                const double at=(n+(flow<0?.74:.34))*length/count;
                traffic.push_back({model,at,flow*4.60,flow<0?-10.8:13.2,lengths[model],widths[model]});
            }
        }
        for(double group:{.081,.251,.415,.603,.884}) {
            for(int n=0;n<3;++n)
                traffic.push_back({0,group*length+4.6*n,group<.4?-2.32:2.32,0.,.56,.56});
        }
        // Two fragments from the cliff. Both are hidden until their release.
        traffic.push_back({4,rockSlide.progress,rockSlide.lane,0.,4.90,4.42,1.});
        traffic.push_back({4,rockSlide.progress+1.4,.05,0.,4.83,4.64,1.});
    } else if (trafficEnabled && length>=240.) {
        // Four lanes, one speed per lane. Offset platoons leave passing
        // holes. Equal-speed vehicles cannot pile up, even on later laps.
        constexpr double lengths[]={.56,4.1,5.2,6.8}, widths[]={.56,1.9,2.,2.25};
        constexpr double speeds[]={18.,15.,13.,11.};
        const int count=std::max(4,4*int(length/320.));
        std::uint32_t roadSeed=Mix(seed ^ 0xc10214u);
        const int shift=int(roadSeed%4);
        for (int j=0;j<count;++j) {
            const int lane=(j+shift)%4;
            const int model=1+((j+int(seed%3))%3);
            const double at=(j+.68+.08*Draw01(roadSeed))*length/count;
            traffic.push_back({model,at,4.*lane-6.,speeds[lane],lengths[model],widths[model]});
            if (j%4==1) {
                const double sign=(j/4)%2?-1.:1.;
                for (int k=0;k<3;++k)
                    traffic.push_back({0,at+12.+k*3.5,sign*(.25*k-.25),0.,.56,.56});
            }
        }
    }
    pickups.clear();
    pickups.reserve(layout_.size());
    for (Pickup p : layout_) {
        p.distance *= length;
        p.lateral *= Interpolate(p.distance).width;
        pickups.push_back(p);
    }
    std::sort(pickups.begin(), pickups.end(),
        [](const Pickup& a, const Pickup& b) {
            if (a.distance != b.distance) return a.distance < b.distance;
            if (a.kind != b.kind) return a.kind < b.kind;
            return a.lateral < b.lateral;
        });
    cars = {};
    drivers_ = {};
    pending_ = {};
    humanMask_ = controlMask_ = 0;
    for (int i = 0; i < Drivers; ++i) {
        const int slot = (i + 3) % Drivers;
        Car& c = cars[i];
        c.build = builds[i];
        Build& b = c.build;
        c.springZ=b.glider?.17:0.;
        b.speed = Stat(b.speed);
        b.acceleration = Stat(b.acceleration);
        b.grip = Stat(b.grip);
        b.weight = Stat(b.weight);
        b.invincibility = Stat(b.invincibility);
        b.miniTurbo = Stat(b.miniTurbo);
        if (!(b.length > 0)) b.length = (b.bike ? 2.1 : 2.478) * ScaleFromV2;
        if (!(b.width > 0)) b.width = (b.bike ? 1.041 : 1.300) * ScaleFromV2;
        c.distance = -2.5 - slot * 2.1;
        c.lateral = (slot % 2 ? 1.0 : -1.0) *
            std::min(1.6, LaneLimit(c, Interpolate(c.distance).width) * 0.5);
        c.place = slot + 1;
        Driver& d = drivers_[i];
        PlaceOnGround(i);
        d.sustainedPlace = c.place;
        d.drawSeed = Mix(seed ^ (0x41ab9271u + i));
        d.brainSeed = Mix(seed ^ (0x2b2ade61u + i));
        d.aiSkill = .966 + Draw01(d.brainSeed) * .052;
        // Fixed launch plan from the driving seed. Vary timing without
        // consuming an inventory draw or looking at anyone else's inputs.
        d.aiGridPress = .65 + .81 * Draw01(d.brainSeed);
        // Spread the field across the racing surface. Keep a small lane
        // preference tied to the starting side to avoid crossing on launch.
        d.aiLane = (Draw01(d.brainSeed) * 2.0 - 1.0) * 0.46 + (c.lateral > 0 ? .16 : -.16);
    }
    ready_ = true;
    return true;
}
void Race::Emit(Cue cue, int i, Item item, int other) {
    const Car& c = cars[i];
    events.push_back({cue, i, item, c.distance, c.lateral, other});
}
void Race::Step(double dt, const Input& input) {
    std::array<Input,Drivers> frame{};
    frame[0] = input;
    Advance(dt, frame, 1u, autopilot ? 0u : 1u);
}
void Race::StepPlayers(double dt, const std::array<Input,Drivers>& inputs, unsigned humanMask) {
    const unsigned bits = humanMask & AllDrivers;
    // With no players left, finish under AI supervision rather than stalling.
    Advance(dt, inputs, bits ? bits : AllDrivers, bits);
}
void Race::Advance(double dt, const std::array<Input,Drivers>& inputs, unsigned humans, unsigned controls) {
    events.clear();
    if (!ready_ || done || !std::isfinite(dt) || dt < 0) return;
    humanMask_ = humans;
    for (int i=0; i<Drivers; ++i) {
        Input& p=pending_[i];
        if (Selected(controls ^ controlMask_, i)) {
            p = {};
            drivers_[i].aiDelay = 0;
        }
        if (!Selected(controls,i)) continue;
        const Input& in=inputs[i];
        p.shiftUp |= in.shiftUp;
        p.shiftDown |= in.shiftDown;
        p.recover |= in.recover;
        if (in.use) p.back = in.back;
        p.use |= in.use;
        p.steer = std::isfinite(in.steer) ? Bound(in.steer,-1,1) : 0;
        p.throttle = std::isfinite(in.throttle) ? Unit(in.throttle) : 0;
        p.brake = std::isfinite(in.brake) ? Unit(in.brake) : 0;
        p.drift = in.drift;
        p.assisted = in.assisted;
    }
    controlMask_ = controls;
    // Cap CPU catch-up after long stalls or pauses. Never step a kart directly
    // across a pickup, rail or opponent by using the render frame as delta.
    remainder_ += std::min(dt, 0.25);
    while (remainder_ + 1e-11 >= StepSeconds && !done) {
        remainder_ -= StepSeconds;
        if (countdown > 0) Countdown();
        else Tick();
        for (Input& in:pending_)
            in.shiftUp = in.shiftDown = in.use = in.recover = false;
    }
}
void Race::Countdown() {
    int first = -1;
    for (int i=0; i<Drivers; ++i) {
        Driver& d=drivers_[i];
        if (Selected(humanMask_,i) && first<0) first=i;
        if (!Selected(controlMask_,i)) continue;
        // A fresh pull in the final 0.40 s of "2" must be held through Go.
        // An early pull overheats the clutch, even if the trigger is pumped.
        if (pending_[i].throttle >= .50 && pending_[i].brake < .35) {
            if (!d.gridPress) d.gridPress=countdown;
            if (countdown > LaunchWindow + 1.e-9) d.pressedEarly=true;
        } else d.gridPress=0;
    }
    countdown -= StepSeconds;
    if (countdown > 1.e-9) return;
    countdown = 0;
    if (first>=0) Emit(Cue::Go,first);
    for (int i=0; i<Drivers; ++i) {
        Driver& d=drivers_[i];
        Car& c=cars[i];
        const double press = Selected(controlMask_,i) ? d.gridPress : d.aiGridPress;
        if (d.pressedEarly || press > LaunchWindow + 1.e-9) {
            c.stall = .78;
            Emit(Cue::StartStall,i);
        } else if (press > 1.0 + 1.e-9) {
            c.startBoost = c.boost = .91;
            d.boostPower=.12;
            Emit(Cue::StartBoost,i);
        }
    }
}

double Race::Limit(const Car& c, int gear) const {
    // The first three gear markers are common across builds. Only the top
    // speed varies with the engine and coin bonus. 5/10 and 0 coins = 180.
    const double top = gear == 4 ? 1.0 + (c.build.speed - 5) * 0.012 + c.coins * 0.005 : 1.0;
    return GearKmh[gear] / 3.6 * top;
}
double Race::SafeSpeed(const Car& c) const {
    // Lateral acceleration v² / r. Preview braking distance, not just the
    // current corner, so there is time to anticipate a gear recommendation.
    const double turnBudget = (22.5 + c.build.grip * 1.9) * (c.build.bike ? 1.08 : 1.0);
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
    d.aiDelay = 0.045 + Draw01(d.brainSeed) * 0.045;
    Input act{};
    const double laneWidth = LaneLimit(c, Interpolate(c.distance + 9).width);
    const double curve = Interpolate(c.distance + std::max(4.0, c.speed * 0.32)).curvature;
    double target = laneWidth * Bound(d.aiLane * .82 + curve * 9.0, -0.70, 0.70);
    // Choose one reachable incentive. A held item reduces pressure on boxes.
    double best = 0;
    for (const Pickup& p : pickups) {
        if (p.cooldown > 0 || (p.kind == PickupKind::Box && c.reserve != Item::None)
            || (p.kind == PickupKind::Coin && c.coins >= 10)) continue;
        const double ahead = Gap(p.distance, c.distance);
        if (ahead < 0.1 || ahead > 16 + c.speed * 0.72) continue;
        const double cost = std::abs(p.lateral - c.lateral);
        if (cost > ahead * 0.27 + 1.2) continue;
        const double priority = p.kind == PickupKind::Box ? (c.item==Item::None ? 12.0 : 7.5)
            : (p.kind == PickupKind::Pad ? 10.0 : 4.0);
        const double score = priority - cost * (std::abs(curve)>.018 ? 1.1 : .55) - ahead * .075;
        if (score > best) { target = p.lateral; best = score; }
    }
    // Line up behind a moving pack while there is room to collect a
    // wake. Choose a pass instead at close range or at high closing speed.
    double nearest=28.;
    if (best<8 && c.speed>19. && std::abs(curve)<.017) {
        for (const Car& other:cars) {
            if (&other==&c || other.finished || other.speed<.82*c.speed) continue;
            const double gap=Gap(other.distance,c.distance);
            if (gap<8.+std::max(0.,c.speed-other.speed)*.58 || gap>=nearest ||
                std::abs(other.lateral-c.lateral)>3.2) continue;
            target=other.lateral;
            nearest=gap;
        }
    }
    // Commit to the least disruptive passing side. Do not cut across another
    // driver's bumper for a pickup, or fight over the apex from alongside.
    for (int j = 0; j < Drivers; ++j) {
        if (i == j || cars[j].finished) continue;
        const double ahead = Gap(cars[j].distance, c.distance);
        const double closing = Bound(c.speed - cars[j].speed, 0, 12);
        if (ahead < -1.6 || ahead > 7.5 + closing * .48 || c.boostItem != Item::None) continue;
        const double spacing = .5*(c.build.width*MiniScale(c)+cars[j].build.width*MiniScale(cars[j]))+.82;
        const double gap = c.lateral - cars[j].lateral;
        double side = gap >= 0 ? 1 : -1;
        if (std::abs(gap) < .25 || std::abs(cars[j].lateral + side * spacing) > laneWidth)
            side = cars[j].lateral > 0 ? -1 : 1;
        const double miss = spacing-(target-cars[j].lateral)*side;
        if (miss > 0 && std::abs(gap) < spacing+1.3) {
            const double urgency = Unit((8.0 + .48 * closing - ahead) / 5.0);
            target += side * miss * urgency;
        }
    }
    // Test reachable paths against slower road traffic in time-to-contact
    // order. Runners on a bridge are never tested against the level below.
    double danger=1.4;
    for (const Traffic& t:traffic) {
        if (t.cooldown>0) continue;
        const double gap=Gap(t.distance,c.distance);
        if (gap<-.5*t.length-1. || gap>70.) continue;
        const double eta=std::max(0.,gap-.5*t.length)/std::max(8.,c.speed-t.speed);
        if (eta>danger) continue;
        const double path=Blend(c.lateral,target,Unit(eta*1.6));
        const double clearance=.5*t.width+Margin(c)+.78;
        if (std::abs(path-t.lateral)>clearance && std::abs(target-t.lateral)>clearance) continue;
        double side=c.lateral<t.lateral?-1.:1.;
        if (std::abs(c.lateral-t.lateral)<.3 || std::abs(t.lateral+side*clearance)>.82*laneWidth)
            side=t.lateral>0?-1.:1.;
        if ((target-t.lateral)*side<clearance) target=t.lateral+side*clearance;
        danger=eta;
        if (t.model && eta<.42 && std::abs(c.lateral-t.lateral)<clearance-.75)
            targetSpeed=std::min(targetSpeed,t.speed<0.?32.:t.speed+15.);
    }
    if (chorros && rockSlide.age>=0.) {
        const double ahead=Gap(rockSlide.progress,c.distance);
        if(ahead>=-12. && ahead<110.) {
            target=-4.6;
            if (ahead>0 && ahead<48. && c.lateral>-3.2)
                targetSpeed=std::min(targetSpeed,std::max(9.,ahead*.62));
        }
    }
    if(train.enabled)for(int k=0;k<2;++k) {
        const double ahead=Gap(rail::Crossings[k][0],c.distance);
        const double eta=ahead/std::max(c.speed,1.);
        if(ahead>0. && ahead<92. && train.Warn(k) && train.eta[k]<eta+.30 &&
                (train.Closed(k) || train.clearIn[k]>eta-.15))
            targetSpeed=std::min(targetSpeed,std::sqrt(47.*std::max(0.,ahead-7.)));
    }
    target = Bound(target, -0.82 * laneWidth, 0.82 * laneWidth);
    const double anticipation = c.speed * std::sin(c.slip) * 0.27;
    const double steering = (target - c.lateral - anticipation) / (2.6 + c.speed * 0.13);
    const double turn = Bound(curve * c.speed * c.speed * 0.014, -0.75, 0.75);
    act.steer = Bound(steering + turn, -1.0, 1.0);
    // Read the whole entry and exit, not isolated high-curvature samples.
    const double bend = (curve + Interpolate(c.distance + c.speed*.57).curvature +
        Interpolate(c.distance + c.speed*.80).curvature) / 3.0;
    const bool sliding = d.hopTime > 0 || c.drifting;
    const bool enter = std::abs(bend) > .013 && bend * act.steer > 0 && std::abs(act.steer) >= .21;
    const bool hold = d.driftAge < .72 || (bend*d.driftSide > .006 && curve*d.driftSide > .002);
    act.drift = c.speed > 15.0 && (sliding ? hold : enter && !d.driftLatch)
        && std::abs(c.lateral) < laneWidth * .90;
    if (sliding && act.drift && std::abs(act.steer) < .14)
        act.steer = d.driftSide * .14;
    const double desired = targetSpeed * d.aiSkill * (act.drift ? 1.08 : 1.0);
    act.throttle = Unit((desired - c.speed + 1.7) / 2.2);
    if (c.boost > 0 && std::abs(curve) < 0.015) act.throttle = 1;
    else act.brake = Unit((c.speed - desired - 1.5) / 5.0);
    const bool urgent=c.item==Item::Buddha && c.face.left<=.45;
    const bool ready=c.roulette<=0 || (c.item==Item::Buddha && c.rouletteSlot==1);
    if (c.item != Item::None && (d.aiUseDelay <= 0 || urgent) && ready) {
        const int j = Ahead(i);
        const bool aligned = j >= 0 && std::abs(cars[j].lateral - c.lateral) < 3.0;
        const bool near = std::any_of(cars.begin(), cars.end(), [&](const Car& other) {
            return &other != &c && !other.finished && std::abs(Gap(other.distance,c.distance)) < 4.2
                && std::abs(other.lateral - c.lateral) < 3.0;
        });
        act.back = (c.item == Item::Pina || c.item == Item::Gorra) &&
            (!aligned || cars[j].distance - c.distance > 39);
        act.use = c.item == Item::Escoba ? near :
            (c.item == Item::Varita ? j<0 || (aligned && cars[j].distance - c.distance < 55.0) : true);
        if (act.use) d.aiUseDelay = .45 + Draw01(d.brainSeed) * .75;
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
    Decay(d.scrape); Decay(d.shoveGuard);
    if (d.scrape<=0.) d.wallLoad=std::max(0.,d.wallLoad-StepSeconds*1.8);
    d.spam = std::max(0.0, d.spam - 2.0 * StepSeconds);
    Decay(d.warnDelay);
    Decay(d.pickupDelay);
    Decay(d.useDelay);
    Decay(c.shield);
    Decay(c.boost);
    if (c.boost <= 0) { d.boostPower = 0; c.boostItem = Item::None; }
    const bool blocked = c.stun > 0 || c.stall > 0;
    c.stick = blocked ? 0 : input.steer;
    if (!input.drift) d.driftLatch = false;
    const double gas = blocked ? 0 : input.throttle;
    const double brake = blocked ? 0 : input.brake;
    const bool human = Selected(controlMask_, i);
    const bool automatic = !human || autoShift || input.assisted;
    // Holding the brake from rest selects reverse on the human kart only.
    // Keep the speed magnitude non-negative for the RPM/audio/HUD interfaces.
    // Count real button edges even if a request would be rejected at a stop
    // or ignored while shifting. Normal downshifts in sequence remain possible.
    const bool pressed = !blocked && human && c.mini<=0 && (input.shiftUp || input.shiftDown);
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
        c.boostItem = Item::None;
        c.hop = c.driftBlend = d.hopTime = d.driftAge = 0;
        c.drifting = false;
        d.reclaimAfter = std::max(d.reclaimAfter, c.distance + 2.5);
        Emit(Cue::Shift, i);
    }
    if (c.reverse) {
        const double force = wantsReverse ? brake * 5.6 : -(8.0 + gas * 10.0);
        c.speed = Bound(c.speed + force * StepSeconds, 0.0, 6.0);
        c.rpm = c.speed / 6.0;
        c.steer = Blend(c.steer, blocked ? 0 : input.steer, StepSeconds * 8.0);
        c.lean = Blend(c.lean, 0, StepSeconds * 9.0);
        d.stalling = Unit(d.stalling + StepSeconds * 0.70);
        Travel(i,true,0.);
        if (c.speed <= 0 && !wantsReverse) {
            c.reverse = false;
            Emit(Cue::Shift, i);
        }
        return;
    }
    if (input.use && !blocked && !c.falling) Use(i, input.back);
    if (c.buddha>0.) { GuideBuddha(i); return; }
    const Point road = Interpolate(c.distance);
    const double verge=Unit(1.-d.terrainGrip);
    double steeringRate = c.build.bike ? 10.45 : 8.05;
    steeringRate *= (1.0 - 0.035 * (c.build.weight - 5));
    // Steering returns a little faster when correcting a slide.
    if (c.stick*c.steer<0.) steeringRate*=1.12;
    c.steer = Blend(c.steer, c.stick, steeringRate * StepSeconds);
    const bool canDrift = !blocked && input.drift && c.speed > 10.0 && brake < 0.85;
    // One hop per button press. The side is selected by the thumbstick, but
    // the slide only begins on landing. A tap still completes the arc.
    if (canDrift && c.grounded && !d.driftLatch && !c.drifting && d.hopTime <= 0 &&
        std::abs(c.stick) >= .20 && d.driftDelay <= 0) {
        d.driftSide = c.stick < 0 ? -1 : 1;
        d.driftLatch = true;
        d.hopTime = HopDuration;
        d.driftDelay = .54;
        c.driftCharge = d.driftAge = d.neutralTime = d.reverseSteerTime = 0;
    }
    if (d.hopTime > 0) {
        Decay(d.hopTime);
        const double t = 1.0 - d.hopTime / HopDuration;
        c.hop = .14 * 4 * t * (1-t);
        if (d.hopTime <= 0 && canDrift && d.driftLatch) {
            c.drifting = true;
            Emit(Cue::Drift, i);
        }
    }
    // Brief recentering and countersteer open the radius. Holding neutral or
    // crossing to the opposite lock for too long recovers normal traction.
    if (c.drifting) {
        d.driftAge += StepSeconds;
        d.neutralTime = std::abs(c.stick) < .115 ? d.neutralTime + StepSeconds : 0;
        d.reverseSteerTime = c.stick*d.driftSide < -.36 ? d.reverseSteerTime + StepSeconds : 0;
    }
    if (c.drifting && (!canDrift || d.neutralTime >= .25 || d.reverseSteerTime >= .46)) {
        const int level = static_cast<int>(c.driftCharge);
        if (!blocked && !input.drift && brake < .85 && c.speed > 10 && level >= 1) {
            const double scale = 0.8 + 0.04 * c.build.miniTurbo;
            Boost(i, (0.32 + level * 0.39) * scale, 0.075 + level * 0.035 * scale, Item::None);
        }
        c.drifting = false;
        c.driftCharge = d.driftAge = 0;
    }
    const double landing = d.hopTime > 0 && d.driftLatch && canDrift ? Unit(1.0 - d.hopTime/.19) : 0;
    c.driftBlend = Blend(c.driftBlend, c.drifting ? 1.0 : landing, StepSeconds*(c.drifting ? 9.0 : 11.0));
    if (c.driftBlend < .001) c.driftBlend = 0;
    if (c.drifting && d.scrape<=0.) {
        const double load = d.neutralTime > 0 ? 0 : Unit(.46 + std::abs(c.steer) * .79 + std::abs(road.curvature) * 7.0);
        const double chargeRate = load * Unit(c.speed / 19.0) * (1.0 - verge) * c.gripBlend *
            (1.13 + 0.045 * c.build.miniTurbo);
        c.driftCharge = std::min(3.0, c.driftCharge + chargeRate * StepSeconds);
    }

    const int current = c.gear;
    const double cap = Limit(c, current);
    const double ideal = human && gas>.55 && brake<.1 ? Limit(c,4) : targetSpeed * (c.drifting ? 1.09 : 1.0);
    // Dead band between third and fourth: hold a gear through short bends.
    // Require a sustained slowdown, not just a tight bend in the look-ahead.
    if (c.speed>=.83*cap && !blocked) d.recovering=false;
    const bool down = !d.recovering && current > 1 && (c.speed < Limit(c, current - 1) * (current==4 ? .825 : .76) ||
        (ideal < Limit(c, current - 1) * 0.88 && c.speed < Limit(c, current - 1) * 0.84));
    const bool up = c.mini<=0 && current < 4 && c.speed >= cap * (current == 3 ? 0.955 : 0.925)
        && ideal > cap * (current == 3 ? 1.05 : 1.02);
    if (down) d.shiftTrend = std::min(d.shiftTrend,0.0) - StepSeconds;
    else if (up) d.shiftTrend = std::max(d.shiftTrend,0.0) + StepSeconds;
    else d.shiftTrend = 0;
    c.recommended = current;
    if (down && (current != 4 || c.speed < 20.0 || (d.shiftTrend <= -0.32 && d.gearHold <= 0)))
        c.recommended = current - 1;
    if (up && (current != 3 || (d.shiftTrend >= 0.18 && d.gearHold <= 0)))
        c.recommended = current + 1;
    if (blocked) c.recommended=current;
    int request = automatic ? c.recommended : current;
    if (c.mini<=0 && input.shiftUp != input.shiftDown) request = current + (input.shiftUp ? 1 : -1);
    const bool engineRequest = human && input.shiftDown && current==4 && request==3;
    if (!blocked && c.penalty <= 0 && request != current && (d.shiftDelay <= 0 || engineRequest)) {
        const bool invalid = request < 1 || request > 4 ||
            (request < current && !engineRequest && c.speed > 1.17 * Limit(c, request)) ||
            (request > current && c.speed < (d.recovering?.83:.54) * cap);
        if (invalid) {
            if (d.warnDelay <= 0) {
                Emit(Cue::Error, i);
                d.warnDelay = 0.85;
            }
        } else {
            d.recovering=false;
            c.gear = c.recommended = request;
            d.shiftTrend = 0;
            d.gearHold = current + request == 7 ? 1.25 : 0;
            d.shiftDelay = 0.21;
            d.speedCapDelay = 0;
            c.engineBrake=0;
            if (engineRequest && c.speed > Limit(c,3)*.96) {
                c.engineBrake=.68;
                d.warnDelay=1.35;
                Emit(Cue::EngineBrake, i);
            } else Emit(Cue::Shift, i);
        }
    }
    const double baseLimit = Limit(c, c.gear);
    const bool limiter = c.gear < 4 && c.speed >= baseLimit * 0.985 && gas > 0.55;
    const bool labour = c.gear > 1 && c.speed < Limit(c, c.gear - 1) * 0.63 && gas > 0.55;
    if (limiter || labour) d.speedCapDelay += StepSeconds;
    else d.speedCapDelay = 0;
    if (!automatic && c.mini<=0 && d.speedCapDelay > 0.38 && d.warnDelay <= 0 && c.boost <= 0) {
        Emit(Cue::Error, i);
        d.warnDelay = 2.4;
    }
    c.rpm = Unit(c.speed / baseLimit);
    const double acceleration = GearAccel[c.gear] * (0.78 + 0.044 * c.build.acceleration)
        * (1.0 - 0.018 * (c.build.weight - 5.0)) * (c.build.bike ? 1.035 : 1.0);
    const double engine = acceleration * (1.0 - 0.26 * c.rpm * c.rpm)
        * (d.shiftDelay > 0.135 ? 0.32 : 1.0) * (labour ? 0.62 : 1.0);
    const double loss = (1 - gas) * (1.9 + c.speed * 0.046) + brake * 24.0 + d.terrainDrag * Unit(c.speed/41.67);
    const bool pushing=c.mini<=0 && c.boost>0 && c.engineBrake<=0;
    // Drag grows with v^2. In a full wake a 13% drag reduction raises
    // terminal speed by 1/sqrt(.87), without extending the first three gears.
    const double freeCap = baseLimit * (c.gear==4 ? d.pace/std::sqrt(1.-.13*c.draft) : 1.);
    const double boostCap = pushing ? std::max(freeCap, Limit(c, 4) * (1.0 + d.boostPower)) : freeCap;
    const double thrust = c.penalty > 0 ? 0.18 * gas * engine - 5.0 :
        gas * (engine*d.pace + .00055*c.speed*c.speed*c.draft) + (pushing ? 17.0 + d.boostPower * 36 : 0);
    const double downhill = -3.8 * std::sin(c.bodyPitch)*c.gripBlend;
    if (c.stall > 0) c.speed=0;
    else if (!c.grounded) c.speed=std::max(0.,c.speed*(1.-.018*StepSeconds));
    else if (c.speed > boostCap) c.speed = std::max(boostCap, c.speed - ((c.engineBrake>0?21.5:10.0) + loss) * StepSeconds);
    else c.speed = Bound(c.speed + (thrust + downhill - loss) * StepSeconds, 0.0, boostCap);

    // Sliding friction acts on the tangential speed, including boosts.
    // Preserve low-speed steering authority when backing out of a jam.
    if (d.scrape>0. && c.speed>5. && c.grounded) {
        const double friction=(.58+1.50*d.wallLoad)*Unit(d.scrape/.055);
        c.speed-=StepSeconds*(c.speed-5.)*friction;
    }
    Travel(i,human,gas);

    // Better places count straight away. A worse position must be sustained.
    d.sustainedPlace = std::min<double>(c.place,
        Blend(d.sustainedPlace, c.place, StepSeconds / 6.0));
    const bool hangingBack = time > 2.5 && !blocked && c.invincible <= 0 && c.speed < 8.0 &&
        (gas < 0.28 || brake > 0.7);
    d.stalling = Unit(d.stalling + StepSeconds * (hangingBack ? 0.70 : -0.075));
}
Pose Race::CarPose(int i) const {
    if (!ValidDriver(i) || length<=0.) return {};
    const Car& c=cars[i];
    Pose p=Sample(c.distance,c.lateral);
    const double error=drivers_[i].residual;
    p.x+=error*std::cos(p.yaw);
    p.y+=error*std::sin(p.yaw);
    p.z=c.bodyZ;
    p.pitch=c.bodyPitch;
    p.yaw=Angle(p.yaw+c.yaw);
    return p;
}
void Race::PlaceOnGround(int i) {
    Car& c=cars[i];
    Driver& d=drivers_[i];
    const Pose p=Sample(c.distance,c.lateral);
    const auto h=surfaces.Query(p.x,p.y,p.z,Wrap(c.distance),c.lateral,p.z,p.halfWidth);
    c.heading=p.yaw;
    c.grounded=h.solid;
    c.bodyZ=c.groundZ=h.solid?h.z:p.z;
    c.bodyPitch=p.pitch;
    c.verticalSpeed=h.solid?c.speed*std::sin(p.pitch):0.;
    c.gripBlend=h.solid?1.:0.;
    c.compression=c.airTime=0.;
    c.surfaceKind=h.kind;
    c.wetness=wetOverride<0?surfaces.WaterFilm(Wrap(c.distance)/length):Unit(wetOverride);
    d.terrainGrip=h.grip;
    d.terrainDrag=h.drag;
    d.residual=d.turnRate=d.bodySlip=d.timeOutside=d.stuck=d.rampTime=d.rebound=d.runUp=0.;
    d.branchInput=0.;
    d.missed=c.falling=false;
    d.scrape=d.wallLoad=d.shoveGuard=d.unverifiedTravel=0.;
    d.airborneStart=c.distance;
    d.station=c.distance; d.lane=c.lateral;
    d.safeDistance=c.distance;
}
void Race::Travel(int i, bool player, double gas) {
    Car& c=cars[i];
    Driver& d=drivers_[i];
    const Point road=Interpolate(c.distance);
    const double dt=StepSeconds;
    const double glide=c.build.glider?Unit(c.speed/24.):0.;
    // Filter the water film in simulation time so peers agree even on low
    // graphics settings. Tyres carry moisture into tunnels and across jumps.
    if (c.grounded) {
        const double film=wetOverride<0?surfaces.WaterFilm(road.s/length):Unit(wetOverride);
        c.wetness=Blend(c.wetness,film,dt*(film>c.wetness?3.4:1.8));
    }
    const double speedLoad=Unit((c.speed-9.)/33.);
    const double slick=c.wetness*speedLoad*speedLoad*(3.-2.*speedLoad)
        *c.gripBlend*(1.-.32*c.driftBlend)*(1.-.28*glide);
    const double grip=(.85+.03*c.build.grip)*d.terrainGrip;
    // Missing a bend or being pushed cannot select a shortcut. Keep a
    // short history because a deliberate entry may already be countersteering.
    d.branchInput=std::copysign(std::max(0.,std::abs(d.branchInput)-dt),d.branchInput);
    const int fork=surfaces.Fork(road.s);
    if (player && c.stick*fork>.055 && c.impact<=0. && !c.reverse)
        d.branchInput=1.08*fork;
    const double direction=c.reverse?-1.:1.;
    const double signedSpeed=direction*c.speed;
    const double steer=c.steer*Unit(c.speed/3.);
    const double slide=c.driftBlend*d.driftSide;
    // Front wheel authority at low speed, lateral load budget at high speed.
    // The accelerator has its own limit. No scripted braking at an apex.
    const double authority=std::min(1.82,c.speed*.155);
    const double lock=std::min(authority,(66.+c.build.grip*3.)/std::max(7.,c.speed));
    const double response=(c.build.bike?1.09:1.)*(1.-.021*(c.build.weight-5.));
    double request=direction*lock*response*grip*(steer*(.60+.40*std::abs(steer)+.08*c.driftBlend)+slide*.065);
    if (!player) {
        // AI drives by heading error and curvature feed-forward. A human with
        // neutral stick keeps the world bearing even as the road curves away.
        const Point look=Interpolate(c.distance+std::max(1.,c.speed*.085));
        const double bearing=road.yaw+Bound(c.stick*.31-road.curvature*c.speed*c.speed*.003,-.34,.34);
        request=Bound(look.curvature*c.speed+Angle(bearing-c.heading)*9.,-2.85,2.85);
    }
    const double rate=(player?13.:24.)*(1.-.33*c.driftBlend)*(1.-.51*glide);
    // A slightly wider arc and a longer decay when the stick is released.
    // Countersteering recovers grip sooner. No downforce or top-speed changes.
    const bool correcting=request*d.turnRate<0.;
    const double responseLoss=correcting?.024:.055;
    d.turnRate=Blend(d.turnRate,request*(1.-.004*slick),
                     Unit(dt*rate*(1.-responseLoss*slick)));
    const double delta=d.turnRate*dt*c.gripBlend;
    const double mid=c.heading+.5*delta;
    const double x=road.x-std::sin(road.yaw)*c.lateral+std::cos(road.yaw)*d.residual
        +dt*(signedSpeed*std::cos(mid)-std::sin(road.yaw)*d.bumper);
    const double y=road.y+std::cos(road.yaw)*c.lateral+std::sin(road.yaw)*d.residual
        +dt*(signedSpeed*std::sin(mid)+std::cos(road.yaw)*d.bumper);
    c.heading=Angle(c.heading+delta);
    d.bumper*=1.-dt*(c.grounded?7.6*(1.-.028*slick):2.4);
    // Local inverse road coordinates. Keep the longitudinal residual so the
    // projection cannot pull the vehicle along a bend or onto another deck.
    const double start=c.distance, step=dt*(c.speed+std::abs(d.bumper));
    Point p=road;
    for(int pass=0;pass<3;++pass) {
        const double along=(x-p.x)*std::cos(p.yaw)+(y-p.y)*std::sin(p.yaw);
        if (std::abs(along)<.00001) break;
        const double scale=Bound(std::cos(p.pitch)-p.curvature*c.lateral,.42,1.8);
        c.distance=Bound(c.distance+along/scale,start-step*2.5,start+step*2.5);
        p=Interpolate(c.distance);
    }
    if (c.distance< -55.) {
        c.distance=-55.; c.speed=c.rpm=0.; p=Interpolate(c.distance); d.residual=0.;
    } else d.residual=(x-p.x)*std::cos(p.yaw)+(y-p.y)*std::sin(p.yaw);
    c.lateral=(y-p.y)*std::cos(p.yaw)-(x-p.x)*std::sin(p.yaw);
    c.slip=Angle(c.heading-p.yaw);
    const double nose=steer*(.11+.22*glide)+slide*(.34+.12*steer*d.driftSide+.09*glide+.22*std::min(0.,steer*d.driftSide));
    const double tyreSlip=Bound(.024*slick*d.turnRate,-.037,.037);
    d.bodySlip=Blend(d.bodySlip,nose+tyreSlip,dt*12.);
    c.yaw=Angle(c.slip+d.bodySlip);
    c.lean=Blend(c.lean,(steer*.29+slide*.25)*(c.build.bike?1.03:-.16),dt*7.6);
    Contain(i);
    Support(i,gas);
}
void Race::Contain(int i) {
    Car& c=cars[i];
    Driver& d=drivers_[i];
    const Pose p=Sample(c.distance,c.lateral);
    const double side=c.lateral>=0?1.:-1.;
    if (c.falling) return;
    const bool enter=d.branchInput*side>0. && c.impact<=0.;
    const double station=Wrap(c.distance);
    double width=surfaces.Obstacle(station,int(side),p.halfWidth,c.lateral,c.bodyZ-p.z,enter);
    // Absorb the shove at the lip for a brief reaction window.
    if (surfaces.Cliff(station,int(side)) && (d.shoveGuard>0. || c.stun>0.) &&
        std::abs(c.lateral)<p.halfWidth+.25) width=p.halfWidth;
    if (width<=0.) return;
    const double edge=LaneLimit(c,width);
    if (std::abs(c.lateral)<=edge) return;
    c.lateral=side*edge;
    const double normal=side*std::sin(c.slip)*(c.reverse?-1.:1.);
    const double approach=c.speed*normal+side*d.bumper;
    if (approach>3. && d.railDelay<=0 && !c.finished) {
        d.railDelay=.55;
        c.contactSide=side;
        c.impact=.40;
        Emit(Cue::Contact,i);
    }
    if (normal>0. && approach>0.) {
        // Resolve normal and tangential velocity separately. Friction removes
        // energy instead of redirecting a head-on strike along the course.
        const double tangent=std::cos(c.slip);
        const double normalSpeed=c.speed*normal;
        const bool fresh=d.scrape<=0.;
        const double drag=Bound(.34*normal+(fresh?.065*Unit(normalSpeed/3.):0.),0.,.46);
        c.speed*=std::abs(tangent)*(1.-drag*Unit(c.speed/7.));
        d.wallLoad=Unit(d.wallLoad+StepSeconds*2.5+(fresh?.16:0.));
        d.scrape=.18;
        // Only a small fraction of the normal motion rebounds. The separate
        // bumper impulse decays on the tyre contact patch and never powers
        // forward acceleration, including when the kart strikes nearly square.
        const double rebound=std::min(5.4,.13*approach);
        d.bumper=-side*rebound;
        const double before=c.slip;
        c.slip=tangent>=0.?0.:.5*FullTurn;
        d.bodySlip=Bound(d.bodySlip+Angle(before-c.slip),-1.2,1.2);
        if (side*d.turnRate*(c.reverse?-1.:1.)>0.) d.turnRate*=.38;
        c.heading=Angle(p.yaw+c.slip);
        c.yaw=Angle(c.slip+d.bodySlip);
        if (normalSpeed>6.) c.driftCharge=0.;
    } else if (d.bumper*side>0.) d.bumper=0.;
}
void Race::Support(int i,double gas) {
    Car& c=cars[i]; Driver& d=drivers_[i];
    const double dt=StepSeconds;
    const Pose p=Sample(c.distance,c.lateral);
    const Pose body=CarPose(i);
    const auto h=surfaces.Query(body.x,body.y,c.bodyZ,Wrap(c.distance),c.lateral,p.z,p.halfWidth);
    const double prior=c.groundZ;
    const double along=std::cos(c.slip);
    // Sample both axles in world space. Exclude the far bank of a gap
    // and other decks even if a front tyre is already over one.
    double fore[2]={0.,0.}, sideHeight[2]={0.,0.};
    const double halfBase=.37*c.build.length*MiniScale(c), halfAxle=.38*c.build.width*MiniScale(c);
    const double fx=std::cos(body.yaw), fy=std::sin(body.yaw);
    const double inLane=std::cos(c.yaw), across=std::sin(c.yaw);
    if (h.solid && !c.build.glider) {
        for(int a=0;a<2;++a) for(int b=0;b<2;++b) {
            const double forward=a?halfBase:-halfBase, right=b?halfAxle:-halfAxle;
            const double ds=forward*inLane-right*across;
            const double lateral=c.lateral+forward*across+right*inLane;
            const Point axle=Interpolate(c.distance+ds);
            const auto wheel=surfaces.Query(body.x+forward*fx-right*fy,body.y+forward*fy+right*fx,
                c.bodyZ,axle.s,lateral,axle.z,axle.width);
            const double difference=wheel.z-h.z;
            const double dz=wheel.solid && std::abs(difference)<.45 ? difference : 0.;
            fore[a]+=.5*dz; sideHeight[b]+=.5*dz;
        }
        const double bank=std::atan2(sideHeight[0]-sideHeight[1],2.*halfAxle);
        c.springRoll=Blend(c.springRoll,c.grounded?Bound(bank,-.21,.21):0.,dt*15.);
    }
    const double axlePitch=std::atan2(fore[1]-fore[0],2.*halfBase);
    const double slope=h.custom?h.gx*std::cos(c.heading)+h.gy*std::sin(c.heading):std::tan(p.pitch)*along;
    const double floorSpeed=Bound(slope*c.speed*(c.reverse?-1.:1.),-18.,13.);
    const bool wasDown=c.grounded;
    const double gravity=34.;
    // A falling kart can cross the projected route while still *under* it.
    // Lock the fall until recovery, and refuse a landing that skips a bend
    // by stretching route coordinates much faster than the flight distance.
    if (wasDown) {
        d.airborneStart=d.previousDistance;
        d.unverifiedTravel=0.;
    }
    d.unverifiedTravel+=dt*(c.speed+std::abs(d.bumper));
    const bool exposed=!h.solid && surfaces.Cliff(Wrap(c.distance),c.lateral>0.?1:-1) &&
        std::abs(c.lateral)>p.halfWidth;
    // A rising road can cross the trajectory without ever losing the deck.
    // A real cut requires leaving it, unlike a jump above continuous asphalt.
    const bool skipped=!h.solid && c.distance-d.airborneStart>3.+1.38*d.unverifiedTravel;
    const bool below=h.solid && c.bodyZ<prior-.55 && c.bodyZ<h.z-.55 && c.verticalSpeed<=0.;
    if (exposed || (!wasDown && d.runUp<=0. && (skipped || below))) c.falling=true;
    if (!c.falling && h.solid) c.groundZ=h.z;
    // Jump pads are one-way lips, not an upward force on the entire ramp.
    // Partition the existing speed once, preserving the horizontal component.
    if (wasDown && d.rampTime>0. && (!h.solid || h.z<prior-.35) && c.speed>8. && !c.reverse) {
        const double lift=Bound(c.speed*.061,0.,3.1);
        c.verticalSpeed=lift;
        c.speed=std::sqrt(std::max(0.,c.speed*c.speed-lift*lift));
    }
    d.runUp=(h.ramp || (h.custom && h.kind==3))?2.:std::max(0.,d.runUp-dt);
    d.rampTime=h.ramp && wasDown?.065:std::max(0.,d.rampTime-dt);
    // Continuous free flight. A platform approached below its lip cannot
    // teleport the kart upward. Dampen the contact over four substeps.
    if (!wasDown && h.solid && (h.custom || d.runUp>0.) &&
        c.bodyZ<h.z-.42 && c.verticalSpeed<=0.) d.missed=true;
    if (d.missed) c.falling=true;
    const bool support=h.solid && !c.falling && (!wasDown || h.z>=prior-.32);
    const double stiffness=1850./(1.+.035*(c.build.weight-5.));
    const double damping=1.72*std::sqrt(stiffness);
    const double step=.25*dt;
    c.grounded=false;
    for (int k=1;k<=4;++k) {
        const double z=wasDown?Blend(prior,c.groundZ,.25*k):c.groundZ;
        const double compression=z-c.bodyZ;
        double normal=0.;
        if (support && compression>=-.026 && c.verticalSpeed-floorSpeed<1.15) {
            normal=std::max(0.,gravity+stiffness*compression+damping*(floorSpeed-c.verticalSpeed));
            c.grounded=c.grounded || normal>.1;
            if (!wasDown && normal>0.) d.rebound=std::max(d.rebound,Unit((floorSpeed-c.verticalSpeed)/11.));
        }
        c.verticalSpeed+=(normal-gravity)*step;
        c.bodyZ+=c.verticalSpeed*step;
        if (support && c.bodyZ<z-.12) {
            c.bodyZ=z-.12;
            c.verticalSpeed=std::max(c.verticalSpeed,floorSpeed-1.2);
            c.grounded=true;
        }
    }
    c.surfaceKind=c.grounded?h.kind:0;
    d.terrainDrag=c.grounded?h.drag:0.;
    d.terrainGrip=c.grounded?h.grip:1.;
    c.airTime=c.grounded?0.:c.airTime+dt;
    c.gripBlend=c.grounded?std::min(1.,c.gripBlend+dt*6.5):0.;
    c.compression=d.rebound;
    d.rebound=std::max(0.,d.rebound-4.6*dt);
    const double targetPitch=c.grounded?Blend(std::atan(slope),axlePitch,c.build.glider?0.:.55):std::atan2(c.verticalSpeed,std::max(12.,c.speed))*.62;
    c.bodyPitch=Blend(c.bodyPitch,Bound(targetPitch,-.48,.48),dt*(c.grounded?17.:6.3));
    // Keep the run-up available even if a pilot stalls just before a gap.
    if (c.grounded && !h.ramp && !h.custom && std::abs(c.lateral)<p.halfWidth*.77 &&
        std::abs(c.slip)<.8 && c.speed>4. && !c.reverse) d.safeDistance=c.distance;
    const bool outside=d.missed || (c.falling && c.airTime>.33) || c.bodyZ<p.z-13. || (!h.solid && c.bodyZ<c.groundZ-5.) || c.airTime>1.45 ||
        std::abs(d.residual)>42. || std::abs(c.lateral)>p.halfWidth+43.;
    d.timeOutside=outside?d.timeOutside+dt:0.;
    d.stuck=(gas>.48 && !c.reverse && !c.stall && !c.stun && c.speed<.72 && !c.boost)?
        d.stuck+dt:0.;
    if (d.timeOutside>.30 || d.stuck>1.26 || c.airTime>1.85 || std::abs(c.lateral)>p.halfWidth+44.) {
        // Forced recovery must also work when hit on the way down.
        c.stun=0.;
        ResetCar(i);
    }
}


// Follow a smoothed apex line independently of steering, braking, recover
// and graphics settings. The last fraction brings the kart back to the
// middle of the road with enough room to steer out of a bend.
void Race::GuideBuddha(int i) {
    Car& c=cars[i];
    Driver& d=drivers_[i];
    const double dt=StepSeconds;
    c.gear=c.recommended=4;
    c.boost=c.buddha;
    c.rpm=1.;
    c.speed=240./3.6;
    c.distance+=dt*c.speed;
    const Point lane=Interpolate(c.distance);
    const double bend=lane.curvature*.4+Interpolate(c.distance+7.).curvature*.4+
                      Interpolate(c.distance+15.).curvature*.2;
    const double apex=Bound(bend*36.,-1.,1.)*std::min(1.25,.24*lane.width)*Unit((c.buddha-.22)/.4);
    c.lateral=Blend(c.lateral,apex,dt*10.);
    const Pose p=Sample(c.distance,c.lateral);
    const auto h=surfaces.Query(p.x,p.y,p.z,lane.s,c.lateral,p.z,p.halfWidth);
    c.heading=p.yaw;
    c.bodyPitch=p.pitch;
    c.grounded=false;
    c.surfaceKind=h.kind;
    c.airTime=c.verticalSpeed=0.;
    c.groundZ=h.solid?h.z:p.z;
    c.bodyZ=std::max(c.groundZ,Blend(c.bodyZ,c.groundZ,dt*22.));
    if (h.solid && !h.custom && !h.ramp) d.safeDistance=c.distance;
    d.sustainedPlace=std::min(d.sustainedPlace,double(c.place));
}

// Materialise in the nearest clear lane. If a pack blankets the whole road,
// try a second row behind it rather than teleporting through a finish line.
// Slot order gives simultaneous transformations deterministic reservations.
void Race::LandBuddha(int i) {
    Car& c=cars[i];
    const double stride=c.build.width+.23;
    const double lengthHalf=.5*c.build.length;
    const double widthHalf=.5*c.build.width;
    for(int row=0;row<3;++row) {
        const double s=c.distance-row*(c.build.length+.64);
        if (std::floor(s/length)<std::floor(c.distance/length)) break;
        const Point lane=Interpolate(s);
        const double edge=LaneLimit(c,lane.width);
        for(int k=0;k<=2*Drivers;++k) {
            const double y=k?(k%2?-1.:1.)*((k+1)/2)*stride:c.lateral;
            if(std::abs(y)>edge) break;
            const auto blocked=[&](const Car& other) {
                if (&other==&c || other.finished || other.buddha>0.) return false;
                const double extent=.5*MiniScale(other)*std::hypot(other.build.width,other.build.length);
                return std::abs(Gap(other.distance,s))<lengthHalf+extent+.46 &&
                       std::abs(other.lateral-y)<widthHalf+Margin(other)+.07;
            };
            if(std::any_of(cars.begin(),cars.end(),blocked)) continue;
            if(std::any_of(traffic.begin(),traffic.end(),[&](const Traffic& t) {
                return !t.cooldown && std::abs(Gap(t.distance,s))<lengthHalf+.5*t.length+1. &&
                       std::abs(t.lateral-y)<widthHalf+.5*t.width+.24;
            })) continue;
            const Pose p=Sample(s,y);
            if(!surfaces.Query(p.x,p.y,p.z,lane.s,y,p.z,lane.width).solid) continue;
            c.lateral=y;
            c.distance=s;
            PlaceOnGround(i);
            return;
        }
    }
    PlaceOnGround(i);
}

void Race::SweepBuddha(int source,int victim) {
    auto& from=cars[source];
    auto& to=cars[victim];
    if (std::abs(Gap(to.distance,from.distance))>3.25) return;
    auto& swept=drivers_[source].swept;
    if (Selected(swept,victim)) return;
    const auto a=CarPose(source), b=CarPose(victim);
    if (std::hypot(a.x-b.x,a.y-b.y)>1.12+.40*to.build.length*MiniScale(to) ||
        std::abs(a.z-b.z-to.hop)>1.35) return;
    if (!Hit(victim,source,Item::Buddha,.79)) return;
    swept|=1u<<victim;
    const double side=to.lateral<from.lateral?-1.:1.;
    to.contactSide=-side;
    drivers_[victim].bumper=side*4.2;
    Emit(Cue::Contact,victim,Item::Buddha,source);
}

void Race::Contacts() {
    // Project both oriented footprints into the same road frame. Nearby s
    // values on the inside of a hairpin need more clearance than on a straight.
    // Resolve the shortest penetration first. A pinned kart transfers its
    // unused correction to the other one. Repeat only when a pair moved.
    double beforeS[Drivers],beforeY[Drivers];
    for(int i=0;i<Drivers;++i){beforeS[i]=cars[i].distance;beforeY[i]=cars[i].lateral;}
    const bool gates=train.Closed(0)||train.Closed(1);
    if(gates)TrainContacts();
    for (int pass=0; pass<(gates?20:9); ++pass) {
        bool moved=false;
        for (int i=0; i<Drivers; ++i) for (int j=i+1; j<Drivers; ++j) {
            Car& a=cars[i];
            Car& b=cars[j];
            if (a.finished || b.finished || a.falling || b.falling) continue;
            if (a.buddha>0. || b.buddha>0.) {
                drivers_[i].touching[j]=false;
                if (pass==0 && !(a.buddha>0. && b.buddha>0.)) {
                    if (a.buddha>0.) SweepBuddha(i,j);
                    else SweepBuddha(j,i);
                }
                continue;
            }
            const double ds=Gap(a.distance,b.distance);
            bool& touching = drivers_[i].touching[j];
            if (std::abs(ds)>8.0 || std::abs(a.lateral-b.lateral)>5.0 ||
                std::abs((a.bodyZ+a.hop)-(b.bodyZ+b.hop))>1.05) {
                touching=false;
                continue;
            }
            Pose pa=Sample(a.distance,a.lateral), pb=Sample(b.distance,b.lateral);
            pa.x+=drivers_[i].residual*std::cos(pa.yaw); pa.y+=drivers_[i].residual*std::sin(pa.yaw);
            pb.x+=drivers_[j].residual*std::cos(pb.yaw); pb.y+=drivers_[j].residual*std::sin(pb.yaw);
            const double yaw=pa.yaw + 0.5*Angle(pb.yaw-pa.yaw);
            const double cs=std::cos(yaw), sn=std::sin(yaw);
            const double dx=(pa.x-pb.x)*cs+(pa.y-pb.y)*sn;
            const double dy=(pa.y-pb.y)*cs-(pa.x-pb.x)*sn;
            const double ha=pa.yaw+a.yaw+a.hitSpin-yaw, hb=pb.yaw+b.yaw+b.hitSpin-yaw;
            const double ax=std::abs(std::cos(ha)), ay=std::abs(std::sin(ha));
            const double bx=std::abs(std::cos(hb)), by=std::abs(std::sin(hb));
            const double sa=MiniScale(a), sb=MiniScale(b);
            const double overlapX=.5*(sa*(a.build.length*ax+a.build.width*ay)+sb*(b.build.length*bx+b.build.width*by))
                +.09-std::abs(dx);
            const double overlapY=.5*(sa*(a.build.width*ax+a.build.length*ay)+sb*(b.build.width*bx+b.build.length*by))
                +.09-std::abs(dy);
            if (overlapX<.0001 || overlapY<.0001) {
                // The separation solver may run every tick. Rearm an impact
                // only after a real gap, never on a timer while still rubbing.
                if (overlapX<-.22 || overlapY<-.22) touching=false;
                continue;
            }
            const double side=dy>=0?1.0:-1.0;
            const double along=ds>=0?1.0:-1.0;
            const auto room=[this](const Car& car,const Pose& pose,double sign) {
                const auto s=Wrap(car.distance);
                const double width=surfaces.Cliff(s,int(sign)) ? pose.halfWidth :
                    surfaces.Obstacle(s,int(sign),pose.halfWidth,car.lateral,car.bodyZ-pose.z,false);
                return width<=0.?100.:std::max(0.,LaneLimit(car,width)-sign*car.lateral);
            };
            const double roomA=room(a,pa,side), roomB=room(b,pb,-side);
            const bool powerA=a.mini<=0 && a.boostItem!=Item::None, powerB=b.mini<=0 && b.boostItem!=Item::None;
            const double massA=sa*(2.0+a.build.weight)*(powerA?3.1:1.0);
            const double massB=sb*(2.0+b.build.weight)*(powerB?3.1:1.0);
            const double moveA=massB/(massA+massB);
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
                // At a closed crossing a queued kart cannot push the one in front
                // into the train. Propagate the missing space down the queue.
                const bool queue=gates && HazardAhead(a.distance)>0. && HazardAhead(a.distance)<25.;
                const double portion=queue?(along>0.?0.:1.):moveA;
                const double shiftA=along*amount*portion;
                const double shiftB=-along*amount*(1.0-portion);
                a.distance+=shiftA;
                b.distance+=shiftB;
                // Contact corrections are actual movement caused by another
                // kart. Do not classify a sustained shove over a crest as
                // an airborne corner cut by the receiving driver.
                if (!a.grounded) drivers_[i].airborneStart+=shiftA;
                if (!b.grounded) drivers_[j].airborneStart+=shiftB;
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
            // Resolve closing velocity along the contact normal. A hard
            // lateral strike kicks harder than two parallel karts rubbing.
            const double closingSide=Bound(-side*(a.speed*std::sin(a.slip)+da.bumper
                -b.speed*std::sin(b.slip)-db.bumper),0.,14.);
            // A glancing rub should settle, not produce a kick at walking speed.
            const double load=Unit((closingSide+.40*relative)/3.8+.042*std::min(a.speed,b.speed));
            const double shove=(flanks?1.65+5.55*load+.53*closingSide:1.1+3.1*load)+relative*.22;
            da.bumper=Bound(da.bumper+side*moveA*shove,-8.5,8.5);
            db.bumper=Bound(db.bumper-side*(1.0-moveA)*shove,-8.5,8.5);
            if (!flanks && !a.reverse && !b.reverse) {
                const double impulse=Bound((a.speed-b.speed)*1.08,-13,13);
                if (impulse*along<0) {
                    a.speed-=impulse*moveA;
                    b.speed+=impulse*(1.0-moveA);
                }
            }
            const double drag=Bound(.055+.005*relative+.006*closingSide,.055,.21);
            a.speed*=1.0-(powerA?.025:drag)*moveA;
            b.speed*=1.0-(powerB?.025:drag)*(1.0-moveA);
            da.shoveGuard=db.shoveGuard=.80;
            a.contactSide=-side;
            b.contactSide=side;
            a.impact=std::max(a.impact,.40);
            b.impact=std::max(b.impact,.40);
            Emit(Cue::Contact,i,Item::None,j);
            // Only a consumed speed item makes a ram an attack. A road pad
            // or drift boost still produces an ordinary bumper collision.
            if (powerA!=powerB) {
                const int attacker=powerA?i:j, victim=powerA?j:i;
                if (Hit(victim, attacker, cars[attacker].boostItem, .81))
                    drivers_[victim].bumper = (powerA ? -side : side) *
                        Bound(13. + .14*relative - .38*cars[victim].build.weight,9.,14.);
            }
        }
        if (!moved) break;
        if(gates)TrainContacts();
    }
    // The overlap solver runs after suspension. Carry the tyre contact to the
    // new patch once, without another integration step or injecting lift.
    for(int i=0;i<Drivers;++i) {
        Car& c=cars[i];
        if(!c.grounded || c.falling || c.finished || c.buddha>0. ||
           (beforeS[i]==c.distance && beforeY[i]==c.lateral))continue;
        const auto p=Sample(c.distance,c.lateral),body=CarPose(i);
        const auto h=surfaces.Query(body.x,body.y,c.bodyZ,Wrap(c.distance),c.lateral,p.z,p.halfWidth);
        if(!h.solid || std::abs(h.z-c.groundZ)>.32)continue;
        const double compression=Bound(c.bodyZ-c.groundZ,-.045,.012);
        c.groundZ=h.z;
        c.bodyZ=h.z+compression;
        const double slope=h.custom?h.gx*std::cos(c.heading)+h.gy*std::sin(c.heading):std::tan(p.pitch)*std::cos(c.slip);
        const double target=Bound(slope*c.speed*(c.reverse?-1.:1.),-18.,13.);
        c.verticalSpeed=Bound(c.verticalSpeed,target-1.4,target+.65);
    }
}
void Race::Rank() {
    std::array<int, Drivers> order{};
    for (int i = 0; i < Drivers; ++i) {
        Car& c = cars[i];
        order[i] = i;
        if (c.finished || c.falling || (!c.grounded && c.buddha<=0.)) continue;
        const int lap = std::clamp(1 + static_cast<int>(std::floor(c.distance / length)), 1, lapsToRun);
        if (c.distance >= drivers_[i].reclaimAfter) {
            if (lap > c.lap) Emit(Cue::Lap, i);
            c.lap = lap;
        }
        if (c.distance >= lapsToRun * length) {
            c.finished = true;
            Driver& d=drivers_[i];
            const double advance=c.distance-d.previousDistance;
            const double over=advance>0?Unit((c.distance-lapsToRun*length)/advance):0.;
            c.finishTime = time-over*StepSeconds;
            d.crossDistance=c.distance; d.crossLateral=c.lateral; d.crossSpeed=c.speed;
            c.draft=0.;
            c.drifting=c.reverse=false;
            c.mini=c.buddha=0;
            c.activeFace=-1;
            c.boostItem=Item::None;
            c.boost=c.driftCharge=c.hop=c.driftBlend=c.hitSpin=c.stun=c.penalty=c.swap=0;
            d.spinTime=d.hopTime=0;
            ++finishCount_;
            Emit(Cue::Finish, i);
        }
    }
    std::sort(order.begin(), order.end(), [&](int a, int b) {
        const Car& lhs = cars[a];
        const Car& rhs = cars[b];
        if (lhs.finished != rhs.finished) return lhs.finished;
        if (lhs.finishTime != rhs.finishTime) return lhs.finishTime < rhs.finishTime;
        // The distances change as the karts coast into their parking spaces.
        // Resolve a true dead heat once by slot, never by post-finish motion.
        if (lhs.finished) return a < b;
        const double left=lhs.falling?std::min(lhs.distance,drivers_[a].safeDistance):lhs.distance;
        const double right=rhs.falling?std::min(rhs.distance,drivers_[b].safeDistance):rhs.distance;
        if (left!=right) return left>right;
        return a < b;
    });
    for (int k = 0; k < Drivers; ++k) {
        Car& c=cars[order[k]];
        Driver& d=drivers_[order[k]];
        c.place=k+1;
        if (!c.finished || d.parkDistance>0) continue;
        // Keep the lot staggered even as the field finishes. The rider
        // steps toward the racing line while the kart stays off to the side.
        d.parkDistance=lapsToRun*length+12.+1.5*k;
        const double edge=LaneLimit(c, Interpolate(d.parkDistance).width);
        d.parkLateral=(k%2?-1.:1.)*std::min(2.9,edge*.82);
        c.danceDistance=d.parkDistance-1.4;
        c.danceLateral=d.parkLateral*.19;
    }
}
void Race::Coast(int i) {
    Car& c=cars[i];
    Driver& d=drivers_[i];
    c.finishAge += StepSeconds;
    Decay(c.runOver);
    if (c.dismounted || d.parkDistance<=0) return;
    const double t=Unit(c.finishAge/DismountDelay);
    const double span=d.parkDistance-d.crossDistance;
    // A monotone Hermite curve brings the driver to a stop with no
    // bounce. The kart swings outward and parks facing the racing line.
    const double slope=Bound(d.crossSpeed*DismountDelay/span,0.,3.);
    const double progress=t*t*(3.-2.*t)+slope*t*(1.-t)*(1.-t);
    const double old=c.distance;
    c.distance=Blend(d.crossDistance,d.parkDistance,progress);
    c.speed=std::max(0.,(c.distance-old)/StepSeconds);
    const double turn=Unit((t-.12)/.88);
    c.lateral=Blend(d.crossLateral,d.parkLateral,turn*turn*(3.-2.*turn));
    const double side=d.parkLateral<0.?1.:-1.;
    const double slide=std::sin(.5*FullTurn*t);
    c.drifting=t<.93 && d.crossSpeed>4.;
    c.driftBlend=c.drifting?slide:0.;
    c.driftCharge=c.drifting?1.+slide:0.;
    c.yaw=Blend(c.yaw,side*(.43+.64*slide),.21);
    c.steer=side*slide;
    c.lean=c.yaw*slide*(c.build.bike?.45:-.18);
    c.slip*=.92;
    c.rpm=Unit(c.speed/Limit(c,c.gear));
    const double edge=LaneLimit(c,Interpolate(c.distance).width);
    c.lateral=Bound(c.lateral,-edge,edge);
    if (c.finishAge+1.e-9>=DismountDelay) {
        c.dismounted=true;
        c.speed=c.lean=c.steer=c.slip=c.rpm=0;
        c.yaw=side*.43;
        c.distance=d.parkDistance; c.lateral=d.parkLateral;
        Emit(Cue::Dismount,i);
    }
}
void Race::PostFinish() {
    if (!finishCount_) return;
    double first=time, last=0;
    int humans=0, arrived=0;
    bool close=false;
    for (int i=0;i<Drivers;++i) {
        Car& c=cars[i];
        if (Selected(humanMask_,i)) {
            ++humans;
            if (c.finished) {
                ++arrived;
                first=std::min(first,c.finishTime);
                last=std::max(last,c.finishTime);
            }
        } else if (!c.finished && c.distance>length*lapsToRun-120.) close=true;
        // A racer can strike a dancer on a later lap or during their
        // moving run-out, but not after parking. Never alter the results.
        if (!c.dismounted || c.runOver>0 || c.finishAge<DismountDelay+.18) continue;
        for (int j=0;j<Drivers;++j) {
            const Car& other=cars[j];
            if (j==i || other.dismounted || other.speed<2.5) continue;
            const double dx=Gap(c.danceDistance,other.distance);
            if (std::abs(dx)>other.build.length*MiniScale(other)*.5+.36 ||
                std::abs(c.danceLateral-other.lateral)>Margin(other)+.34) continue;
            c.runOver=RunOverDuration;
            events.push_back({Cue::RunOver,i,Item::None,c.danceDistance,c.danceLateral,j});
            break;
        }
    }
    if (arrived==0) return;
    const bool timeout=humans>1 && arrived<humans && time-first>=45.;
    const bool danced=arrived==humans && time-last+1.e-9>=DismountDelay+2.5;
    if (timeout || (danced && (!close || time-last>=DismountDelay+5.5))) {
        done=true;
        for (Car& c:cars) c.dnf=!c.finished;
    }
}
void Race::Airflow() {
    // Read the previous positions before moving anyone. Humans never get a
    // pace modifier and AI-only heats have no reference to rubber-band to.
    double front=-1.e9;
    for (int j=0;j<Drivers;++j)
        if (Selected(controlMask_,j) && !cars[j].finished)
            front=std::max(front,cars[j].distance);
    for (int i=0;i<Drivers;++i) {
        Car& c=cars[i];
        Driver& d=drivers_[i];
        if (c.finished) continue;
        if (Selected(controlMask_,i)) d.pace=1.;
        else {
            const double gap=front<-1.e8?0.:front-c.distance;
            const double assist=Bound((gap-Bound(gap,-18.,18.))*.00053,-.025,.058);
            d.pace=Blend(d.pace,1.+assist,StepSeconds*.58);
        }
        double wake=0.;
        if (!c.reverse && !c.stun && c.speed>14.) {
            for (const Car& ahead:cars) {
                if (&ahead==&c || ahead.finished || ahead.reverse || ahead.speed<17.) continue;
                const double gap=Gap(ahead.distance,c.distance);
                if (gap<1.5 || gap>26. || std::abs(c.bodyZ-ahead.bodyZ)>3.5 || std::abs(Angle(c.heading-ahead.heading))>1.) continue;
                const double overlap=Unit(1.-std::abs(c.lateral-ahead.lateral)/(1.25+.027*gap));
                wake=std::max(wake,overlap*Unit((26.-gap)/15.)*MiniScale(ahead));
            }
        }
        c.draft=Blend(c.draft,wake,StepSeconds*(wake>c.draft?2.3:1.65));
        if (c.draft<.0001) c.draft=0.;
    }
}
void Race::Suspension(int i) {
    Car& c=cars[i];
    Driver& d=drivers_[i];
    const Pose hub=Sample(c.distance,c.lateral);
    const double heading=hub.yaw+c.yaw;
    const double cs=std::cos(heading),sn=std::sin(heading);
    const double wheelbase=.74*c.build.length, axle=.78*c.build.width;
    // Four downward rays against the local ribbon of road triangles. Build
    // only the triangles near the kart along the route so a flyover cannot
    // lift a car travelling on the lower deck. No engine physics queries.
    const auto edge=[&](double ahead,double side) {
        return Sample(c.distance+ahead,side*hub.halfWidth);
    };
    const Pose a=edge(-2.5,-1.), b=edge(-2.5,1.), e=edge(0.,-1.), f=edge(0.,1.),
        g=edge(2.5,-1.), h=edge(2.5,1.);
    const auto ray=[&](double fore,double side) {
        const double x=hub.x+fore*cs-side*sn, y=hub.y+fore*sn+side*cs;
        double z=-1.5;
        const auto intersect=[&](const Pose& p,const Pose& q,const Pose& r) {
            const double ux=q.x-p.x, uy=q.y-p.y, vx=r.x-p.x, vy=r.y-p.y;
            const double determinant=ux*vy-uy*vx;
            if (std::abs(determinant)<1.e-9) return;
            const double u=((x-p.x)*vy-(y-p.y)*vx)/determinant;
            const double v=((y-p.y)*ux-(x-p.x)*uy)/determinant;
            if (u<-.00001 || v<-.00001 || u+v>1.00001) return;
            const double height=p.z-hub.z+u*(q.z-p.z)+v*(r.z-p.z);
            if (height<1.5) z=std::max(z,height);
        };
        intersect(a,b,f); intersect(a,f,e); intersect(e,f,h); intersect(e,h,g);
        return z<=-1.5?0.:z;
    };
    const double lf=ray(.5*wheelbase,-.5*axle), rf=ray(.5*wheelbase,.5*axle);
    const double lr=ray(-.5*wheelbase,-.5*axle), rr=ray(-.5*wheelbase,.5*axle);
    const double pitch=std::atan2(lf+rf-lr-rr,2.*wheelbase)-hub.pitch;
    const double roll=std::atan2(lf+lr-rf-rr,2.*axle);
    const double clearance=.17+.032*Unit(c.speed/45.)+.25*(lf+rf+lr+rr);
    const double k=275./(1.+.048*(c.build.weight-5.));
    d.springVelocity+=StepSeconds*(k*(clearance-c.springZ)-1.46*std::sqrt(k)*d.springVelocity);
    c.springZ=Bound(c.springZ+d.springVelocity*StepSeconds,.12,.27);
    c.springPitch=Blend(c.springPitch,Bound(pitch,-.18,.18),StepSeconds*13.);
    c.springRoll=Blend(c.springRoll,Bound(roll,-.18,.18),StepSeconds*13.);
}
double Race::HazardAhead(double progress) const {
    if(chorros && rockSlide.age>=0.) {
        const double s=Gap(rockSlide.progress,progress);
        if(s>=-1. && s<155.)return std::max(.01,s);
    }
    if(train.enabled)for(int k=0;k<2;++k)if(train.Warn(k)) {
        const double s=Gap(rail::Crossings[k][0],progress);
        if(s>=0. && s<140.)return std::max(.01,s);
    }
    return 0.;
}

void Race::TrainContacts() {
    for(int i=0;i<Drivers;++i) {
        Car& c=cars[i];
        if(c.finished || c.falling)continue;
        auto& d=drivers_[i];
        for(int k=0;k<2;++k) {
            if(!train.Closed(k))continue;
            const double s=rail::Crossings[k][0];
            const double gap=Gap(s,c.distance);
            if(std::abs(gap)>22.) continue;
            // Waiting for a closed crossing is not a stuck vehicle or intentional sandbagging.
            if(gap>=0.)d.stuck=d.stalling=0.;
            // Project the stop line onto this lane at the angle of each crossing.
            const auto track=rail::Sample(rail::Crossings[k][1]);
            const double angle=Interpolate(s).yaw-track.yaw;
            const double stop=gap-c.lateral*std::cos(angle)/std::sin(angle);
            const double reach=3.05/std::abs(std::sin(angle))+.5*c.build.length;
            if(std::abs(stop)>=reach)continue;
            // A vehicle already clearing the far side may finish crossing.
            if(stop<0. && !c.reverse)continue;
            c.distance+=stop-(stop<0.?-1.:1.)*(reach+.002);
            if(d.gateContactDelay<=0.) {
                c.impact=.23;
                Emit(Cue::Contact,i,Item::None,-4);
            }
            d.gateContactDelay=.5;
            c.speed=c.rpm=d.residual=d.bumper=0.;
            c.gear=c.recommended=1;
            if(c.buddha<=0.) {
                c.boost=c.driftCharge=0.;c.boostItem=Item::None;c.drifting=false;
            }
            d.stalling=0.;
        }
    }
}

void Race::AdvanceTraffic() {
    if(train.enabled) {
        train.lead=std::fmod(train.lead+TrainState::Speed*StepSeconds+rail::Length,rail::Length);
        for(int k=0;k<2;++k) {
            const double tail=TrainState::Spacing*(TrainState::Cars-1)+21.;
            double delta=rail::Crossings[k][1]-train.lead;
            if(delta< -tail)delta+=rail::Length;
            if(delta>rail::Length-tail)delta-=rail::Length;
            train.eta[k]=(delta-21.)/TrainState::Speed;
            train.clearIn[k]=(delta+tail)/TrainState::Speed;
        }
    }
    if (chorros && trafficEnabled && lapsToRun>=2) {
        // Stop incoming traffic upstream, letting vehicles in the sector clear it.
        if(!rockSlide.trafficHeld) for(const auto& runner:cars)
            if(runner.distance>.94*length)rockSlide.trafficHeld=true;
        if (rockSlide.age<0.) {
            for (const Car& runner:cars) {
                if (!runner.finished && runner.distance>=rockSlide.trigger && runner.distance<2.*length) {
                    rockSlide.age=0.;
                    break;
                }
            }
        } else rockSlide.age=std::min(RockSlide::FallSeconds+1.,rockSlide.age+StepSeconds);
    }
    for (auto& t:traffic) {
        if (t.model==4) {
            t.cooldown=rockSlide.Elapsed(t)>=RockSlide::FallSeconds?0.:1.;
            continue;
        }
        Decay(t.cooldown);
        if (chorros && rockSlide.trafficHeld && t.model>0) {
            const int dir=t.lateral>0.?1:-1;
            double freeSpace=Wrap(dir*(rockSlide.progress-dir*145.-t.distance));
            for (const auto& other:traffic) {
                if(&t==&other || other.model==0 || other.model==4 || other.lateral!=t.lateral)continue;
                const double gap=dir*Gap(other.distance,t.distance);
                if(gap>0.)freeSpace=std::min(freeSpace,gap-.5*(t.length+other.length)-3.);
            }
            t.speed=dir*std::min(dir>0?13.2:10.8,std::max(0.,freeSpace-.01)*1.2);
        }
        t.distance=Wrap(t.distance+t.speed*StepSeconds);
    }
}

void Race::TrafficContacts() {
    for (int i=0;i<Drivers;++i) {
        Car& c=cars[i];
        if (c.finished || c.falling || c.buddha>0.) continue;
        const bool protectedKart=c.invincible>0. || c.shield>0. || (Selected(humanMask_,i) && god);
        const double halfY=Margin(c);
        const double halfX=.5*MiniScale(c)*(c.build.length*std::abs(std::cos(c.yaw))+
            c.build.width*std::abs(std::sin(c.yaw)));
        for (Traffic& t:traffic) {
            if (t.cooldown>0 || std::abs(c.lateral-t.lateral)>halfY+.5*t.width || c.bodyZ-c.groundZ>(t.model?1.7:.6)) continue;
            const double gap=Gap(t.distance,c.distance);
            const double reach=halfX+.5*t.length;
            if (std::abs(gap)>reach) continue;
            const double side=c.lateral<t.lateral?-1.:1.;
            if (t.model==4) {
                // End the forward step at the face. Deflect progressively,
                // never teleport across the two occupied lanes or add a stun.
                auto& state=drivers_[i];
                const double edge=t.lateral-halfY-.5*t.width-.03;
                if(gap>0.)c.distance-=reach-gap+.003;
                else if(c.reverse)c.distance+=reach+gap+.003;
                c.lateral-=std::min(4.2*StepSeconds,std::max(0.,c.lateral-edge));
                state.bumper=std::min(state.bumper,-3.1);
                state.residual=0.;
                if (state.railDelay<=0.) {
                    state.railDelay=.65;
                    c.speed*=.81;
                    c.impact=.28;
                    c.contactSide=1.;
                    Emit(Cue::Contact,i,Item::None,-3);
                }
                continue;
            }
            if (protectedKart) continue;
            if (t.model==0) {
                t.cooldown=5.;
                c.speed*=.93;
                drivers_[i].bumper=side*2.;
            } else {
                Knock(i,Item::None,1.,side);
                // A slower runner hit from behind is deflected into a free
                // lane instead of being dragged forwards inside the vehicle.
                if (gap<0. || t.speed<0.) {
                    const double edge=LaneLimit(c,Interpolate(c.distance).width);
                    const double space=halfY+.5*t.width+.18;
                    c.lateral=t.lateral+(std::abs(t.lateral+side*space)>edge?-side:side)*space;
                    Contain(i);
                } else c.distance-=reach-gap+.07;
            }
            c.impact=.40;
            c.contactSide=-side;
            Emit(Cue::Contact,i,Item::None,t.model?-1:-2);
            if (t.model) break;
        }
    }
}
void Race::Tick() {
    time += StepSeconds;
    Decay(pillTimer_);
    int leaderLap = 1;
    for (int i = 0; i < Drivers; ++i) {
        Car& c = cars[i];
        leaderLap = std::max(leaderLap, c.lap);
        Decay(c.impact); Decay(c.cast); Decay(c.confirm); Decay(c.swap);
        Decay(c.penalty); Decay(c.kick); Decay(c.invincible);
        ExpireFaces(c);
        Decay(c.mini); Decay(drivers_[i].alertDelay); Decay(c.roulette); Decay(c.stall);
        Decay(c.engineBrake); Decay(c.startBoost); Decay(c.stun); Decay(drivers_[i].railDelay);
        if (c.roulette<=0) c.rouletteSlot=-1;
        Driver& driver = drivers_[i];
        Decay(driver.crossingWarning); Decay(driver.gateContactDelay);
        if(!c.finished && driver.crossingWarning<=0. && HazardAhead(c.distance)>0.) {
            driver.crossingWarning=6.; Emit(Cue::Warning,i);
        }
        if (c.finished || driver.station!=c.distance || driver.lane!=c.lateral) PlaceOnGround(i);
        driver.previousDistance=c.distance;
        Decay(driver.spinTime);
        if (driver.spinTime > 0) {
            const double pulse = std::sin(.5 * FullTurn * driver.spinTime / SpinDuration);
            c.hitSpin = driver.spinSign * 1.91 * pulse * pulse;
        } else c.hitSpin = 0;
        if (c.impact <= 0) c.contactSide = 0;
        for (double& t : drivers_[i].contactDelay) Decay(t);
        if (c.finished) { Coast(i); PlaceOnGround(i); }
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
    AdvanceTraffic();
    Airflow();
    for (int i = 0; i < Drivers; ++i) {
        if (cars[i].finished) continue;
        Car& flyer=cars[i];
        if (flyer.buddha>0.) {
            Decay(flyer.buddha);
            if (flyer.buddha>0.) { GuideBuddha(i); continue; }
            flyer.boost=0.;
            flyer.boostItem=Item::None;
            flyer.activeFace=-1;
            flyer.speed=std::min(flyer.speed,SafeSpeed(flyer));
            flyer.invincible=std::max(flyer.invincible,.55);
            drivers_[i].aiDelay=drivers_[i].useDelay=0.;
            LandBuddha(i);
        }
        const double safe = SafeSpeed(cars[i])*drivers_[i].pace/std::sqrt(1.-.13*cars[i].draft);
        const Input act = Selected(controlMask_,i) ? pending_[i] : Think(i, safe);
        if (act.recover) ResetCar(i);
        Drive(i, act, safe);
    }
    if (!traffic.empty()) TrafficContacts();
    Contacts();
    for (Car& c:cars) if (c.mini>0) c.speed=std::min(c.speed,Limit(c,1));
    Rank();
    UpdateShots();
    for (int i = 0; i < Drivers; ++i) if (!cars[i].finished) Collect(i);
    for (int i=0;i<Drivers;++i) if (cars[i].build.glider) Suspension(i);
    PostFinish();
    for (int i=0;i<Drivers;++i) {
        drivers_[i].station=cars[i].distance;
        drivers_[i].lane=cars[i].lateral;
    }
}

DrawContext Race::DrawState(int i) const {
    if (!ValidDriver(i)) return {};
    const Car& c = cars[i];
    const Driver& d = drivers_[i];
    double front = c.distance;
    for (const Car& other : cars) front = std::max(front, std::min(other.distance, lapsToRun*length));
    // Only one pill can be queued at once. Holding it past 27 seconds
    // cannot set up a chain of two back-to-back shrinks.
    const bool locked=pillTimer_>0 || std::any_of(cars.begin(),cars.end(),[](const Car& other) {
        return !other.finished && (other.item==Item::Pill || other.reserve==Item::Pill || other.mini>0);
    });
    return {c.place, c.lap, d.sustainedPlace, (front - c.distance) / 34.0, d.stalling, d.previous, locked,
            c.coins+(c.item==Item::Pesos?3:0)};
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
    // Only reachable through a rounding residual. Never resurrect a zero weight.
    for(int k=ItemCount-1;k>0;--k)if(weights[k]>0.)return d.previous=Item(k);
    return Item::None;
}
void Race::Give(int i, Item item) {
    if (!ValidDriver(i) || ItemIndex(item) < 0 || ItemIndex(item) >= ItemCount) return;
    Car& c = cars[i];
    if (item == Item::None) {
        c.item = c.reserve = Item::None;
        c.uses = c.reserveUses = 0;
        c.face=c.reserveFace={};
        c.roulette = 0;
        c.rouletteSlot = -1;
        return;
    }
    if (c.reserve!=Item::None) return;
    if (item==Item::Pill) pillTimer_=PillCooldown;
    const int uses = item == Item::Escoba ? 2 : 1;
    FaceTimer token{};
    if (item==Item::Buddha) {
        const int face=int(Draw01(drivers_[i].drawSeed)*4.);
        token={face,FaceSeconds[face]};
    }
    if (c.item != Item::None) {
        if (c.reserve == Item::None) {
            c.reserve = item;
            c.reserveUses = uses;
            c.reserveFace=token;
        }
        return;
    }
    c.item = item;
    c.uses = uses;
    c.face=token;
    drivers_[i].aiUseDelay = 0.5 + Draw01(drivers_[i].brainSeed) * 1.3;
}
void Race::ResetCar(int i) {
    if (!ready_ || !ValidDriver(i) || cars[i].finished || cars[i].stun>0) return;
    Car& c = cars[i];
    Driver& state=drivers_[i];
    if (surfaces.Active() && (!c.grounded || c.falling || state.timeOutside>0. || state.rampTime>0. || state.runUp>0. || state.stuck>0.)) {
        // Rewind to a verified solid stretch, leaving space to accelerate.
        const double origin=std::min(c.distance,state.safeDistance);
        for(int back=state.runUp>0.?55:7;back<240;back+=5) {
            const double s=std::min(origin,std::max(-20.,origin-back));
            const Pose p=Sample(s);
            const auto h=surfaces.Query(p.x,p.y,p.z,Wrap(s),0.,p.z,p.halfWidth);
            if (h.solid && !h.ramp && !h.custom) {
                c.distance=s;
                bool clear=true;
                for (const auto& other:cars)
                    if (&other!=&c && !other.finished && std::abs(Gap(other.distance,s))<3. &&
                        std::abs(other.lateral)<2.) clear=false;
                if (clear) break;
            }
        }
    }
    ++c.recoveries;
    c.lateral = c.steer = c.yaw = c.slip = c.lean = c.stun = 0;
    c.speed = c.rpm = c.boost = c.driftCharge = 0;
    c.boostItem = Item::None;
    c.hop = c.driftBlend = c.hitSpin = c.impact = c.contactSide = c.stick = 0;
    c.engineBrake = c.startBoost = 0;
    c.drifting = false;
    c.reverse = false;
    c.gear = c.recommended = 1;
    c.invincible = 1.4;
    Driver& d = drivers_[i];
    d.bumper = d.driftSide = d.aiDelay = d.boostPower = d.reverseHold = 0;
    d.spinTime = d.hopTime = d.driftAge = d.driftDelay = 0;
    d.driftLatch = false;
    d.recovering=false;
    c.draft=d.springVelocity=c.springPitch=c.springRoll=0.;
    c.springZ=c.build.glider?.17:0.;
    PlaceOnGround(i);
}
void Race::Collect(int i) {
    Car& c = cars[i];
    Driver& d = drivers_[i];
    if (c.falling || c.buddha>0. || (!c.grounded && c.bodyZ>c.groundZ+1.) || c.distance < 0 || c.reverse || c.distance < d.reclaimAfter) return;
    for (Pickup& p : pickups) {
        if (p.cooldown > 0 || (c.stun>0. && p.kind!=PickupKind::Box)) continue;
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
            if (dx <= 1.4 && dy <= 0.68 + Margin(c)/MiniScale(c) && c.reserve == Item::None &&
                    d.pickupDelay <= 0 && c.roulette<=0) {
                const Item picked = Draw(i);
                c.rouletteSlot = c.item==Item::None?0:1;
                c.roulette = RouletteDuration;
                Give(i, picked);
                d.pickupDelay = RouletteDuration;
                p.cooldown = 1.6;
                Emit(Cue::Pickup, i, picked);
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
        if (cars[j].finished || cars[j].falling || cars[j].distance <= cars[i].distance) continue;
        if (nearest < 0 || cars[j].distance < cars[nearest].distance) nearest = j;
    }
    return nearest;
}
int Race::Leader() const {
    int first=-1;
    for (int j=0; j<Drivers; ++j) {
        if (cars[j].finished || cars[j].falling) continue;
        if (first<0 || cars[j].distance>cars[first].distance) first=j;
    }
    return first;
}
void Race::Boost(int i, double duration, double power, Item item) {
    Car& c = cars[i];
    // No stacking durations or powers by repeatedly hitting the same pad.
    if (c.boostItem != Item::None && item == Item::None) return;
    if (duration >= c.boost || (c.boostItem == Item::None && item != Item::None)) {
        c.boost = duration;
        c.boostItem = item;
        drivers_[i].boostPower = power;
        Emit(Cue::Boost, i, item);
    }
}
void Race::Knock(int i, Item item, double strength, double side) {
    Car& c=cars[i];
    Driver& d=drivers_[i];
    const double factor=strength*(1.-.027*(c.build.weight-5.));
    // Fixed stun durations independent of loadout. Recovery instead gives
    // a small post-stun safety window, avoiding back-to-back stun locks.
    int drop=1;
    switch (item) {
    case Item::None: // traffic
    case Item::Gorra: c.stun=2.; drop=2; break;
    case Item::Gorro: c.stun=1.5; break;
    case Item::Buddha:
    case Item::Burrito: c.stun=.8; break;
    case Item::Pizza:
    case Item::Pina: c.stun=1.2; drop=2; break;
    case Item::Pill: c.stun=2.25; drop=3; break;
    case Item::Torta: c.stun=1.5; break;
    case Item::Escoba: c.stun=.72; break;
    default: c.stun=1.; break;
    }
    const int floorGear=item!=Item::Pill && c.gear>=3 ? 2 : 1;
    c.gear=c.recommended=std::max(floorGear,c.gear-drop);
    // All unblocked item impacts, including the global shrink. Traffic is separate.
    if (item!=Item::None) c.coins=std::max(0,c.coins-3);
    if (item==Item::None && !c.mini) c.gear=c.recommended=2;
    c.speed=std::min(.68*Limit(c,c.gear),c.speed*Bound(1.-.39*factor,.5,.94));
    if (item==Item::None) c.speed=0.;
    c.rpm=Unit(c.speed/Limit(c,c.gear));
    c.invincible=std::max(1.2,c.stun+.22+.025*c.build.invincibility);
    c.impact=.40;
    c.contactSide=0;
    c.kick=c.draft=0;
    c.drifting=c.reverse=false;
    c.boost=c.driftCharge=c.startBoost=c.engineBrake=c.hop=c.driftBlend=0;
    c.boostItem=Item::None;
    d.hopTime=d.driftAge=d.driftSide=d.boostPower=0;
    d.spam=d.gearHold=d.shiftDelay=d.shiftTrend=d.speedCapDelay=0;
    d.recovering=true;
    d.spinTime=SpinDuration;
    d.spinSign=side;
    d.bumper=side*4.*factor;
}
bool Race::Hit(int i, int source, Item item, double strength) {
    Car& c = cars[i];
    if (c.finished || c.falling || cars[source].falling || c.buddha>0. || i == source || (Selected(humanMask_,i) && god) || c.shield > 0 || c.invincible > 0) return false;
    Knock(i,item,strength,c.lateral<cars[source].lateral?-1.:1.);
    cars[source].confirm = .55;
    Emit(Cue::Hit, i, item, source);
    return true;
}
void Race::Use(int i, bool back) {
    Car& c = cars[i];
    Driver& d = drivers_[i];
    const Item item = c.item;
    if (item == Item::None || !c.uses || d.useDelay > 0 || c.buddha>0.) return;
    if (c.roulette>0 && !(item==Item::Buddha && c.rouletteSlot==1)) return;
    if (c.boostItem!=Item::None && (item==Item::Pizza || item==Item::Burrito || item==Item::CatBurger)) return;
    int target = item==Item::Torta ? Leader() : Ahead(i);
    if (target==i) target=-1;
    const int face=c.face.face;
    if (--c.uses == 0) PopItem(c);
    d.useDelay = item==Item::Escoba ? 0. : .23;
    c.thrown = item;
    c.cast = .40;
    Emit(Cue::Launch, i, item, item == Item::Gorro || item == Item::Torta ? target : -1);
    switch (item) {
    case Item::Buddha:
        d.swept=0;
        c.activeFace=face;
        c.buddha=BuddhaDuration;
        c.mini=c.draft=c.shield=c.cast=c.engineBrake=c.startBoost=0.;
        c.hop=c.driftBlend=c.driftCharge=c.steer=c.lean=c.yaw=c.slip=0.;
        c.drifting=c.reverse=false;
        d.recovering=d.driftLatch=false;
        d.hopTime=d.driftAge=d.driftSide=d.turnRate=d.bodySlip=0.;
        d.gearHold=d.shiftTrend=d.shiftDelay=d.bumper=d.residual=0.;
        d.spinTime=d.spam=d.stuck=d.timeOutside=0.;
        c.boostItem=item;
        c.boost=BuddhaDuration;
        Emit(Cue::Boost,i,item);
        break;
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
        // Travel along the bumper axis in world space, including while drifting.
        const double launchSpeed = back ? -24.0 : std::min(64.0, std::max(29.0, c.speed+19.0));
        shots.push_back({item, i, c.distance, c.lateral, 4.0, launchSpeed, 0., -1});
        break;
    }
    case Item::Gorro:
        shots.push_back({item, i, c.distance + .9, c.lateral, 6.0, 70.0, 0, target});
        break;
    case Item::Pina:
        shots.push_back({item, i, c.distance + (back ? -1.45 : 1.45), c.lateral,
            back ? 1.3 : 3.4, back ? 0.0 : std::max(31.0,c.speed+19), 0., -1});
        break;
    case Item::Varita:
        shots.push_back({item,i,c.distance,c.lateral,.92,112.,0.,-1});
        break;
    case Item::Pill:
        for (int j=0;j<Drivers;++j) {
            if (j==i || cars[j].finished || cars[j].falling || (Selected(humanMask_,j) && god)) continue;
            Car& other=cars[j];
            if (other.invincible>0. || other.shield>0. || other.buddha>0.) continue;
            Knock(j,item,.55,other.lateral<0.?1.:-1.);
            other.mini=MiniDuration;
        }
        c.confirm=.55;
        break;
    case Item::Torta: {
        const double gap=target>=0?cars[target].distance-c.distance:0.;
        shots.push_back({item,i,c.distance,c.lateral,target>=0?10.:1.,98.,0.,target,0.,0,gap});
        break;
    }
    case Item::None: break;
    }
    if (item==Item::Gorra || item==Item::Varita || item==Item::Pina ||
        (item==Item::Gorro && target<0)) {
        Shot& shot=shots.back();
        shot.aimed=true;
        shot.bearing=CarPose(i).yaw;
    }
}
void Race::Warn(Shot& shot, int victim) {
    if (!ValidDriver(victim) || shot.owner==victim || cars[victim].finished ||
        Selected(shot.warned,victim) || drivers_[victim].alertDelay>0) return;
    shot.warned|=1u<<victim;
    drivers_[victim].alertDelay=.57;
    Emit(Cue::Warning,victim,shot.item,shot.owner);
}
Pose Race::ShotPose(const Shot& shot) const {
    Pose p=Sample(shot.distance,shot.lateral);
    if (shot.released) {
        p.x=shot.x;
        p.y=shot.y;
        p.z=shot.z;
        p.yaw=shot.bearing;
        if (shot.airborne) p.pitch=std::atan2(shot.verticalSpeed,std::abs(shot.speed));
        else p.pitch*=std::cos(Angle(p.yaw-Interpolate(shot.distance).yaw));
    } else if (shot.aimed) {
        const Car& owner=cars[shot.owner];
        p.z=owner.bodyZ+owner.hop;
    }
    return p;
}

// Returns false at a solid obstacle or when the shot leaves the surface.
// Integrate XY first. Invert only the local route segment to identify terrain
// under the projectile. Never steer the projectile toward the road or a kart.
bool Race::TraceShot(Shot& shot) {
    const double dt=StepSeconds;
    if (!shot.released) {
        const Pose p=Sample(shot.distance,shot.lateral);
        if (shot.aimed && shot.speed!=0.) {
            const Pose launch=CarPose(shot.owner);
            const double reach=(shot.speed>0.?1.:-1.)*(shot.item==Item::Varita?.88:1.2);
            shot.x=launch.x+std::cos(shot.bearing)*reach;
            shot.y=launch.y+std::sin(shot.bearing)*reach;
        } else {
            shot.bearing=p.yaw+std::atan2(shot.lateralSpeed,std::abs(shot.speed));
            shot.x=p.x;
            shot.y=p.y;
        }
        shot.z=p.z;
        if (shot.aimed) {
            const Car& owner=cars[shot.owner];
            shot.z=owner.bodyZ+owner.hop;
            shot.airborne=!owner.grounded || owner.hop>.01;
            shot.verticalSpeed=shot.airborne?owner.verticalSpeed:0.;
        }
        shot.released=true;
    }
    if (shot.speed!=0.) {
        const double stride=shot.speed*dt;
        shot.x+=stride*std::cos(shot.bearing);
        shot.y+=stride*std::sin(shot.bearing);
        const double start=shot.distance;
        for (int k=0;k<4;++k) {
            const Point p=Interpolate(shot.distance);
            const double x=shot.x-p.x, y=shot.y-p.y;
            const double along=x*std::cos(p.yaw)+y*std::sin(p.yaw);
            if (std::abs(along)<.00001) break;
            const double scale=Bound(std::cos(p.pitch)-p.curvature*shot.lateral,.35,1.8);
            const double limit=std::abs(stride)*3.1;
            shot.distance=Bound(shot.distance+along/scale,start-limit,start+limit);
        }
    }
    const Point p=Interpolate(shot.distance);
    const double dx=shot.x-p.x,dy=shot.y-p.y;
    shot.lateral=dy*std::cos(p.yaw)-dx*std::sin(p.yaw);
    const int side=shot.lateral>0.?1:-1;
    const double obstacle=surfaces.Obstacle(p.s,side,p.width,shot.lateral,0.);
    if (obstacle>0. && std::abs(shot.lateral)+.32>=obstacle) return false;
    const auto floor=surfaces.Query(shot.x,shot.y,shot.z,p.s,shot.lateral,p.z,p.width);
    // Airborne throws retain their launch height and vertical momentum.
    // The launcher and projectile use the same gravity. An actual touchdown
    // (not a change in the road spline) ends free flight.
    if (shot.airborne) {
        constexpr double gravity=34.;
        shot.z+=dt*(shot.verticalSpeed-.5*gravity*dt);
        shot.verticalSpeed-=gravity*dt;
        if (!floor.solid) return shot.z>p.z-4.;
        if (shot.z>floor.z) return true;
        shot.verticalSpeed=0.;
        shot.airborne=false;
    }
    if (!floor.solid || std::abs(shot.z-floor.z)>1.6) return false;
    shot.z=floor.z;
    return true;
}
void Race::UpdateShots() {
    for (Shot& shot : shots) {
        const int owner = shot.owner;
        if (cars[owner].falling) { shot.life=0.; continue; }
        shot.age += StepSeconds;
        // Wind-up follows the hand. The launch bearing was locked on press.
        if (shot.age < (shot.item==Item::Varita?.125:.20)) {
            const double side = shot.speed <= 0 ? -1.0 : 1.0;
            shot.distance = cars[owner].distance + side*(.35 + .85*Unit(shot.age/.20));
            shot.lateral = cars[owner].lateral;
            if (shot.item==Item::Pina && shot.speed==0) Decay(shot.life);
            continue;
        }
        Decay(shot.life);
        if (shot.life < 1e-9) shot.life = 0;
        if (shot.item==Item::Torta) {
            // Fly over the field. Only the current race leader is eligible,
            // even when the original target loses the lead in flight.
            const int leader=Leader();
            if (shot.target<0 || leader<0 || leader==owner || cars[leader].place!=1) {
                // First place may discard a sandwich without a self-hit.
                shot.target=-1;
                shot.life=std::min(shot.life,.85);
                shot.distance+=98.*StepSeconds;
                continue;
            }
            shot.target=leader;
            const Car& first=cars[leader];
            const double gap=std::max(0.,first.distance-shot.distance);
            // Fast catch-up over long distances, then a visible final dive.
            const double closing=std::max(43.,gap*1.45);
            if (gap<32.) Warn(shot,leader);
            shot.speed=first.speed+closing;
            shot.distance=std::min(first.distance,shot.distance+StepSeconds*shot.speed);
            shot.remaining=first.distance-shot.distance;
            shot.lateral=Blend(shot.lateral,first.lateral,StepSeconds*(gap<24.?17.:3.));
            const double edge=Interpolate(shot.distance).width-.16;
            shot.lateral=Bound(shot.lateral,-edge,edge);
            if (shot.age>=.54 && shot.remaining<.85 &&
                std::abs(first.lateral-shot.lateral)<Margin(first)+.45) {
                Hit(leader,owner,Item::Torta,1.18);
                shot.life=0;
            }
            continue;
        }
        const bool tracking = shot.item == Item::Gorro && shot.target>=0;
        const bool wand = shot.item == Item::Varita;
        const bool explosive = shot.item == Item::Pina;
        bool detonate = explosive && shot.speed == 0 && shot.life <= 0;
        int struck = -1;
        if (tracking) {
            if (!ValidDriver(shot.target) || cars[shot.target].finished || cars[shot.target].falling) {
                shot.life=0.;
                continue;
            }
            const double toTarget=cars[shot.target].lateral-shot.lateral;
            shot.lateralSpeed=Bound(toTarget*18.,-32.,32.);
            const double gap=cars[shot.target].distance-shot.distance;
            if (gap< -2.) { shot.life=0.; continue; }
            shot.speed=Bound(cars[shot.target].speed+gap*8.,0.,70.);
            shot.distance+=shot.speed*StepSeconds;
            const double edge=std::max(0.,Interpolate(shot.distance).width-.32);
            shot.lateral=Bound(shot.lateral+shot.lateralSpeed*StepSeconds,-edge,edge);
        } else {
            if (shot.item==Item::Gorra) {
                shot.speed=shot.speed>0 ? std::min(68.,shot.speed+15.*StepSeconds)
                                        : std::max(-42.,shot.speed-16.*StepSeconds);
            }
            if (!TraceShot(shot)) {
                shot.life=0.;
                if (!explosive) continue;
                detonate=true;
            }
            if (wand && (cars[owner].finished || cars[owner].buddha>0. ||
                         shot.distance-cars[owner].distance>57.)) {
                shot.life=0.;
                continue;
            }
        }
        const Pose center=ShotPose(shot);
        const double yaw=shot.released?shot.bearing:center.yaw;
        const double tx=std::cos(yaw),ty=std::sin(yaw);
        for (int j=0; j<Drivers; ++j) {
            if (j==owner || cars[j].finished || cars[j].falling || (tracking && j!=shot.target)) continue;
            Car& target=cars[j];
            if (std::abs(Gap(target.distance,shot.distance))>85.) continue;
            const Pose body=CarPose(j);
            const double dx=(body.x-center.x)*tx+(body.y-center.y)*ty;
            const double dy=(body.y-center.y)*tx-(body.x-center.x)*ty;
            const double dz=body.z+target.hop-center.z;
            const double radius=explosive?.95:(wand?.72:.80);
            const double hitRange=.5*target.build.length*MiniScale(target)+radius;
            const double angle=target.heading-yaw;
            const double speed=(target.reverse?-1.:1.)*target.speed;
            const double relative=shot.speed-speed*std::cos(angle);
            const double eta=std::abs(relative)>.1?dx/relative:1.;
            if (eta>0. && eta<=.68 && std::abs(dx)>hitRange && std::abs(dz)<4. &&
                (tracking || std::abs(dy+speed*std::sin(angle)*eta)<Margin(target)+radius+.55))
                Warn(shot,j);
            if (explosive && shot.speed==0 && shot.life<=.62 &&
                std::hypot(dx,dy)<=PineappleRadius) Warn(shot,j);
            if (std::abs(dx)>hitRange || std::abs(dy)>Margin(target)+radius ||
                std::abs(dz)>(wand?1.18:1.03)) continue;
            if (wand) {
                Car& source = cars[owner];
                const double gap = target.distance - source.distance;
                if (gap > 0 && gap <= 55.0 && target.invincible <= 0 && target.shield <= 0 &&
                    target.buddha<=0. && target.grounded && source.grounded &&
                    !(Selected(humanMask_,j) && god)) {
                    std::swap(source.distance, target.distance);
                    std::swap(source.lateral, target.lateral);
                    PlaceOnGround(owner); PlaceOnGround(j);
                    source.invincible = target.invincible = 1.2;
                    source.swap = target.swap = .70;
                    source.partner = j;
                    target.partner = owner;
                    source.confirm = .55;
                    target.impact = .40;
                    target.coins=std::max(0,target.coins-3);
                    if (target.gear>1) {
                        target.gear-=1;
                        target.recommended=target.gear;
                        target.speed=std::min(target.speed,.74*Limit(target,target.gear));
                        drivers_[j].recovering=true;
                    }
                    source.draft=target.draft=0.;
                    Contain(owner);
                    Contain(j);
                    Emit(Cue::Swap, owner, Item::Varita, j);
                    Contacts();
                    Rank();
                }
            } else if (!explosive) {
                Hit(j, owner, shot.item, tracking ? 1.0 : 0.93);
            } else {
                detonate=true;
                struck=j;
            }
            shot.life = 0;
            break;
        }
        if (detonate) {
            events.push_back({Cue::Explosion, owner, Item::Pina, shot.distance, shot.lateral,struck,
                              shot.airborne?std::max(0.,center.z-Sample(shot.distance).z):0.});
            for (int j = 0; j < Drivers; ++j) {
                if (cars[j].finished || j==owner || std::abs(Gap(cars[j].distance,shot.distance))>10.) continue;
                const Pose p=CarPose(j);
                const double dx=p.x-center.x, dy=p.y-center.y, dz=p.z+cars[j].hop-center.z;
                if (j==struck || dx*dx+dy*dy+dz*dz <= PineappleRadius*PineappleRadius)
                    Hit(j,owner,Item::Pina,1.06);
            }
        }
    }
    shots.erase(std::remove_if(shots.begin(), shots.end(),
        [](const Shot& p) { return p.life <= 0; }), shots.end());
}
} // namespace pk
