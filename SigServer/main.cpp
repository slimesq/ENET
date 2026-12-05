#include "SigServer.h"
#include "ServerMain.h"

int main(int argc, char** argv)
{
    return RunServer(argc, argv, "SigSvr", 1, &ServerConfig::signal,
                     [](EventLoop* loop, const ServerConfig&) {
                         return SigServer::Create(loop);
                     });
}
