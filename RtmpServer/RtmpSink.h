#ifndef _RTMPSINK_H_
#define _RTMPSINK_H_
#include <cstdint>
#include <memory>
#include "amf.h"

class RtmpSink
{
public:
    RtmpSink()
    {
    }
    virtual ~RtmpSink()
    {
    }

    // 发送传入的流元数据。
    virtual bool SendMetaData(AmfObjects metaData)
    {
        return true;
    }
    virtual bool SendMediaData(uint8_t type,
                               uint64_t timestamp,
                               std::shared_ptr<char> payload,
                               uint32_t payload_size) = 0;  //纯虚函数

    virtual bool IsPlayer()
    {
        return false;
    }
    virtual bool IsPublisher()
    {
        return false;
    }
    virtual bool IsPlaying()
    {
        return false;
    }
    virtual bool IsPublishing()
    {
        return false;
    }

    virtual uint32_t GetId() = 0;
};
#endif
