#include "TaskScheduler.h"
#include <cstdint>
#include <mutex>
#include <unordered_map>

class EpollTaskScheduler : public TaskScheduler
{
public:
    EpollTaskScheduler(int id = 0);
    virtual ~EpollTaskScheduler();
    void UpdateChannel(ChannelPtr _channel) override;
    void RemoveChannel(ChannelPtr& _channel) override;
    bool HandleEvent() override;

private:
    bool Update(int _operation, Channel const& _channel, std::uint64_t _registrationId) const;

    int epollfd_ = -1;
    std::mutex mutex_;
    std::uint64_t m_lastRegistrationId{0};
    std::unordered_map<std::uint64_t, ChannelPtr> channels_;
};
