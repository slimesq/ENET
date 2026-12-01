#include "LoadBanceConnection.h"
#include <chrono>
#include <cstring>

#define TIMEOUT 60

LoadBanceConnection::LoadBanceConnection(std::shared_ptr<LoadBanceServer> loadbance_server,
                                         TaskScheduler* task_scheduler,
                                         int sockfd)
    : TcpConnection{task_scheduler, sockfd}, loadbance_server_{loadbance_server}
{
    this->SetReadCallback([this](std::shared_ptr<TcpConnection> conn, BufferReader& buffer) {
        return this->OnRead(buffer);
    });
}

LoadBanceConnection::~LoadBanceConnection()
{
    if (auto const server{this->loadbance_server_.lock()})
    {
        // 基类析构关闭 socket 前移除记录，避免 fd 复用时删到新连接的上报。
        server->RemoveMonitor(this->GetSocket());
    }
}

bool LoadBanceConnection::OnRead(BufferReader& buffer)
{
    while (buffer.ReadableBytes() > 0)
    {
        auto const before{buffer.ReadableBytes()};
        this->HandleMessage(buffer);
        if (buffer.ReadableBytes() == before)
        {
            break;
        }
    }
    return true;
}

bool LoadBanceConnection::IsTimeout(uint64_t timestamp)  //true就是超时
{
    //获取当前时间
    auto now = std::chrono::system_clock::now();
    auto nowTimestamp =
        std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch()).count();

    //计算差值
    auto const current{static_cast<uint64_t>(nowTimestamp)};
    return (current < timestamp ? timestamp - current : current - timestamp) > TIMEOUT;
}

void LoadBanceConnection::HandleMessage(BufferReader& buffer)
{
    if (buffer.ReadableBytes() < sizeof(packet_head))
    {
        return;
    }
    packet_head* head = (packet_head*)buffer.Peek();
    if (buffer.ReadableBytes() < head->len)
    {
        return;
    }

    switch (head->cmd)
    {
        case Login:
            HnadleLogin(buffer);
            break;
        case Minotor:
            if (head->len >= sizeof(Monitor_body))
            {
                this->HandleMinoterInfo(buffer);
            }
            break;
        default:
            printf("cmd error\n");
            break;
    }
    buffer.Retrieve(head->len);
}

void LoadBanceConnection::HnadleLogin(BufferReader& buffer)
{
    LoginReply reply{};
    reply.cmd = ERROR;
    auto const* info{reinterpret_cast<Login_Info const*>(buffer.Peek())};
    if (this->IsTimeout(info->timestamp))
    {
        printf("IsTimeout\n");
    }
    else if (auto const server{this->loadbance_server_.lock()})
    {
        if (auto const monitor{server->GetMonitorInfo()})
        {
            reply.cmd = Login;
            reply.ip = monitor->ip;
            reply.port = monitor->port;
        }
    }
    else
    {
        printf("!server\n");
    }
    this->Send(reinterpret_cast<char const*>(&reply), reply.len);
}

void LoadBanceConnection::HandleMinoterInfo(BufferReader& buffer)
{
    if (auto const server{this->loadbance_server_.lock()})
    {
        Monitor_body body{};
        std::memcpy(&body, buffer.Peek(), sizeof(body));
        server->UpdateMonitor(this->GetSocket(), body);
    }
}
