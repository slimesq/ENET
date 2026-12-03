#include "LoadBanceServer.h"
#include "LoadBanceConnection.h"
#include "../EdoyunNet/EventLoop.h"
#include <algorithm>

std::shared_ptr<LoadBanceServer> LoadBanceServer::Create(EventLoop* eventloop)
{
    std::shared_ptr<LoadBanceServer> server(new LoadBanceServer(eventloop));
    return server;
}

LoadBanceServer::LoadBanceServer(EventLoop* eventloop) : TcpServer(eventloop), loop_(eventloop)
{
}

LoadBanceServer::~LoadBanceServer() = default;

TcpConnection::Ptr LoadBanceServer::OnConnect(int socket)
{
    return std::make_shared<LoadBanceConnection>(
        shared_from_this(), loop_->GetTaskScheduler().get(), socket);
}

void LoadBanceServer::UpdateMonitor(int _fd, Monitor_body const& _info)
{
    const std::lock_guard<std::mutex> lock{this->mutex_};
    this->monitorInfos_.insert_or_assign(_fd, _info);
}

void LoadBanceServer::RemoveMonitor(int _fd)
{
    const std::lock_guard<std::mutex> lock{this->mutex_};
    this->monitorInfos_.erase(_fd);
}

std::optional<Monitor_body> LoadBanceServer::GetMonitorInfo()
{
    const std::lock_guard<std::mutex> lock{this->mutex_};
    auto const selected{std::min_element(this->monitorInfos_.begin(),
                                         this->monitorInfos_.end(), CmpByValue{})};
    if (selected == this->monitorInfos_.end())
    {
        return std::nullopt;
    }
    return selected->second;
}
