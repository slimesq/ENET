#include "LoadBanceServer.h"
#include "ServerMain.h"

int main(int argc, char** argv)
{
    return RunServer(argc, argv, "LoadBanceSvr", 1, &ServerConfig::load,
                     [](EventLoop* loop, const ServerConfig&) {
                         return LoadBanceServer::Create(loop);
                     });
}
