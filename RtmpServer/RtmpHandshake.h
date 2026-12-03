#include "../EdoyunNet/BufferReader.h"

class RtmpHandshake
{
public:
    enum State
    {
        HANDSHAKE_C0C1,
        HANDSHAKE_S0S1S2,
        HANDSHAKE_C2,
        HANDSHAKE_COMPLETE
    };

    RtmpHandshake(State state);
    virtual ~RtmpHandshake();

    // 正值为 res_buf 中待发送的字节数，0 表示本轮无应答，-1 表示握手错误。
    // 握手是否完成由 IsCompleted() 判断。
    int Parse(BufferReader& in_buffer, char* res_buf, uint32_t res_buf_size);

    bool IsCompleted() const
    {
        return handshake_state_ == HANDSHAKE_COMPLETE;
    }

    int BuildC0C1(char* buf, uint32_t buf_size);

private:
    State handshake_state_;  // 记录本端握手进度，表示正在等待哪段数据或握手已完成。
};
