#include "Timer.h"

#include <exception>
#include <limits>

TimerId TimerQueue::AddTimer(TimerEvent const& _event, uint32_t _msec)
{
    auto const timePoint{this->GetTimeNow()};
    auto const timer{std::make_shared<Timer>(_event, _msec)};
    timer->SetNextTimeOut(timePoint);

    const std::lock_guard<std::mutex> lock{this->m_mutex};
    if (this->timers_.size() == std::numeric_limits<TimerId>::max())
    {
        return 0;
    }
    do
    {
        ++this->last_timer_id_;
    } while (this->last_timer_id_ == 0 || this->timers_.count(this->last_timer_id_) != 0);

    const TimerId timerId{this->last_timer_id_};
    auto const registered{this->timers_.emplace(timerId, timer).first};
    try
    {
        this->events_.emplace(std::pair<int64_t, TimerId>{timer->getNextTimeOut(), timerId}, timer);
    }
    catch (...)
    {
        this->timers_.erase(registered);
        throw;
    }
    return timerId;
}

void TimerQueue::RemoveTimer(TimerId _timerId)
{
    // 保留到解锁后，以免捕获对象的析构在持锁时重新进入队列。
    std::shared_ptr<Timer> timer;
    {
        const std::lock_guard<std::mutex> lock{this->m_mutex};
        auto const registered{this->timers_.find(_timerId)};
        if (registered == this->timers_.end())
        {
            return;
        }

        timer = std::move(registered->second);
        this->events_.erase(std::pair<int64_t, TimerId>{timer->getNextTimeOut(), _timerId});
        this->timers_.erase(registered);
    }
}

void TimerQueue::HandleTimerEvent()
{
    auto const scanTime{this->GetTimeNow()};
    for (;;)
    {
        decltype(this->events_)::node_type event;
        {
            const std::lock_guard<std::mutex> lock{this->m_mutex};
            auto const next{this->events_.begin()};
            if (next == this->events_.end() || next->first.first > scanTime)
            {
                return;
            }

            // 执行中的任务只保留 ID 登记，RemoveTimer 仍可取消其后续执行。
            event = this->events_.extract(next);
        }

        auto const timerId{event.key().second};
        auto const& timer{event.mapped()};
        bool repeat{false};
        std::exception_ptr callbackError;
        try
        {
            repeat = timer->event_callback_();
        }
        catch (...)
        {
            callbackError = std::current_exception();
        }

        {
            const std::lock_guard<std::mutex> lock{this->m_mutex};
            auto const registered{this->timers_.find(timerId)};
            if (registered != this->timers_.end() && registered->second == timer)
            {
                if (repeat)
                {
                    // 0 ms 任务首次立即到期，续排时避开当前这轮扫描。
                    timer->SetNextTimeOut(scanTime + (timer->interval_ == 0 ? 1 : 0));
                    event.key().first = timer->getNextTimeOut();
                    this->events_.insert(std::move(event));
                }
                else
                {
                    this->timers_.erase(registered);
                }
            }
        }

        if (callbackError)
        {
            std::rethrow_exception(callbackError);
        }
    }
}

int64_t TimerQueue::GetTimeNow()
{
    auto time_point = std::chrono::steady_clock::now();
    return std::chrono::duration_cast<std::chrono::milliseconds>(time_point.time_since_epoch())
        .count();
}
