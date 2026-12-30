#pragma once

namespace pk {
// Ordered byte links. The owner ticks its service before Network::Poll and
// keeps this object alive until Network::Close. Zero means no data or capacity
// yet, negative means a closed link. Handles are never reused within a room.
class PacketTransport {
public:
    virtual ~PacketTransport() = default;
    virtual bool Hosting() const = 0;
    virtual int Accept() = 0;
    virtual int HostLink() const = 0;
    virtual int Send(int link, const unsigned char* data, int size) = 0;
    virtual int Receive(int link, unsigned char* data, int capacity) = 0;
    virtual void CloseLink(int link) = 0;
    virtual void Seal() = 0;
    virtual void Reopen() = 0; // Same room and links, between heats.
};
}
