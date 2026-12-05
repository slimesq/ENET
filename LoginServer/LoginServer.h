#ifndef ENET_LOGIN_SERVER_H
#define ENET_LOGIN_SERVER_H

#include "ServerConfig.h"
#include "../EdoyunNet/TcpServer.h"

class LoginServer : public TcpServer
{
public:
    static std::shared_ptr<LoginServer> Create(EventLoop* eventloop, const ServerConfig& config);
    ~LoginServer();
    bool Start(std::string ip, std::uint16_t port) override;
    void Stop() override;

private:
    LoginServer(EventLoop* eventloop, const ServerConfig& config);
    TcpConnection::Ptr OnConnect(int socket) override;

    EventLoop* loop_;
    const ServerEndpoint load_endpoint_;
    const std::string advertise_ip_;
    const ServerEndpoint signal_endpoint_;
    const std::string mysql_options_path_;
    TimerId report_timer_{0};
};

#endif
