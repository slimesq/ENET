#include <cstdint>
#include <memory>

//msgheader
struct RtmpMessageHeader
{
    uint8_t timestamp[3];
    uint8_t length[3];
    uint8_t type_id;
    uint8_t stream_id[4];  //小端存储
};

struct RtmpMessage
{
    uint32_t timestamp = 0;
    uint32_t length = 0;
    uint8_t type_id = 0;
    uint32_t stream_id = 0;
    uint32_t extend_timestamp = 0;

    uint64_t _timestamp = 0;  // 完整消息的时间戳（毫秒），出站分块据此编码时间字段。

    uint32_t csid = 0;
    uint32_t index = 0;  // 已重组的负载字节数，也是下一块负载的写入偏移。
    std::shared_ptr<char> playload = nullptr;  // 共享持有消息负载的字节数组。

    void Clear()
    {
        index = 0;
        timestamp = 0;
        extend_timestamp = 0;
        if (length > 0)
        {
            playload.reset(new char[length], std::default_delete<char[]>());
        }
    }

    bool IsCompleted() const
    {
        if (index == length && length > 0 && playload != nullptr)
        {
            return true;
        }
        return false;
    }
};
