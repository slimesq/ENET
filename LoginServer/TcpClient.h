#ifndef ENET_LOGIN_REPORT_CLIENT_H
#define ENET_LOGIN_REPORT_CLIENT_H

#include <cstddef>
#include "ServerConfig.h"
#include "define.h"

class TcpClient
{
public:
    TcpClient(const ServerEndpoint& destination, const ServerEndpoint& advertisedLogin);
    ~TcpClient();
    TcpClient(const TcpClient&) = delete;
    TcpClient& operator=(const TcpClient&) = delete;

    void Report();

private:
    void Connect();
    bool IsConnected();
    void Close();
    bool SampleMemoryUsage();

    const ServerEndpoint destination_;
    Monitor_body monitor_info_{};
    int sockfd_{-1};
    bool connecting_{false};
    std::size_t sent_{0};
};

#endif
