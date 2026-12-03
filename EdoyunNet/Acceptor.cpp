#include "Acceptor.h"
#include "EventLoop.h"
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <unistd.h>
Acceptor::Acceptor(EventLoop* eventloop) : loop_(eventloop), tcp_socket_(new TcpSocket())
{
}

Acceptor::~Acceptor()
{
    this->Close();
}

int Acceptor::Listen(std::string ip, uint16_t port)
{
    this->Close();
    int const fd{this->tcp_socket_->Create()};
    if (fd < 0)
    {
        std::printf("Socket error %d msg:%s\r\n", errno, std::strerror(errno));
        return -1;
    }
    SocketUtil::SetNonBlock(fd);
    SocketUtil::SetReuseAddr(fd);
    SocketUtil::SetReusePort(fd);

    if (!tcp_socket_->Bind(ip, port))
    {
        std::printf("Bind error %d msg:%s\r\n", errno, std::strerror(errno));
        this->Close();
        return -1;
    }

    if (!tcp_socket_->Listen(1024))
    {
        std::printf("Listen error %d\r\n", errno);
        this->Close();
        return -2;
    }

    this->channelPtr_.reset(new Channel{fd});
    channelPtr_->SetReadCallback([this]() { this->OnAccept(); });
    channelPtr_->EnableReading();
    loop_->UpdateChannel(channelPtr_);
    return 0;
}

void Acceptor::Close()
{
    if (this->channelPtr_)
    {
        this->loop_->RemoveChannel(this->channelPtr_);
        this->channelPtr_.reset();
    }
    this->tcp_socket_->Close();
}

void Acceptor::OnAccept()
{
    int const fd{this->tcp_socket_->Accept()};
    if (fd >= 0)
    {
        if (new_connectCb_)
        {
            new_connectCb_(fd);
        }
        else
        {
            ::close(fd);
        }
    }
}
