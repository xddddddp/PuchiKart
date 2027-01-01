#pragma once

#include "Series.h"
#include "PacketTransport.h"

namespace pk {

struct Grid {
    int map = 0;
    unsigned seed = 0;
    int pilots[Drivers]{};
    int cars[Drivers]{};
    int series=0,heat=0;
};

struct Frame {
    unsigned mask = 0;
    std::array<Input,Drivers> inputs{};
};

// Single-threaded TCP LAN or ordered external transport. Only the host commits ticks. Every participant,
// including the host, uses the very same quantized commands in StepPlayers.
// Poll once per render frame, including on the scoreboard. SetReady is the
// driver's lobby vote. Ready acknowledges actual map load after Start.
// While Running, Submit once then drain Next at 60 Hz. EndRace acknowledges
// the final tick and lets the host reopen the room without dropping links.
class Network {
public:
    Network() = default;
    ~Network();
    Network(const Network&) = delete;
    Network& operator=(const Network&) = delete;
    bool Host(int port);
    bool Join(const char* ipv4,int port);
    bool OpenOnline(PacketTransport& transport);
    void Poll(double dt,int pilot,int vehicle,int map=0,int series=0);
    bool SetReady(bool value);
    bool LocalReady() const;
    bool Occupied(int slot) const;
    bool IsReady(int slot) const;
    bool CanStart() const;
    bool Start(Grid grid);
    const Grid& Setup() const;
    void Ready();
    void Submit(const Input& input);
    bool Next(Frame& frame);
    void EndRace(const Standings& scores=Standings{});
    const Standings& Scores() const;
    bool ScoresReady() const;
    void Close();
    bool Active() const;
    bool Server() const;
    bool Started() const;
    bool Running() const;
    int Slot() const;
    int Count() const;
    const char* Error() const;

private:
    struct State;
    State* state_ = nullptr;
    const char* error_ = "";
    bool Open(int port, const char* ipv4);
    bool Fail(const char* error);
};
} // namespace pk
