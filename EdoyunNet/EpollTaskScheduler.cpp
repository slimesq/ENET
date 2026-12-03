#include "EpollTaskScheduler.h"
#include <sys/epoll.h>
#include <errno.h>
#include <iostream>
#include <unistd.h>

EpollTaskScheduler::EpollTaskScheduler(int id) : TaskScheduler(id)
{
    //创建epoll
    epollfd_ = epoll_create(1024);
}

EpollTaskScheduler::~EpollTaskScheduler()
{
    if (this->epollfd_ >= 0)
    {
        ::close(this->epollfd_);
    }
}

void EpollTaskScheduler::UpdateChannel(ChannelPtr _channel)
{
    if (_channel->IsNoneEvent())
    {
        this->RemoveChannel(_channel);
        return;
    }

    const std::lock_guard<std::mutex> lock{this->mutex_};
    auto const registered{this->channels_.find(_channel->m_registrationId)};
    if (registered != this->channels_.end() && registered->second == _channel)
    {
        this->Update(EPOLL_CTL_MOD, *_channel, registered->first);
        return;
    }

    // 每次注册使用独立的标识，已返回的旧事件不会匹配复用的 fd。
    auto const registrationId{++this->m_lastRegistrationId};
    auto const added{this->channels_.emplace(registrationId, _channel).first};
    if (this->Update(EPOLL_CTL_ADD, *_channel, registrationId))
    {
        _channel->m_registrationId = registrationId;
    }
    else
    {
        this->channels_.erase(added);
    }
}

void EpollTaskScheduler::RemoveChannel(ChannelPtr& _channel)
{
    const std::lock_guard<std::mutex> lock{this->mutex_};
    auto const registered{this->channels_.find(_channel->m_registrationId)};
    if (registered != this->channels_.end() && registered->second == _channel)
    {
        this->Update(EPOLL_CTL_DEL, *_channel, registered->first);
        this->channels_.erase(registered);
        _channel->m_registrationId = 0;
    }
}

bool EpollTaskScheduler::HandleEvent()
{
    epoll_event events[512]{};
    int num_events = -1;

    num_events = epoll_wait(epollfd_, events, 512, 0);
    if (num_events < 0)
    {
        if (errno != EINTR)
        {
            return false;
        }
    }
    for (int n = 0; n < num_events; n++)
    {
        auto const registrationId{events[n].data.u64};
        ChannelPtr channel;
        {
            const std::lock_guard<std::mutex> lock{this->mutex_};
            auto const registered{this->channels_.find(registrationId)};
            if (registered == this->channels_.end())
            {
                continue;
            }
            channel = registered->second;
        }
        channel->HandleEvent(events[n].events);
    }
    return true;
}

bool EpollTaskScheduler::Update(int _operation, Channel const& _channel,
                                std::uint64_t _registrationId) const
{
    epoll_event event{};
    event.data.u64 = _registrationId;
    event.events = _channel.GetEvents();
    if (::epoll_ctl(this->epollfd_, _operation, _channel.GetSocket(), &event) < 0)
    {
        std::cout << "修改epoll事件失败";
        return false;
    }
    return true;
}
