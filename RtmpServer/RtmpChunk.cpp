#include "RtmpChunk.h"
#include <string.h>
#include <limits>

std::atomic_int RtmpChunk::s_nextStreamId{0};

RtmpChunk::RtmpChunk() : m_streamId{++s_nextStreamId}
{
    state_ = PARSE_HEADER;
    chunk_stream_id_ = -1;
}

RtmpChunk::~RtmpChunk()
{
}

int RtmpChunk::Parse(BufferReader& in_buffer, RtmpMessage& out_rtmp_msg)
{
    int ret = 0;
    if (!in_buffer.ReadableBytes())
    {
        return 0;
    }

    if (state_ == PARSE_HEADER)
    {
        ret = ParseChunkHeader(in_buffer);
    }
    else
    {
        ret = ParseChunkBody(in_buffer);
        if (ret > 0 && chunk_stream_id_ >= 0)  //解析成功
        {
            auto& rtmp_msg = rtmp_message_[chunk_stream_id_];
            if (rtmp_msg.index == rtmp_msg.length)  //说明message是一个完整的
            {
                if (rtmp_msg.timestamp >= 0xffffff)
                {
                    rtmp_msg._timestamp += rtmp_msg.extend_timestamp;
                }
                else
                {
                    rtmp_msg._timestamp += rtmp_msg.timestamp;
                }

                out_rtmp_msg = rtmp_msg;
                chunk_stream_id_ = -1;
                rtmp_msg.Clear();
            }
        }
    }
    return ret;
}

int RtmpChunk::CreateChunk(uint32_t csid, RtmpMessage& in_msg, char* buf, uint32_t buf_size)
{
    const uint32_t chunkSize{this->out_chunk_size_};
    if (chunkSize == 0 || csid < 2 || csid > 65599 || in_msg.length > 0xffffff)
    {
        return -1;
    }

    char basicHeader[3]{};
    const auto basicHeaderSize{static_cast<uint32_t>(this->CreateBasicHeader(0, csid, basicHeader))};
    auto const timestamp{static_cast<uint32_t>(in_msg._timestamp)};
    const bool hasExtendedTimestamp{timestamp >= 0xffffff};
    const uint64_t chunkHeaderSize{basicHeaderSize + (hasExtendedTimestamp ? 4U : 0U)};
    const uint64_t payloadSize{in_msg.length};
    const uint64_t continuationCount{payloadSize == 0 ? 0 : (payloadSize - 1) / chunkSize};
    const uint64_t capacity{payloadSize + this->KChunkMessageHeaderLength[0] +
                            (continuationCount + 1) * chunkHeaderSize};
    if (capacity > buf_size || capacity > static_cast<uint64_t>((std::numeric_limits<int>::max)()))
    {
        return -1;
    }

    memcpy(buf, basicHeader, basicHeaderSize);
    uint32_t buf_offset{basicHeaderSize};
    uint32_t payload_offset{};
    buf_offset += this->CreateMessageHeader(0, in_msg, buf + buf_offset);
    if (hasExtendedTimestamp)
    {
        WriteUint32BE(buf + buf_offset, timestamp);
        buf_offset += 4;
    }
    while (in_msg.length > 0)
    {
        if (in_msg.length > chunkSize)
        {
            memcpy(buf + buf_offset, in_msg.payload.get() + payload_offset, chunkSize);
            payload_offset += chunkSize;
            buf_offset += chunkSize;
            in_msg.length -= chunkSize;

            buf_offset += this->CreateBasicHeader(3, csid, buf + buf_offset);
            if (hasExtendedTimestamp)
            {
                WriteUint32BE(buf + buf_offset, timestamp);
                buf_offset += 4;
            }
        }
        else  //最后一个包
        {
            memcpy(buf + buf_offset, in_msg.payload.get() + payload_offset, in_msg.length);
            buf_offset += in_msg.length;
            in_msg.length = 0;
            break;
        }
    }

    return static_cast<int>(buf_offset);
}

