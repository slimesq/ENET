#include "BufferWriter.h"
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <errno.h>
#include <stdio.h>
BufferWriter::BufferWriter(int capacity) : max_queue_length_(capacity)
{
}

bool BufferWriter::Append(std::shared_ptr<char> data, uint32_t size, uint32_t index)
{
    if (size <= index)
    {
        return false;
    }
    if (buffer_.size() >= max_queue_length_)
    {
        return false;
    }
    Packet pkt{std::move(data), size, index};
    this->buffer_.emplace(std::move(pkt));
    return true;
}

bool BufferWriter::Append(char const* data, uint32_t size, uint32_t index)
{
    if (size <= index)
    {
        return false;
    }
    if (buffer_.size() >= max_queue_length_)
    {
        return false;
    }

    Packet pkt;
    pkt.data.reset(new char[size], std::default_delete<char[]>{});
    memcpy(pkt.data.get(), data, size);
    pkt.size = size;
    pkt.writeIndex = index;
    buffer_.emplace(std::move(pkt));
    return true;
}

int BufferWriter::Send(int sockfd)
{
    while (!this->buffer_.empty())
    {
        Packet& pkt{this->buffer_.front()};
        int const ret{static_cast<int>(
            ::send(sockfd, pkt.data.get() + pkt.writeIndex, pkt.size - pkt.writeIndex,
                   MSG_NOSIGNAL))};
        if (ret <= 0)
        {
            return ret < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)
                       ? 0
                       : ret;
        }

        pkt.writeIndex += ret;
        if (pkt.writeIndex != pkt.size)
        {
            return ret;
        }
        this->buffer_.pop();
    }
    return 0;
}

void WriteUint32BE(char* p, uint32_t value)
{
    p[0] = value >> 24;
    p[1] = value >> 16;
    p[2] = value >> 8;
    p[3] = value & 0xff;
}

void WriteUint32LE(char* p, uint32_t value)
{
    p[0] = value & 0xff;
    p[1] = value >> 8;
    p[2] = value >> 16;
    p[3] = value >> 24;
}

void WriteUint24BE(char* p, uint32_t value)
{
    p[0] = value >> 16;
    p[1] = value >> 8;
    p[2] = value & 0xff;
}

void WriteUint24LE(char* p, uint32_t value)
{
    p[0] = value & 0xff;
    p[1] = value >> 16;
    p[2] = value >> 8;
}

void WriteUint16BE(char* p, uint32_t value)
{
    p[0] = value >> 8;
    p[1] = value & 0xff;
}

void WriteUint16LE(char* p, uint32_t value)
{
    p[0] = value & 0xff;
    p[1] = value >> 8;
}
