#ifndef _TCPCONNECTION_H_
#define _TCPCONNECTION_H_
#include "BufferReader.h"
#include "BufferWriter.h"
#include "Channel.h"
#include "TcpSocket.h"
#include "TaskScheduler.h"
#include <atomic>
#include <mutex>

class TcpConnection : public std::enable_shared_from_this<TcpConnection>
{
public:
    using Ptr = std::shared_ptr<TcpConnection>;
    using DisConnectCallback = std::function<void(std::shared_ptr<TcpConnection>)>;
    using CloseCallback = std::function<void(std::shared_ptr<TcpConnection>)>;
    using ReadCallback = std::function<bool(std::shared_ptr<TcpConnection>, BufferReader& buffer)>;
    TcpConnection(TaskScheduler* task_scheduler, int sockfd);
    virtual ~TcpConnection();

    inline TaskScheduler* GetTaskScheduler() const
    {
        return task_scheduler_;
    }
    inline void SetReadCallback(ReadCallback const& cb)
    {
        readCb_ = cb;
    }
    inline void SetCloseCallback(CloseCallback const& cb)
    {
        closeCb_ = cb;
    }
    inline bool IsClosed() const
    {
        return is_closed_;
    }
    inline int GetSocket() const
    {
        return channel_->GetSocket();
    }

    void Send(std::shared_ptr<char> data, uint32_t size);
    void Send(char const* data, uint32_t size);
    void DisConnect();

protected:
    virtual void HandleRead();
    virtual void HandleWrite();
    virtual void HandleClose();
    virtual void HandleError();

protected:
    friend class TcpServer;
    std::atomic_bool is_closed_{false};
    TaskScheduler* task_scheduler_;
    void SetDisConnectCallback(DisConnectCallback const& cb)
    {
        disconnectCb_ = cb;
    }
    std::unique_ptr<BufferReader> read_buffer_;
    std::unique_ptr<BufferWriter> write_buffer_;

private:
    void StartEvents();
    void Close();
    std::mutex mutex_;
    bool m_eventsStarted{false};
    std::shared_ptr<Channel> channel_ = nullptr;
    DisConnectCallback disconnectCb_;
    CloseCallback closeCb_;
    ReadCallback readCb_;
};
#endif
