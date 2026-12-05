#include "LoginServer.h"
#include "ServerMain.h"

int main(int argc, char** argv)
{
    return RunServer(argc, argv, "LoginSvr", 1, &ServerConfig::login,
                     [](EventLoop* loop, const ServerConfig& config) {
                         return LoginServer::Create(loop, config);
                     });
}
