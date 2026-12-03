#include <map>
#include <unordered_map>
#include <thread>
#include <cstdint>
#include <functional>
#include <chrono>
#include <memory>
#include <mutex>

typedef std::function<bool(void)> TimerEvent;
typedef uint32_t TimerId;

class Timer
{
public:
    Timer(TimerEvent const& event, uint32_t msec) : interval_{msec}, event_callback_{event}
    {
    }
    ~Timer()
    {
    }
    static void Sleep(uint32_t msec)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(msec));
    }

private:
    void SetNextTimeOut(uint64_t time_point)
    {
        next_timeout_ = time_point + interval_;
    }

    int64_t getNextTimeOut() const noexcept
    {
        return this->next_timeout_;
    }

private:
    friend class TimerQueue;
    uint32_t interval_;
    uint64_t next_timeout_ = 0;
    TimerEvent event_callback_;
};

class TimerQueue
{
public:
    TimerQueue()
    {
    }
    ~TimerQueue()
    {
    }

public:
    TimerId AddTimer(TimerEvent const& _event, uint32_t _msec);
    void RemoveTimer(TimerId _timerId);
    void HandleTimerEvent();

protected:
    int64_t GetTimeNow();

private:
    std::mutex m_mutex;
    uint32_t last_timer_id_ = 0;
    std::unordered_map<TimerId, std::shared_ptr<Timer>> timers_;
    std::map<std::pair<int64_t, TimerId>, std::shared_ptr<Timer>> events_;
};
