#ifndef ENET_SERVER_CONFIG_H
#define ENET_SERVER_CONFIG_H

#include <cstdint>
#include <string>

struct ServerEndpoint
{
    std::string ip;
    std::uint16_t port;
};

struct ServerConfig
{
    ServerEndpoint load;
    ServerEndpoint login;
    ServerEndpoint signal;
    ServerEndpoint rtmp;
    std::string loginAdvertiseIp;
    std::string signalAdvertiseIp;
    std::string loginLoadIp;
    std::string mysqlOptionsPath;

    static ServerConfig Load(const std::string& path);
};

#endif
