#include "EpollTaskScheduler.h"
#include <vector>

class EventLoop
{
public:
    EventLoop(uint32_t num_threads = -1);
    ~EventLoop();
    EventLoop(EventLoop const&) = delete;
    EventLoop& operator=(EventLoop const&) = delete;
    std::shared_ptr<TaskScheduler> GetTaskScheduler();
    TimerId AddTimer(TimerEvent const& event, uint32_t msec);
    void RemoveTimer(TimerId timerId);
    void UpdateChannel(ChannelPtr channel);
    void RemoveChannel(ChannelPtr& channel);
    void Loop();
    // Stop worker threads while keeping their schedulers available for connection cleanup.
    void Stop();
    void Quit();

private:
    uint32_t num_threads_;
    uint32_t index_ = 1;
    std::vector<std::shared_ptr<TaskScheduler>> task_schedulers_;
    std::vector<std::shared_ptr<std::thread>> threads_;
};
