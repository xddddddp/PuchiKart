#pragma once

// Pure C++17. Signs follow the track: positive lateral and yaw
// point to the driver's right. Distances in metres, angles in radians, time in s.
#include <array>
#include <cstdint>
#include <vector>
#include "Surface.h"

namespace pk {
constexpr int Drivers = 8;
constexpr int Laps = 3;
constexpr int EngineClass = 150;
constexpr double GearKmh[] = {0., 50., 90., 135., 180.};
constexpr double LaunchWindow = 1.40; // Seconds remaining. The lower bound is exclusive at 1.
constexpr double PineappleRadius = 3.2;
constexpr double RouletteDuration = .85;
constexpr double DismountDelay = .85;
constexpr double MiniDuration = 3.5;
constexpr double PillCooldown = 27.;
constexpr int PilotCount = 23;
constexpr int VehicleCount = 9;
constexpr int TrackCount = 12;
constexpr double RunOverDuration = 1.15;
enum class PickupKind { Box, Pad, Coin };
enum class Item { None, Burrito, CatBurger, Gorra, Pizza, Gorro, Pina, Varita, Escoba, Pesos, Pill, Torta, Buddha };
constexpr int ItemCount = static_cast<int>(Item::Buddha) + 1;
constexpr double BuddhaDuration = 4.;
constexpr double FaceSeconds[4] = {5., 4., 3., 1.}; // joy, calm, sadness, anger
enum class Cue { Go, Shift, Error, Drift, Boost, Pickup, Coin, Launch, Hit, Explosion, Swap, Lap, Finish,
                 Contact = 13, Penalty = 14, StartBoost = 15, StartStall = 16,
                 EngineBrake = 17, Dismount = 18, RunOver = 19, Warning = 20 };
const char* ItemName(Item item);

struct Build {
    bool bike = false;
    double acceleration = 5, speed = 5, weight = 5, grip = 5, invincibility = 5, miniTurbo = 5;
    double length = 0, width = 0; // Scaled bumper-to-bumper dimensions, metres.
    bool glider = false;
};
// Apply driver-specific stat changes without changing seats or body dimensions.
Build TuneBuild(Build base, int pilot, int vehicle);
struct Input {
    double throttle = 0, brake = 0, steer = 0;
    bool drift = false, shiftUp = false, shiftDown = false, use = false, back = false;
    bool recover = false, assisted = false, emote = false;
};
struct Pose {
    double x = 0, y = 0, z = 0, yaw = 0, pitch = 0, halfWidth = 0;
};
struct FaceTimer {
    int face = -1; // Index in the four-view HUD atlas.
    double left = 0;
};
struct Car {
    // distance counts every lap and is negative on the start grid.
    double distance = 0, lateral = 0, speed = 0, steer = 0, yaw = 0, lean = 0;
    double boost = 0, shield = 0, stun = 0, driftCharge = 0, finishTime = 0;
    int gear = 1, recommended = 1, place = 1, lap = 1, coins = 0, uses = 0;
    bool drifting = false, finished = false, reverse = false;
    Item item = Item::None;
    Item reserve = Item::None, boostItem = Item::None;
    int reserveUses = 0;
    FaceTimer face{}, reserveFace{};
    double buddha = 0;
    int activeFace = -1;
    double roulette = 0, mini = 0, stall = 0, engineBrake = 0, startBoost = 0;
    int rouletteSlot = -1; // 0 = active slot, 1 = reserve. -1 when not spinning.
    double finishAge = 0, danceDistance = 0, danceLateral = 0, runOver = 0;
    bool dismounted = false, dnf = false;
    // Hop is metres above the road. Spin is a mesh-only offset in radians.
    // The chase camera follows the road, never this transient body rotation.
    double stick = 0, hop = 0, driftBlend = 0, hitSpin = 0, contactSide = 0;
    // Airflow, and visual chassis pose relative to the road, in m/rad.
    double draft = 0, springZ = 0, springRoll = 0, springPitch = 0;
    // Motion is in world space. Progress along the course is used for timing.
    double heading = 0, groundZ = 0, verticalSpeed = 0, gripBlend = 1;
    double wetness = 0; // Tyre water film, [0,1]. Independent of visual quality.
    double bodyZ = 0, bodyPitch = 0, compression = 0, airTime = 0;
    bool grounded = true, falling = false; // Committed fall, awaiting recovery.
    int surfaceKind = 1, recoveries = 0;
    Build build;
    double invincible = 0, rpm = 0, slip = 0;
    double impact = 0, cast = 0, confirm = 0, swap = 0, penalty = 0, kick = 0;
    int partner = -1;
    Item thrown = Item::None;
};
double MiniScale(const Car& c);
struct Pickup {
    PickupKind kind = PickupKind::Box;
    double distance = 0, lateral = 0, cooldown = 0;
    int padLap = 1;
};
struct Traffic {
    int model = 0; // 0 cone, 1 car, 2 van, 3 truck, 4 rockfall
    double distance = 0, lateral = 0, speed = 0, length = 0, width = 0;
    double cooldown = 0; // Displaced cones respawn after this many seconds.
};
struct Shot {
    Item item = Item::None;
    int owner = -1;
    double distance = 0, lateral = 0, life = 0;
    double speed = 0, lateralSpeed = 0;
    int target = -1;
    double age = 0;
    unsigned warned = 0;
    double remaining = 0; // Metres until the flying sandwich reaches the leader.
    // The tangent is locked when the player aims. Route coordinates are only
    // a local query for the surface, edge contacts and the minimap.
    bool aimed = false, released = false;
    double bearing = 0, x = 0, y = 0, z = 0;
    double verticalSpeed = 0;
    bool airborne = false;
};
double TortaHeight(const Shot& shot);
struct Event {
    Cue cue;
    int car;
    Item item;
    double distance, lateral;
    int other = -1;
    double blastHeight = 0;
};

// The draw policy is testable without a running simulation. Weight 0 excludes
// an item. Index by static_cast<int>(Item), index 0 always remains zero.
struct DrawContext {
    int place = 1, lap = 1;
    double sustainedPlace = 1, gapSeconds = 0, stalling = 0;
    Item previous = Item::None;
    bool pillLocked = false;
    int coins = 0; // Includes a queued reward, for the second slot.
};
using Weights = std::array<double, ItemCount>;
Weights ItemWeights(const DrawContext& context);

class Race {
public:
    std::array<Car, Drivers> cars{};
    std::vector<Event> events;
    std::vector<Pickup> pickups;
    std::vector<Shot> shots;
    bool trafficEnabled = false; // Enable after LoadCsv, before Start.
    std::vector<Traffic> traffic;
    // The host seed fixes the landing spot and warning interval on every client.
    struct RockSlide {
        double progress=0., trigger=0., lane=0., roll=0.;
        double age=-1.; // seconds since release, collision begins at impact
        bool trafficHeld=false;
        static constexpr double FallSeconds=1.18, FragmentDelay=.18;
        double Elapsed(const Traffic& t) const { return age-(t.lateral<2.?FragmentDelay:0.); }
        bool Active() const { return age>=FallSeconds; }
    } rockSlide;
    bool chorros=false;
    struct TrainState {
        static constexpr int Cars=4;
        static constexpr double Spacing=18.25, Speed=21.;
        bool enabled=false;
        double lead=0.;
        // Seconds to front arrival at each crossing. Negative while passing.
        double eta[2]={}, clearIn[2]={};
        bool Warn(int index) const {return enabled && eta[index]<=3.5;}
        bool Closed(int index) const {return Warn(index) && eta[index]<=.16;}
    } train;
    double HazardAhead(double progress) const;
    double length = 0, countdown = 0, time = 0;
    int lapsToRun = Laps; // Change before Start for a shorter test or sprint.
    bool done = false, autoShift = false, god = false, autopilot = false;

