#include "TaskScheduler.h"

TaskScheduler::TaskScheduler(int id) : id_(id), is_shutdown_(false)
{
}

TaskScheduler::~TaskScheduler()
{
}

void TaskScheduler::Start()
{
    while (!is_shutdown_)
    {
        //处理定时事件
        this->timer_queue_.HandleTimerEvent();
        //处理IO事件
        this->HandleEvent();
    }
}

void TaskScheduler::Stop()
{
    is_shutdown_ = true;
}

TimerId TaskScheduler::AddTimer(TimerEvent const& event, uint32_t msec)
{
    return timer_queue_.AddTimer(event, msec);
}

void TaskScheduler::RemoveTimer(TimerId timerId)
{
    timer_queue_.RemoveTimer(timerId);
}