int RtmpChunk::ParseChunkHeader(BufferReader& buffer)
{
    uint32_t bytes_used = 0;
    uint8_t* buf = (uint8_t*)buffer.Peek();
    uint32_t buf_size = buffer.ReadableBytes();

    uint8_t flags = buf[bytes_used];
    uint8_t fmt = (flags >> 6);
    if (fmt >= 4)  //fmt 0-3
    {
        return -1;
    }
    bytes_used += 1;
    uint32_t csid = flags & 0x3f;
    if (csid == 0)  //2字节
    {
        if (buf_size < (bytes_used + 1))
        {
            return 0;
        }

        csid = 64 + buf[bytes_used];
        bytes_used += 1;
    }
    else if (csid == 1)  //3字节
    {
        if (buf_size < (bytes_used + 2))
        {
            return 0;
        }
        csid = 64 + ReadUint16LE(reinterpret_cast<char*>(buf + bytes_used));
        bytes_used += 2;
    }

    uint32_t header_len = KChunkMessageHeaderLength[fmt];
    if (buf_size < (header_len + bytes_used))
    {
        return 0;
    }

    RtmpMessageHeader header;
    memset(&header, 0, sizeof(RtmpMessageHeader));
    memcpy(&header, buf + bytes_used, header_len);
    bytes_used += header_len;

    auto& rtmp_msg = rtmp_message_[csid];
    chunk_stream_id_ = rtmp_msg.csid = csid;

    if (fmt == 0 || fmt == 1)
    {
        uint32_t length = ReadUint24BE((char*)header.length);
        if (rtmp_msg.length != length || !rtmp_msg.payload)
        {
            rtmp_msg.length = length;
            rtmp_msg.payload.reset(new char[rtmp_msg.length], std::default_delete<char[]>());
        }
        rtmp_msg.index = 0;
        rtmp_msg.type_id = header.type_id;
    }

    if (fmt == 0)
    {
        rtmp_msg.stream_id = ReadUint32LE((char*)header.stream_id);
    }

    uint32_t timestamp = ReadUint24BE((char*)header.timestamp);
    uint32_t extend_timestamp = 0;
    if (timestamp >= 0xffffff || rtmp_msg.timestamp >= 0xffffff)
    {
        if (buf_size < (bytes_used + 4))
        {
            return 0;
        }
        extend_timestamp = ReadUint32BE((char*)buf + bytes_used);
        bytes_used += 4;
    }

    if (rtmp_msg.index == 0)
    {
        if (fmt == 0)
        {
            rtmp_msg._timestamp = 0;
            rtmp_msg.timestamp = timestamp;
            rtmp_msg.extend_timestamp = extend_timestamp;
        }
        else
        {
            if (rtmp_msg.timestamp >= 0xffffff)
            {
                rtmp_msg.extend_timestamp += extend_timestamp;
            }
            else
            {
                rtmp_msg.timestamp += timestamp;
            }
        }
    }

    state_ = PARSE_BODY;
    buffer.Retrieve(bytes_used);
    return bytes_used;
}

int RtmpChunk::ParseChunkBody(BufferReader& buffer)
{
    uint32_t bytes_used = 0;
    uint8_t* buf = (uint8_t*)buffer.Peek();
    uint32_t buf_size = buffer.ReadableBytes();

    if (chunk_stream_id_ < 0)  //小于0，说明chunk头解析失败
    {
        return -1;
    }

    auto& rtmp_msg = rtmp_message_[chunk_stream_id_];
    uint32_t chunk_size = rtmp_msg.length - rtmp_msg.index;
    if (chunk_size > in_chunk_size_)
    {
        chunk_size = in_chunk_size_;
    }

    if (buf_size < (chunk_size + bytes_used))
    {
        return 0;
    }

    if (rtmp_msg.index + chunk_size > rtmp_msg.length)
    {
        return -1;
    }

    memcpy(rtmp_msg.payload.get() + rtmp_msg.index, buf + bytes_used, chunk_size);
    bytes_used += chunk_size;
    rtmp_msg.index += chunk_size;

    if (rtmp_msg.index >= rtmp_msg.length || rtmp_msg.index % in_chunk_size_ == 0)
    {
        // 当前 Chunk 的负载已读完，接下来解析下一块的头。
        state_ = PARSE_HEADER;
    }
    buffer.Retrieve(bytes_used);
    return bytes_used;
}

int RtmpChunk::CreateBasicHeader(uint8_t fmt, uint32_t csid, char* buf)
{
    int len = 0;

    if (csid >= 64 + 256)  //basic头占3字节
    {
        buf[len++] = (fmt << 6) | 1;
        buf[len++] = (csid - 64) & 0xff;
        buf[len++] = ((csid - 64) >> 8) & 0xff;
    }
    else if (csid >= 64)  //basic头占2字节
    {
        buf[len++] = (fmt << 6) | 0;
        buf[len++] = (csid - 64) & 0xff;
    }
    else  //1字节
    {
        buf[len++] = (fmt << 6) | csid;
    }
    return len;
}

int RtmpChunk::CreateMessageHeader(uint8_t fmt, RtmpMessage& rtmp_msg, char* buf)
{
    int len = 0;

    if (fmt <= 2)
    {
        auto const timestamp{static_cast<uint32_t>(rtmp_msg._timestamp)};
        if (timestamp < 0xffffff)
        {
            WriteUint24BE(buf, timestamp);
        }
        else
        {
            WriteUint24BE((char*)buf, 0xffffff);
        }
        len += 3;
    }
    if (fmt <= 1)
    {
        WriteUint24BE((char*)buf + len, rtmp_msg.length);
        len += 3;
        buf[len++] = rtmp_msg.type_id;
    }
    if (fmt == 0)
    {
        WriteUint32LE((char*)buf + len, rtmp_msg.stream_id);
        len += 4;
    }
    return len;
}
