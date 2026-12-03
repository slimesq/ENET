#include "TcpConnection.h"
#include <cerrno>
#include <unistd.h>
#include "Channel.h"

TcpConnection::TcpConnection(TaskScheduler* task_scheduler, int sockfd)
    : task_scheduler_(task_scheduler),
      read_buffer_(new BufferReader()),
      write_buffer_(new BufferWriter(500)),
      channel_(new Channel(sockfd))
{
    channel_->SetReadCallback([this]() { this->HandleRead(); });
    channel_->SetWriteCallback([this]() { this->HandleWrite(); });
    channel_->SetCloseCallback([this]() { this->HandleClose(); });
    channel_->SetErrorCallback([this]() { this->HandleError(); });

    //设置套接字属性
    SocketUtil::SetNonBlock(sockfd);
    SocketUtil::SetSendBufSize(sockfd, 100 * 1024);
    SocketUtil::SetKeepAlive(sockfd);
}

void TcpConnection::StartEvents()
{
    const std::lock_guard<std::mutex> lock{this->mutex_};
    if (this->is_closed_)
    {
        return;
    }
    this->channel_->Tie(this->weak_from_this());
    this->channel_->EnableReading();
    this->m_eventsStarted = true;
    this->task_scheduler_->UpdateChannel(this->channel_);
}

TcpConnection::~TcpConnection()
{
    int const fd{this->channel_->GetSocket()};
    if (fd >= 0)
    {
        ::close(fd);
    }
}

void TcpConnection::Send(std::shared_ptr<char> data, uint32_t size)
{
    {
        const std::lock_guard<std::mutex> lock{this->mutex_};
        if (this->is_closed_)
        {
            return;
        }
        this->write_buffer_->Append(data, size);
    }
    this->HandleWrite();
}

void TcpConnection::Send(char const* data, uint32_t size)
{
    {
        const std::lock_guard<std::mutex> lock{this->mutex_};
        if (this->is_closed_)
        {
            return;
        }
        this->write_buffer_->Append(data, size);
    }
    this->HandleWrite();
}

void TcpConnection::DisConnect()
{
    auto const connection{this->weak_from_this().lock()};
    const std::lock_guard<std::mutex> lock{this->mutex_};
    this->Close();
}

void TcpConnection::HandleRead()
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (is_closed_)
        {
            return;
        }
        int ret = read_buffer_->Read(channel_->GetSocket());
        if (ret < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR))
        {
            return;
        }
        if (ret <= 0)
        {
            this->Close();
            return;
        }  //这个锁会释放掉
    }
    if (readCb_)
    {
        bool ret = readCb_(shared_from_this(), *read_buffer_);
        if (!ret)
        {
            std::lock_guard<std::mutex> lock(mutex_);
            this->Close();
        }
    }
}

void TcpConnection::HandleWrite()
{
    // 断开回调可能移除服务器持有的连接，先保留连接再加锁。
    auto const connection{this->weak_from_this().lock()};
    const std::unique_lock<std::mutex> lock{this->mutex_, std::try_to_lock};
    if (!lock.owns_lock() || this->is_closed_)
    {
        return;
    }
    int const ret{this->write_buffer_->Send(this->channel_->GetSocket())};
    if (ret < 0)
    {
        this->Close();
        return;
    }

    const bool needsWriting{!this->write_buffer_->IsEmpty()};
    if (needsWriting == this->channel_->IsWriting())
    {
        return;
    }
    if (needsWriting)
    {
        this->channel_->EnableWriting();
    }
    else
    {
        this->channel_->DisableWriting();
    }
    if (this->m_eventsStarted)
    {
        this->task_scheduler_->UpdateChannel(this->channel_);
    }
}

void TcpConnection::HandleClose()
{
    std::lock_guard<std::mutex> lock(mutex_);
    this->Close();
}

void TcpConnection::HandleError()
{
    std::lock_guard<std::mutex> lock(mutex_);
    this->Close();
}

void TcpConnection::Close()
{
    if (!is_closed_)
    {
        is_closed_ = true;
        task_scheduler_->RemoveChannel(channel_);
        if (closeCb_)
        {
            closeCb_(shared_from_this());
        }
        if (disconnectCb_)
        {
            disconnectCb_(shared_from_this());
        }
    }
}
