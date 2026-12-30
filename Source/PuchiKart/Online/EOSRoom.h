#pragma once

#include "../Sim/PacketTransport.h"
#include <memory>
#include <string>

namespace pk {
struct EOSConfig {
    std::string product,sandbox,deployment,client,secret,cache;
    bool forceRelay=false;
};

// EOS owns authentication and encrypted, reliable P2P delivery. Invitations
// carry the host PUID and a fresh 128-bit socket name. Sessions are InviteOnly
// and are never advertised to searches. No Epic Account Services are needed.
class EOSRoom final : public PacketTransport {
public:
    EOSRoom();
    ~EOSRoom();
    bool Begin(const EOSConfig& config,const std::string& invitation,const std::string& freshSocket);
    void Tick(double dt);
    void Stop();
    bool Ready() const;
    bool Pending() const;
    const std::string& Error() const;
    const std::string& Invitation() const;
    const std::string& UserId() const;
    bool Hosting() const override;
    int Accept() override;
    int HostLink() const override;
    int Send(int link,const unsigned char* data,int size) override;
    int Receive(int link,unsigned char* data,int capacity) override;
    void CloseLink(int link) override;
    void Seal() override;
    void Reopen() override;
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
}
