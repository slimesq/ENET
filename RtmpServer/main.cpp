#include "RtmpServer.h"
#include "ServerMain.h"

int main(int argc, char** argv)
{
    return RunServer(argc, argv, "RtmpSvr", 2, &ServerConfig::rtmp,
                     [](EventLoop* loop, const ServerConfig&) {
                         auto server{RtmpServer::Create(loop)};
                         server->SetChunkSize(60000);
                         server->SetEventCallback([](std::string type, std::string stream_path) {
                             std::cout << "[Event]" << type << ",stream_path" << stream_path << '\n';
                         });
                         return server;
                     });
}
