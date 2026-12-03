#include "TcpServer.h"
#include "Acceptor.h"
#include "EventLoop.h"

TcpServer::TcpServer(EventLoop* eventloop)
    : loop_(eventloop), port_(0), acceptor_(new Acceptor(eventloop))
{
    acceptor_->SetNewConnectCallback([this](int fd) {
        TcpConnection::Ptr conn = this->OnConnect(fd);
        if (conn && !conn->IsClosed())
        {
            conn->SetDisConnectCallback([this](TcpConnection::Ptr conn) {
                int fd = conn->GetSocket();
                this->RemoveConnection(fd);
            });
            this->AddConnection(fd, conn);
            conn->StartEvents();
        }
    });
}

TcpServer::~TcpServer()
{
    Stop();
}

bool TcpServer::Start(std::string ip, uint16_t port)
{
    Stop();
    if (!is_started_)
    {
        int ret = acceptor_->Listen(ip, port);
        printf("TcpServer::Start ret=%d\r\n", ret);
        if (ret < 0)
        {
            return false;
        }
        port_ = port;
        ip_ = ip;
        is_started_ = true;
    }
    return true;
}

void TcpServer::Stop()
{
    if (is_started_)
    {
        this->acceptor_->Close();
        decltype(this->connects_) connections{};
        {
            const std::lock_guard<std::mutex> lock{this->m_connectionsMutex};
            connections.swap(this->connects_);
        }
        for (auto const& entry : connections)
        {
            entry.second->DisConnect();
        }
        is_started_ = false;
    }
}

TcpConnection::Ptr TcpServer::OnConnect(int fd)
{
    return std::make_shared<TcpConnection>(loop_->GetTaskScheduler().get(), fd);
}

void TcpServer::AddConnection(int fd, TcpConnection::Ptr conn)
{
    const std::lock_guard<std::mutex> lock{this->m_connectionsMutex};
    this->connects_.emplace(fd, conn);
}

void TcpServer::RemoveConnection(int fd)
{
    const std::lock_guard<std::mutex> lock{this->m_connectionsMutex};
    this->connects_.erase(fd);
}
