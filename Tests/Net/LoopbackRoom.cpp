#include "TwoHeats.h"
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <thread>
#ifndef PK_LOOPBACK_TEST
#error Use -DPK_LOOPBACK_TEST to bind only 127.0.0.1.
#endif

int main(int argc,char** argv) {
    if(argc!=3 || (std::strcmp(argv[1],"host") && std::strcmp(argv[1],"join"))) {
        std::puts("LoopbackRoom host|join port");return 2;
    }
    const int port=std::atoi(argv[2]);
    pk::Network net;
    if(!(std::strcmp(argv[1],"host")==0?net.Host(port):net.Join("127.0.0.1",port))) {
        std::puts(net.Error());return 1;
    }
    TwoHeats probe;
    using Clock=std::chrono::steady_clock;
    const auto start=Clock::now();
    auto last=start;
    while(std::chrono::duration<double>(Clock::now()-start).count()<30.) {
        const auto now=Clock::now();
        const int status=probe.Step(net,std::chrono::duration<double>(now-last).count());
        if(status!=0)return status>0?0:1;
        last=now;
        std::this_thread::sleep_for(std::chrono::milliseconds(net.Server()?7:11));
    }
    std::puts("FAIL timeout");return 1;
}
