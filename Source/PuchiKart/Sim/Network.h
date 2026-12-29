#pragma once

#include "Race.h"
#include "PacketTransport.h"

namespace pk {

struct Grid {
    int map = 0;
    unsigned seed = 0;
    int pilots[Drivers]{};
    int cars[Drivers]{};
};

struct Frame {
    unsigned mask = 0;
    std::array<Input,Drivers> inputs{};
};

// Single-threaded TCP LAN or ordered external transport. Only the host commits ticks. Every participant,
// including the host, uses the very same quantized commands in StepPlayers.
// Call Poll once each render frame. When Started changes, load Setup and call
// Ready. When Running, call Submit once, then drain Next at 1/60 s per frame.
class Network {
public:
    Network() = default;
    ~Network();
    Network(const Network&) = delete;
    Network& operator=(const Network&) = delete;
    bool Host(int port);
    bool Join(const char* ipv4,int port);
    bool OpenOnline(PacketTransport& transport);
    void Poll(double dt,int pilot,int vehicle);
    bool Start(Grid grid);
    const Grid& Setup() const;
    void Ready();
    void Submit(const Input& input);
    bool Next(Frame& frame);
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
