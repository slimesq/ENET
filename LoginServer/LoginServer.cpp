#include "LoginServer.h"
#include "../EdoyunNet/EventLoop.h"
#include "LoginConnection.h"
#include "TcpClient.h"

#include <fstream>
#include <stdexcept>

std::shared_ptr<LoginServer> LoginServer::Create(EventLoop* eventloop, const ServerConfig& config)
{
    return std::shared_ptr<LoginServer>(new LoginServer(eventloop, config));
}

LoginServer::LoginServer(EventLoop* eventloop, const ServerConfig& config)
    : TcpServer(eventloop),
      loop_(eventloop),
      load_endpoint_{config.loginLoadIp, config.load.port},
      advertise_ip_(config.loginAdvertiseIp),
      signal_endpoint_{config.signalAdvertiseIp, config.signal.port},
      mysql_options_path_(config.mysqlOptionsPath)
{
}

LoginServer::~LoginServer()
{
    this->Stop();
}

bool LoginServer::Start(std::string ip, std::uint16_t port)
{
    if (!std::ifstream(mysql_options_path_))
    {
        throw std::runtime_error("cannot open MySQL configuration file: " + mysql_options_path_);
    }
    if (!TcpServer::Start(ip, port))
    {
        return false;
    }

    auto client{std::make_shared<TcpClient>(load_endpoint_, ServerEndpoint{advertise_ip_, port})};
    client->Report();
    report_timer_ = loop_->AddTimer(
        [client]() {
            client->Report();
            return true;
        },
        1000);
    if (report_timer_ == 0)
    {
        this->Stop();
        return false;
    }
    return true;
}

void LoginServer::Stop()
{
    if (report_timer_ != 0)
    {
        loop_->RemoveTimer(report_timer_);
        report_timer_ = 0;
    }
    TcpServer::Stop();
}

TcpConnection::Ptr LoginServer::OnConnect(int socket)
{
    return std::make_shared<LoginConnection>(
        loop_->GetTaskScheduler().get(), socket, signal_endpoint_, mysql_options_path_);
}
