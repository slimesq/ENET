#ifndef _CHANNEL_H_
#define _CHANNEL_H_
#include <cstdint>
#include <functional>
#include <memory>

// IN、PRI、OUT、ERR、HUP 的位值与 Linux epoll 中对应的 EPOLL* 常量一致。
// EpollTaskScheduler 在注册和分派事件时直接传递位掩码。
enum EventType
{
    EVENT_NONE = 0,  // 空掩码
    EVENT_IN = 1,
    EVENT_PRI = 2,
    EVENT_OUT = 4,
    EVENT_ERR = 8,
    EVENT_HUP = 16,
};

class Channel
{
public:
    typedef std::function<void()> EventCallback;
    Channel(int sockfd) : sockfd_(sockfd)
    {
    }

    ~Channel(){};

    inline void SetReadCallback(EventCallback const& cb)
    {
        read_callback_ = cb;
    }

    inline void SetWriteCallback(EventCallback const& cb)
    {
        write_callback_ = cb;
    }

    inline void SetCloseCallback(EventCallback const& cb)
    {
        close_callback_ = cb;
    }

    inline void SetErrorCallback(EventCallback const& cb)
    {
        error_callback_ = cb;
    }

    inline int GetSocket() const
    {
        return sockfd_;
    }

    inline int GetEvents() const
    {
        return events_;
    }
    inline void SetEvents(int events)
    {
        events_ = events;
    }

    inline void EnableReading()
    {
        events_ |= EVENT_IN;
    }

    inline void EnableWriting()
    {
        events_ |= EVENT_OUT;
    }

    inline void DisableReading()
    {
        events_ &= ~EVENT_IN;
    }

    inline void DisableWriting()
    {
        events_ &= ~EVENT_OUT;
    }

    inline bool IsNoneEvent() const
    {
        return events_ == EVENT_NONE;
    }
    inline bool IsWriting() const
    {
        return (events_ & EVENT_OUT) != 0;
    }
    inline bool IsReading() const
    {
        return (events_ & EVENT_IN) != 0;
    }

    void Tie(std::weak_ptr<void> const& _owner) noexcept
    {
        this->m_owner = _owner;
        this->m_tied = true;
    }

    void HandleEvent(int events)
    {
        // 一个事件可以依次触发多个回调，连接要存活到分派结束。
        auto const owner{this->m_owner.lock()};
        if (this->m_tied && !owner)
        {
            return;
        }

        if (events & (EVENT_PRI | EVENT_IN))
        {
            read_callback_();
        }

        if (events & EVENT_OUT)
        {
            write_callback_();
        }

        if (events & EVENT_HUP)
        {
            close_callback_();
            return;
        }

        if (events & (EVENT_ERR))
        {
            error_callback_();
        }
    }

private:
    friend class EpollTaskScheduler;
    std::uint64_t m_registrationId{0};
    std::weak_ptr<void> m_owner;
    bool m_tied{false};
    EventCallback read_callback_ = [] {};
    EventCallback write_callback_ = [] {};
    EventCallback close_callback_ = [] {};
    EventCallback error_callback_ = [] {};
    int sockfd_ = 0;
    int events_ = 0;
};

typedef std::shared_ptr<Channel> ChannelPtr;
#endif
