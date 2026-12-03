#ifndef ENET_TASK_SCHEDULER_H
#define ENET_TASK_SCHEDULER_H
#include <cstdint>
#include "Timer.h"
#include "Channel.h"
#include <atomic>

class TaskScheduler
{
public:
    TaskScheduler(int id = 1);
    virtual ~TaskScheduler();
    void Start();
    void Stop();
    TimerId AddTimer(TimerEvent const& event, uint32_t msec);
    void RemoveTimer(TimerId timerId);
    virtual void UpdateChannel(ChannelPtr channel) {};
    virtual void RemoveChannel(ChannelPtr& channel) {};
    virtual bool HandleEvent()
    {
        return false;
    }
    inline int GetId() const
    {
        return id_;
    }

private:
    int id_ = 0;
    TimerQueue timer_queue_;
    std::atomic_bool is_shutdown_;
};
#endif
