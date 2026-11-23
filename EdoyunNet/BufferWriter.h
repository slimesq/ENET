#ifndef _BUFFERWRITER_H_
#define _BUFFERWRITER_H_
#include <memory>
#include <queue>

void WriteUint32BE(char* p, uint32_t value);
void WriteUint32LE(char* p, uint32_t value);
void WriteUint24BE(char* p, uint32_t value);
void WriteUint24LE(char* p, uint32_t value);
void WriteUint16BE(char* p, uint32_t value);
void WriteUint16LE(char* p, uint32_t value);

class BufferWriter
{
public:
    BufferWriter(int capacity = kMaxQueueLength);
    ~BufferWriter()
    {
    }

    bool Append(std::shared_ptr<char> data, uint32_t size, uint32_t index = 0);
    bool Append(char const* data, uint32_t size, uint32_t index = 0);
    int Send(int sockfd);

    bool IsEmpty() const
    {
        return buffer_.empty();
    }

    bool IsFull() const
    {
        return static_cast<int>(this->buffer_.size()) >= this->max_queue_length_;
    }

    uint32_t Size() const
    {
        return (uint32_t)buffer_.size();
    }

private:
    typedef struct
    {
        std::shared_ptr<char> data;
        uint32_t size;
        uint32_t writeIndex;
    } Packet;

    std::queue<Packet> buffer_;
    int max_queue_length_ = 0;
    static int const kMaxQueueLength = 10000;
};
#endif
