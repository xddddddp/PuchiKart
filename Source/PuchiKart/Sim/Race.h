#pragma once

// Pure C++17. Signs follow the track: positive lateral and yaw
// point to the driver's right. Distances in metres, angles in radians, time in s.
#include <array>
#include <cstdint>
#include <vector>

namespace pk {
constexpr int Drivers = 8;
constexpr int Laps = 3;
enum class PickupKind { Box, Pad, Coin };
enum class Item { None, Burrito, CatBurger, Gorra, Pizza, Gorro, Pina, Varita, Escoba, Pesos };
enum class Cue { Go, Shift, Error, Drift, Boost, Pickup, Coin, Launch, Hit, Explosion, Swap, Lap, Finish,
                 Contact = 13, Penalty = 14 };
const char* ItemName(Item item);

struct Build {
    bool bike = false;
    double acceleration = 5, speed = 5, weight = 5, grip = 5, invincibility = 5, miniTurbo = 5;
    double length = 0, width = 0; // Scaled bumper-to-bumper dimensions, metres.
};
struct Input {
    double throttle = 0, brake = 0, steer = 0;
    bool drift = false, shiftUp = false, shiftDown = false, use = false, back = false;
};
struct Pose {
    double x = 0, y = 0, z = 0, yaw = 0, pitch = 0, halfWidth = 0;
};
struct Car {
    // distance counts every lap and is negative on the start grid.
    double distance = 0, lateral = 0, speed = 0, steer = 0, yaw = 0, lean = 0;
    double boost = 0, shield = 0, stun = 0, driftCharge = 0, finishTime = 0;
    int gear = 1, recommended = 1, place = 1, lap = 1, coins = 0, uses = 0;
    bool drifting = false, finished = false, reverse = false;
    Item item = Item::None;
    Build build;
    double invincible = 0, rpm = 0, slip = 0;
    double impact = 0, cast = 0, confirm = 0, swap = 0, penalty = 0, kick = 0;
    int partner = -1;
    Item thrown = Item::None;
};
struct Pickup {
    PickupKind kind = PickupKind::Box;
    double distance = 0, lateral = 0, cooldown = 0;
    int padLap = 1;
};
struct Shot {
    Item item = Item::None;
    int owner = -1;
    double distance = 0, lateral = 0, life = 0;
    double speed = 0, lateralSpeed = 0;
    int target = -1;
    double age = 0;
};
struct Event {
    Cue cue;
    int car;
    Item item;
    double distance, lateral;
    int other = -1;
};

// The draw policy is testable without a running simulation. Weight 0 excludes
// an item. Index by static_cast<int>(Item), index 0 always remains zero.
struct DrawContext {
    int place = 1, lap = 1;
    double sustainedPlace = 1, gapSeconds = 0, stalling = 0;
    Item previous = Item::None;
};
using Weights = std::array<double, 10>;
Weights ItemWeights(const DrawContext& context);

class Race {
public:
    std::array<Car, Drivers> cars{};
    std::vector<Event> events;
    std::vector<Pickup> pickups;
    std::vector<Shot> shots;
    double length = 0, countdown = 0, time = 0;
    bool done = false, autoShift = false, god = false, autopilot = false;

    void Clear();
    void AddPoint(double x, double y, double z, double halfWidth);
    void AddPickup(PickupKind kind, double fraction, double lateralFraction);
    // Takes CSV contents, never paths. Null or empty pickup data is permitted.
    bool LoadCsv(const char* routeUtf8, const char* itemsUtf8 = nullptr);
    bool Start(const std::array<Build, Drivers>& builds, std::uint32_t seed);
    // Pass shift/use as press edges. They survive render frames shorter than a tick.
    void Step(double dt, const Input& input);
    Pose Sample(double distance, double lateral = 0) const;
    void Give(int car, Item item);
    void ResetCar(int car);
    DrawContext DrawState(int car) const;

private:
    struct Point { double x, y, z, width, s = 0, yaw = 0, pitch = 0, curvature = 0; };
    struct Driver {
        double shiftDelay = 0, warnDelay = 0, driftSide = 0, boostPower = 0;
        double speedCapDelay = 0, pickupDelay = 0, bumper = 0, useDelay = 0;
        double lastPad = -1000;
        double reverseHold = 0, reclaimAfter = -1000;
        double gearHold = 0, shiftTrend = 0, spam = 0, driftDelay = 0;
        std::array<double, Drivers> contactDelay{};
        std::array<bool, Drivers> touching{};
        double sustainedPlace = 1, stalling = 0;
        double aiDelay = 0, aiUseDelay = 0, aiLane = 0, aiSkill = 1;
        Item previous = Item::None;
        std::uint32_t drawSeed = 1, brainSeed = 1;
        Input ai;
    };
    std::vector<Point> points_;
    std::vector<Pickup> layout_;
    std::array<Driver, Drivers> drivers_{};
    double remainder_ = 0;
    Input pending_;
    bool ready_ = false;
    int finishCount_ = 0;
    bool PrepareTrack();
    double Wrap(double s) const;
    double Gap(double s1, double s2) const;
    Point Interpolate(double s) const;
    double SafeSpeed(const Car& c) const;
    double Limit(const Car& c, int gear) const;
    Input Think(int i, double targetSpeed);
    void Tick(const Input& input);
    void Drive(int i, const Input& input, double targetSpeed);
    void Contain(int i);
    void Contacts();
    void Rank();
    void Collect(int i);
    Item Draw(int i);
    void Use(int i, bool back);
    int Ahead(int i) const;
    void Boost(int i, double duration, double power, Item item);
    bool Hit(int i, int source, Item item, double strength);
    void UpdateShots();
    void Emit(Cue cue, int i, Item item = Item::None, int other = -1);
};
} // namespace pk