    void Clear();
    void AddPoint(double x, double y, double z, double halfWidth);
    void AddPickup(PickupKind kind, double fraction, double lateralFraction);
    // Takes CSV contents, never paths. Null or empty pickup data is permitted.
    bool LoadCsv(const char* routeUtf8, const char* itemsUtf8 = nullptr);
    bool Start(const std::array<Build, Drivers>& builds, std::uint32_t seed);
    // Pass shift/use as press edges. They survive render frames shorter than a tick.
    void Step(double dt, const Input& input);
    // Each set bit selects a human pilot, with the same slot in the input
    // array. Others use AI. Pass the exact same mask and inputs on each peer.
    void StepPlayers(double dt, const std::array<Input, Drivers>& inputs, unsigned humanMask);
    SurfaceMap surfaces;
    int wetOverride = -1; // Offline A/B tests only. Gameplay derives conditions from the course.
    Pose CarPose(int i) const;
    Pose ShotPose(const Shot& shot) const;
    Pose Sample(double distance, double lateral = 0) const;
    // Queue up to two items. None clears both slots, for the development menu.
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
        double hopTime = 0, neutralTime = 0, reverseSteerTime = 0, driftAge = 0;
        double spinTime = 0, spinSign = 1, alertDelay = 0;
        double gridPress = 0, aiGridPress = 0, parkDistance = 0, parkLateral = 0;
        double crossDistance = 0, crossLateral = 0, crossSpeed = 0;
        double previousDistance = 0;
        double residual = 0, turnRate = 0, bodySlip = 0, safeDistance = 0;
        double terrainGrip = 1, terrainDrag = 0, stuck = 0, timeOutside = 0;
        double station = 0, lane = 0, rampTime = 0, rebound = 0, runUp = 0;
        double branchInput = 0; // Signed recent steering into optional forks.
        double scrape = 0, wallLoad = 0, shoveGuard = 0;
        double unverifiedTravel = 0, airborneStart = 0;
        bool missed = false;
        double pace = 1, springVelocity = 0, railDelay = 0;
        bool recovering = false;
        bool pressedEarly = false;
        bool driftLatch = false;
        std::array<double, Drivers> contactDelay{};
        double crossingWarning=0., gateContactDelay=0.;
        unsigned swept = 0; // Victims already struck in this activation.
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
    double remainder_ = 0, pillTimer_ = 0;
    std::array<Input, Drivers> pending_{};
    unsigned humanMask_ = 0, controlMask_ = 0;
    bool ready_ = false;
    int finishCount_ = 0;
    bool PrepareTrack();
    double Wrap(double s) const;
    double Gap(double s1, double s2) const;
    Point Interpolate(double s) const;
    double SafeSpeed(const Car& c) const;
    double Limit(const Car& c, int gear) const;
    Input Think(int i, double targetSpeed);
    void Advance(double dt, const std::array<Input, Drivers>& inputs,
        unsigned humans, unsigned controls);
    void Countdown();
    void Tick();
    void Coast(int i);
    void PostFinish();
    void Drive(int i, const Input& input, double targetSpeed);
    void Contain(int i);
    void PlaceOnGround(int i);
    void Travel(int i, bool player, double gas);
    void Support(int i, double gas);
    void Contacts();
    void Airflow();
    void Suspension(int i);
    void AdvanceTraffic();
    void TrainContacts();
    void TrafficContacts();
    void Knock(int i, Item item, double strength, double side);
    void Rank();
    void Collect(int i);
    Item Draw(int i);
    void Use(int i, bool back);
    void GuideBuddha(int i);
    void LandBuddha(int i);
    void SweepBuddha(int source, int victim);
    bool TraceShot(Shot& shot);
    int Ahead(int i) const;
    int Leader() const;
    void Boost(int i, double duration, double power, Item item);
    bool Hit(int i, int source, Item item, double strength);
    void Warn(Shot& shot, int victim);
    void UpdateShots();
    void Emit(Cue cue, int i, Item item = Item::None, int other = -1);
};
} // namespace pk
