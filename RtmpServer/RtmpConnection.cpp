#include "RtmpConnection.h"
#include "rtmp.h"
#include "RtmpServer.h"

RtmpConnection::RtmpConnection(std::shared_ptr<RtmpServer> rtmp_server,
                               TaskScheduler* scheduler,
                               int socket)
    : RtmpConnection(scheduler, socket, rtmp_server.get())
{
    handshake_.reset(new RtmpHandshake(RtmpHandshake::HANDSHAKE_C0C1));
    rtmp_server_ = rtmp_server;
}

RtmpConnection::RtmpConnection(TaskScheduler* scheduler, int socket, Rtmp* rtmp)
    : TcpConnection(scheduler, socket), rtmp_chunk_(new RtmpChunk()), state_(HANDSHAKE)
{
    peer_width_ = rtmp->GetPeerBandwidth();
    acknowledgement_size_ = rtmp->GetAcknowledgementSize();
    max_chunk_size_ = rtmp->GetChunkSize();
    stream_path_ = rtmp->GetStreamPath();
    stream_name_ = rtmp->GetStreamName();
    app_ = rtmp->GetApp();

    //设置回调函数，处理读数据
    this->SetReadCallback([this](std::shared_ptr<TcpConnection> conn, BufferReader& buffer) {
        return this->OnRead(buffer);
    });

    //设置关闭回调，释放资源
    this->SetCloseCallback([this](std::shared_ptr<TcpConnection> conn) { this->OnClose(); });
}

RtmpConnection::~RtmpConnection()
{
}

bool RtmpConnection::OnRead(BufferReader& buffer)
{
    bool ret = true;
    if (handshake_->IsCompleted())  //是否握手完成，完成之后才能发送message
    {
        ret = HandleChunk(buffer);
    }
    else
    {
        std::shared_ptr<char> res(new char[4096], std::default_delete<char[]>());
        int res_size = handshake_->Parse(buffer, res.get(), 4096);
        if (res_size < 0)
        {
            ret = false;
        }
        if (res_size > 0)
        {
            this->Send(res.get(), res_size);
        }
        if (handshake_->IsCompleted())
        {
            if (buffer.ReadableBytes() > 0)
            {
                ret = HandleChunk(buffer);
            }
        }
    }
    return ret;
}

void RtmpConnection::OnClose()
{
    this->HandleDeleteStream();
}

bool RtmpConnection::HandleChunk(BufferReader& buffer)
{
    // 例如 300 字节负载分成 128、128、44 字节三块，收齐后才分派完整消息。
    int ret = -1;
    do
    {
        RtmpMessage rtmp_msg;
        ret = rtmp_chunk_->Parse(buffer, rtmp_msg);
        if (ret >= 0)
        {
            if (rtmp_msg.IsCompleted())
            {
                if (!HandleMessage(rtmp_msg))
                {
                    return false;
                }
            }
            if (ret == 0)  // 本轮解析未推进，等待后续数据。
            {
                break;
            }
        }
        else
        {
            return false;
        }
    } while (buffer.ReadableBytes() > 0);
    return true;
}

bool RtmpConnection::HandleMessage(RtmpMessage& rtmp_msg)
{
    // 例如类型 9 进入 HandleVideo。类型 1 的负载 00 00 10 00 将入站块大小设为 4096 字节。
    bool ret = true;
    switch (rtmp_msg.type_id)
    {
        case RTMP_VIDEO:  //视频数据
            ret = HandleVideo(rtmp_msg);
            break;
        case RTMP_AUDIO:
            ret = HandleAudio(rtmp_msg);
            break;
        case RTMP_INVOKE:
            ret = HandleInvoke(rtmp_msg);
            break;
        case RTMP_NOTIFY:
            ret = HandleNotify(rtmp_msg);
            break;
        case RTMP_SET_CHUNK_SIZE:
            rtmp_chunk_->SetInChunkSize(ReadUint32BE(rtmp_msg.payload.get()));
            break;
        default:
            break;
    }
    return ret;
}

bool RtmpConnection::HandleInvoke(RtmpMessage& rtmp_msg)
{
    //处理消息
    bool ret = true;
    amf_decoder_.reset();  //解析消息

    //解析消息名称
    int bytes_used = amf_decoder_.decode(rtmp_msg.payload.get(), rtmp_msg.length, 1);
    if (bytes_used < 0)
    {
        printf("bytes_used < 0\n");
        return false;
    }

    std::string method = amf_decoder_.getString();
    if (method == "deleteStream" && rtmp_msg.stream_id == 0)
    {
        if (this->stream_id_ == 0)
        {
            return true;
        }

        // ["deleteStream", 0, null, 7] 中的 7 是数字流 ID。
        // 事务号与流 ID 都是 AMF0 Number，由 1 字节标记和 8 字节值组成。
        constexpr uint32_t numberSize{1 + 8};
        constexpr uint32_t streamIdOffset{numberSize + 1};  // 跳过事务号和 null。
        auto const* const args{rtmp_msg.payload.get() + bytes_used};
        if (rtmp_msg.length - bytes_used != streamIdOffset + numberSize ||
            args[0] != AMF0_NUMBER || args[numberSize] != AMF0_NULL ||
            args[streamIdOffset] != AMF0_NUMBER)
        {
            return true;
        }

        this->amf_decoder_.decode(args + streamIdOffset, numberSize, 1);
        if (this->amf_decoder_.getNumber() == this->stream_id_)
        {
            return this->HandleDeleteStream();
        }
        return true;
    }

    // 示例列的是 Chunk Data 重组后的完整 AMF0 负载。stream_id 来自消息头。
    if (rtmp_msg.stream_id == 0)
    {
        bytes_used +=
            amf_decoder_.decode(rtmp_msg.payload.get() + bytes_used, rtmp_msg.length - bytes_used);
        if (method == "connect")
        {
            // ["connect", 1, {"app": "live", "type": "nonprivate"}]，对象里按键读取 app。
            ret = HandleConnect();
        }
        else if (method == "createStream")
        {
            // ["createStream", 2, null]，2 是示例事务号，流 ID 由服务端回复。
            ret = HandleCreateStream();
        }
    }
    else if (rtmp_msg.stream_id == stream_id_ && (method == "publish" || method == "play"))
    {
        // 客户端 publish 示例为 ["publish", 3, null, "desk1"]。
        // play 示例为 ["play", 0, null, "desk1", -1]，-1 表示只播放直播流。
        // 命令名已读过，publish 和 play 接下来都是事务号、null 占位和流名。
        bytes_used += amf_decoder_.decode(
            rtmp_msg.payload.get() + bytes_used, rtmp_msg.length - bytes_used, 3);
        stream_name_ = amf_decoder_.getString();
        // app_ 来自 connect。若 app_ 为 "live"，会话查找路径就是 "/live/desk1"。
        stream_path_ = "/" + app_ + "/" + stream_name_;

        if (rtmp_msg.length > bytes_used)
        {
            // 后续参数如发布类型 "live" 或起播参数 -1，流名已提前保存。
            bytes_used += amf_decoder_.decode(rtmp_msg.payload.get() + bytes_used,
                                              rtmp_msg.length - bytes_used);
        }

        if (method == "publish")
        {
            ret = HandlePublish();
        }
        else
        {
            ret = HandlePlay();
        }
    }
    return ret;
}

bool RtmpConnection::HandleNotify(RtmpMessage& rtmp_msg)
{
    // 重组后的 AMF0 负载示例。
    // ["@setDataFrame", "onMetaData", {"width": 1280, "height": 720}]
    amf_decoder_.reset();

    // 先读取第一个字符串 @setDataFrame。
    int bytes_used = amf_decoder_.decode(rtmp_msg.payload.get(), rtmp_msg.length, 1);

    std::string method = amf_decoder_.getString();
    if (method == "@setDataFrame")
    {
        amf_decoder_.reset();
        // 从第一个字符串末尾继续读取第二个字符串 onMetaData。
        const int metadataNameBytes{this->amf_decoder_.decode(
            rtmp_msg.payload.get() + bytes_used, rtmp_msg.length - bytes_used, 1)};
        if (metadataNameBytes < 0)
        {
            return false;
        }
        bytes_used += metadataNameBytes;
        if (amf_decoder_.getString() == "onMetaData")
        {
            // 累计两个 AMF0 字符串的长度，示例中元数据从偏移 16 + 13 = 29 开始。
            amf_decoder_.decode(rtmp_msg.payload.get() + bytes_used, rtmp_msg.length - bytes_used);
            meta_data_ = amf_decoder_.getObjects();
        }

        auto server = rtmp_server_.lock();
        if (!server)
        {
            return false;
        }

        auto session = rtmp_session_.lock();
        if (session)
        {
            // 将收到的元数据交给当前会话分发。
            session->SendMetaData(meta_data_);
        }
    }
    return true;
}

bool RtmpConnection::HandleAudio(RtmpMessage& rtmp_msg)
{
    // 例如音频负载以 AF 00 开头时，识别并缓存 AAC 序列头。AF 01 开头时按普通音频分发。
    uint8_t type = RTMP_AUDIO;
    uint8_t* payload = (uint8_t*)rtmp_msg.payload.get();
    uint8_t sound_format = (payload[0] >> 4) & 0x0f;  //音频格式

    auto server = rtmp_server_.lock();
    if (!server)
    {
        return false;
    }

    auto session = rtmp_session_.lock();
    if (!session)
    {
        return false;
    }

    if (sound_format == RTMP_CODEC_ID_AAC &&
        payload[1] == 0)  //说明编码器为aac，第二字节为0说明这个音频数据为AAC序列头
    {
        aac_sequence_header_size_ = rtmp_msg.length;
        aac_sequence_header_.reset(new char[rtmp_msg.length], std::default_delete<char[]>());
        memcpy(aac_sequence_header_.get(), rtmp_msg.payload.get(), aac_sequence_header_size_);

        session->SetAacSequenceHeader(aac_sequence_header_, aac_sequence_header_size_);
        type = RTMP_AAC_SEQUENCE_HEADER;
    }

    session->SendMediaData(type, rtmp_msg._timestamp, rtmp_msg.payload, rtmp_msg.length);
    return true;
}

bool RtmpConnection::HandleVideo(RtmpMessage& rtmp_msg)
{
    // 例如 17 00 开头的负载是 AVC 序列头，要缓存。17 01 开头的是标记为关键帧的 AVC 数据。
    uint8_t type = RTMP_VIDEO;
    uint8_t* payload = (uint8_t*)rtmp_msg.payload.get();
    // FLV FrameType（高 4 位）：1 关键帧，2 帧间帧，3 可丢弃帧间帧（仅 H.263）
    // 4 生成的关键帧（服务端保留），5 视频信息或命令帧
    uint8_t frame_type = (payload[0] >> 4) & 0x0f;
    uint8_t code_id = payload[0] & 0x0f;  // 低 4 位是视频 CodecID，7 表示 H.264。

    auto server = rtmp_server_.lock();
    if (!server)
    {
        return false;
    }

    auto session = rtmp_session_.lock();
    if (!session)
    {
        return false;
    }

    if (frame_type == 1 && code_id == RTMP_CODEC_ID_H264 && payload[1] == 0)  //我们更新264序列头
    {
        avc_sequence_header_size_ = rtmp_msg.length;
        avc_sequence_header_.reset(new char[rtmp_msg.length], std::default_delete<char[]>());
        memcpy(avc_sequence_header_.get(), rtmp_msg.payload.get(), avc_sequence_header_size_);

        session->SetAvcSequenceHeader(avc_sequence_header_, avc_sequence_header_size_);
        type = RTMP_AVC_SEQUENCE_HEADER;
    }

    session->SendMediaData(type, rtmp_msg._timestamp, rtmp_msg.payload, rtmp_msg.length);
    return true;
}

bool RtmpConnection::HandleConnect()
{
    // 例如 connect 的 app 为 "live"，则保存到 app_，再提交控制消息和带原事务号的 _result。
    if (!amf_decoder_.hasObject("app"))  //是否存在app应用程序
    {
        return false;
    }

    AmfObject amfObj = amf_decoder_.getObject("app");
    app_ = amfObj.amf_string;  //获取引用程序的值
    if (app_ == "")
    {
        return false;
    }

    SendAcknowledgement();
    SetPeerBandWidth();
    SetChunkSize();

    //应答
    AmfObjects objects;
    amf_encoder_.reset();
    amf_encoder_.encodeString("_result", 7);  // 成功应答命令名，7 是字符串字节数。
    amf_encoder_.encodeNumber(amf_decoder_.getNumber());  // 回传请求的事务号。

    objects["fmsVer"] = AmfObject(std::string("FMS/4,5,0,297"));
    objects["capabilities"] = AmfObject(255.0);
    objects["mode"] = AmfObject(1.0);
    amf_encoder_.encodeObjects(objects);
    //清空对象
    objects.clear();
    //添加参数
    objects["level"] = AmfObject(std::string("status"));
    objects["code"] = AmfObject(std::string("NetConnection.Connect.Success"));
    objects["description"] = AmfObject(std::string("Connection succeeded"));
    objects["objectEncoding"] = AmfObject(0.0);
    amf_encoder_.encodeObjects(objects);
    SendInvokeMessage(RTMP_CHUNK_INVOKE_ID, amf_encoder_.data(), amf_encoder_.size());
    printf("HandleConnect\n");
    return true;
}

bool RtmpConnection::HandleCreateStream()
{
    // 例如事务号为 2，本连接的流 ID 为 7，则提交 ["_result", 2, null, 7]。
    int stream_id = rtmp_chunk_->GetStreamId();

    AmfObjects objects;
    amf_encoder_.reset();
    amf_encoder_.encodeString("_result", 7);  // 成功应答命令名，7 是字符串字节数。
    amf_encoder_.encodeNumber(amf_decoder_.getNumber());  // 回传请求的事务号。
    // 空属性表编码为 AMF0 null。
    amf_encoder_.encodeObjects(objects);
    amf_encoder_.encodeNumber(stream_id);
    SendInvokeMessage(RTMP_CHUNK_INVOKE_ID, amf_encoder_.data(), amf_encoder_.size());
    stream_id_ = stream_id;
    return true;
}

bool RtmpConnection::HandlePublish()
{
    // 例如 "/live/desk1" 尚无发布者且当前连接未在发布，则提交 Publish.Start 并登记发布方。
    // 若路径已有发布者，则尝试回复 Publish.BadName 并返回 false。
    auto server = rtmp_server_.lock();
    if (!server)
    {
        return false;
    }

    AmfObjects objects;
    amf_encoder_.reset();
    amf_encoder_.encodeString("onStatus", 8);
    amf_encoder_.encodeNumber(0);
    amf_encoder_.encodeObjects(objects);

    bool is_error = false;
    //我们需判断是否已经推流
    if (server->HasPublisher(stream_path_))
    {
        printf("HasPublisher\n");
        is_error = true;
        objects["level"] = AmfObject(std::string("error"));
        objects["code"] =
            AmfObject(std::string("NetStream.Publish.BadName"));  //说明当前这个流已经推送
        objects["description"] = AmfObject(std::string("Stream already publishing."));
    }
    //状态是推流状态，也不能推
    else if (state_ == START_PUBLISH)
    {
        printf("START_PUBLISH\n");
        is_error = true;
        objects["level"] = AmfObject(std::string("error"));
        objects["code"] =
            AmfObject(std::string("NetStream.Publish.BadConnection"));  //说明当前这个流已经推送
        objects["description"] = AmfObject(std::string("Stream already publishing."));
    }
    else
    {
        objects["level"] = AmfObject(std::string("status"));
        objects["code"] =
            AmfObject(std::string("NetStream.Publish.Start"));  //说明当前这个流已经推送
        objects["description"] = AmfObject(std::string("Start publishing."));

        server->AddSession(stream_path_);
        rtmp_session_ = server->GetSession(stream_path_);

        if (server)
        {
            server->NotifyEvent("publish.start", stream_path_);
        }
    }
    amf_encoder_.encodeObjects(objects);
    SendInvokeMessage(RTMP_CHUNK_INVOKE_ID, amf_encoder_.data(), amf_encoder_.size());

    if (is_error)
    {
        return false;
    }
    else
    {
        state_ = START_PUBLISH;
        is_publishing_ = true;
    }

    auto session = rtmp_session_.lock();
    if (session)
    {
        session->AddSink(std::dynamic_pointer_cast<RtmpSink>(shared_from_this()));
    }
    return true;
}

bool RtmpConnection::HandlePlay()
{
    // 例如播放 "/live/desk1"，先提交 Play.Reset 和 Play.Start，再加入同路径的会话。
    // 路径可以暂时没有发布者，播放连接等收到媒体后再发送给客户端。
    auto server = rtmp_server_.lock();
    if (!server)
    {
        return false;
    }
    AmfObjects objects;
    amf_encoder_.reset();

    //添加应答
    amf_encoder_.encodeString("onStatus", 8);
    amf_encoder_.encodeNumber(0);
    objects["level"] = AmfObject(std::string("status"));
    objects["code"] = AmfObject(std::string("NetStream.Play.Reset"));
    objects["description"] = AmfObject(std::string("Resetting playback."));
    amf_encoder_.encodeObjects(objects);
    if (!SendInvokeMessage(RTMP_CHUNK_INVOKE_ID, amf_encoder_.data(), amf_encoder_.size()))
    {
        return false;
    }

    //在发送play
    objects.clear();
    amf_encoder_.reset();
    amf_encoder_.encodeString("onStatus", 8);
    amf_encoder_.encodeNumber(0);
    objects["level"] = AmfObject(std::string("status"));
    objects["code"] = AmfObject(std::string("NetStream.Play.Start"));
    objects["description"] = AmfObject(std::string("Started playing."));
    amf_encoder_.encodeObjects(objects);
    if (!SendInvokeMessage(RTMP_CHUNK_INVOKE_ID, amf_encoder_.data(), amf_encoder_.size()))
    {
        return false;
    }

    //再通知客户端权限
    amf_encoder_.reset();
    amf_encoder_.encodeString("|RtmpSampleAccess", 17);
    amf_encoder_.encodeBoolean(true);  //允许读
    amf_encoder_.encodeBoolean(true);  //允许写
    if (!this->SendNotifyMessage(RTMP_CHUNK_DATA_ID, amf_encoder_.data(), amf_encoder_.size()))
    {
        return false;
    }

    //更新状态
    state_ = START_PLAY;
    rtmp_session_ = server->GetSession(stream_path_);
    auto session = rtmp_session_.lock();
    if (session)
    {
        session->AddSink(std::dynamic_pointer_cast<RtmpSink>(shared_from_this()));
    }

    if (server)
    {
        server->NotifyEvent("Play.start", stream_path_);
    }

    return true;
}

bool RtmpConnection::HandleDeleteStream()
{
    // 例如删除本连接的流 7 时，若其会话路径为 "/live/desk1"，就安排移除该连接的登记。
    // 实际移除由下面的一次性定时器执行，TCP 的关闭由连接层处理。
    auto server = rtmp_server_.lock();
    if (!server)
    {
        return false;
    }

    if (stream_path_ != "")
    {
        auto session = rtmp_session_.lock();
        if (session)
        {
            auto conn = std::dynamic_pointer_cast<RtmpSink>(shared_from_this());
            // 通过一次性定时器移除当前连接的会话登记。
            GetTaskScheduler()->AddTimer(
                [session, conn]() {
                    session->RemoveSink(conn);
                    return false;
                },
                1);
            if (is_publishing_)
            {
                server->NotifyEvent("publish,stop", stream_path_);
            }
            else if (is_playing_)
            {
                server->NotifyEvent("play.stop", stream_path_);
            }
        }

        is_playing_ = false;
        is_publishing_ = false;
        has_key_frame = false;
        rtmp_chunk_->Clear();
    }
    return true;
}

void RtmpConnection::SetPeerBandWidth()
{
    std::shared_ptr<char> data(new char[5], std::default_delete<char[]>());
    WriteUint32BE(data.get(), peer_width_);
    data.get()[4] = 2;  // 0 1 2
    RtmpMessage rtmp_msg;
    rtmp_msg.type_id = RTMP_BANDWIDTH_SIZE;
    rtmp_msg.payload = data;
    rtmp_msg.length = 5;
    SendRtmpChunks(RTMP_CHUNK_CONTROL_ID, rtmp_msg);
}

void RtmpConnection::SendAcknowledgement()
{
    std::shared_ptr<char> data(new char[4], std::default_delete<char[]>());
    WriteUint32BE(data.get(), acknowledgement_size_);

    RtmpMessage rtmp_msg;
    rtmp_msg.type_id = RTMP_ACK_SIZE;
    rtmp_msg.payload = data;
    rtmp_msg.length = 4;
    SendRtmpChunks(RTMP_CHUNK_CONTROL_ID, rtmp_msg);
}

void RtmpConnection::SetChunkSize()
{
    rtmp_chunk_->SetOutChunkSize(max_chunk_size_);
    std::shared_ptr<char> data(new char[4], std::default_delete<char[]>());
    WriteUint32BE(data.get(), max_chunk_size_);
    RtmpMessage rtmp_msg;
    rtmp_msg.type_id = RTMP_SET_CHUNK_SIZE;
    rtmp_msg.payload = data;
    rtmp_msg.length = 4;
    SendRtmpChunks(RTMP_CHUNK_CONTROL_ID, rtmp_msg);
}

bool RtmpConnection::SendInvokeMessage(uint32_t csid,
                                       std::shared_ptr<char> payload,
                                       uint32_t payload_size)
{
    if (this->IsClosed())
    {
        return false;
    }

    RtmpMessage rtmp_msg;
    rtmp_msg.type_id = RTMP_INVOKE;
    rtmp_msg.timestamp = 0;
    rtmp_msg.stream_id = stream_id_;
    rtmp_msg.payload = payload;
    rtmp_msg.length = payload_size;
    SendRtmpChunks(csid, rtmp_msg);
    return true;
}

bool RtmpConnection::SendNotifyMessage(uint32_t csid,
                                       std::shared_ptr<char> payload,
                                       uint32_t payload_size)
{
    if (this->IsClosed())
    {
        return false;
    }

    RtmpMessage rtmp_msg;
    rtmp_msg.type_id = RTMP_NOTIFY;
    rtmp_msg.timestamp = 0;
    rtmp_msg.stream_id = stream_id_;
    rtmp_msg.payload = payload;
    rtmp_msg.length = payload_size;
    SendRtmpChunks(csid, rtmp_msg);
    return true;
}

bool RtmpConnection::IsKeyFrame(std::shared_ptr<char> data, uint32_t size)
{
    uint8_t frame_type = (data.get()[0] >> 4) & 0x0f;
    uint8_t code_id = data.get()[0] & 0x0f;
    return (frame_type == 1 && code_id == RTMP_CODEC_ID_H264);
}

void RtmpConnection::SendRtmpChunks(uint32_t csid, RtmpMessage& rtmp_msg)
{
    uint32_t capacity = rtmp_msg.length + rtmp_msg.length / max_chunk_size_ * 5 + 1024;
    std::shared_ptr<char> buffer(new char[capacity], std::default_delete<char[]>());
    int size = rtmp_chunk_->CreateChunk(csid, rtmp_msg, buffer.get(), capacity);
    if (size > 0)
    {
        this->Send(buffer.get(), size);
    }
}

bool RtmpConnection::SendMetaData(AmfObjects metaData)
{
    if (this->IsClosed())
    {
        return false;
    }

    if (metaData.empty())
    {
        return false;
    }

    amf_encoder_.reset();
    amf_encoder_.encodeString("onMetaData", 10);
    this->amf_encoder_.encodeECMA(metaData);
    if (!SendNotifyMessage(RTMP_CHUNK_DATA_ID, amf_encoder_.data(), amf_encoder_.size()))
    {
        return false;
    }
    return true;
}

bool RtmpConnection::SendMediaData(uint8_t type,
                                   uint64_t timestamp,
                                   std::shared_ptr<char> payload,
                                   uint32_t payload_size)
{
    if (this->IsClosed())
    {
        return false;
    }

    if (payload_size == 0)
    {
        return false;
    }

    is_playing_ = true;

    if (type == RTMP_AVC_SEQUENCE_HEADER)
    {
        avc_sequence_header_ = payload;
        avc_sequence_header_size_ = payload_size;
    }
    else if (type == RTMP_AAC_SEQUENCE_HEADER)
    {
        aac_sequence_header_ = payload;
        aac_sequence_header_size_ = payload_size;
    }

    if (!has_key_frame && avc_sequence_header_size_ > 0 && (type != RTMP_AVC_SEQUENCE_HEADER) &&
        (type != RTMP_AAC_SEQUENCE_HEADER))  //说明数据包既不是序列头，还没有收到关键帧
    {
        //开始判断是否为关键帧
        if (IsKeyFrame(payload, payload_size))
        {
            has_key_frame = true;
        }
        else
        {
            return true;
        }
    }

    //收到关键帧之后开始发送message
    RtmpMessage rtmp_msg;
    rtmp_msg._timestamp = timestamp;
    rtmp_msg.stream_id = stream_id_;
    rtmp_msg.payload = payload;
    rtmp_msg.length = payload_size;

    //还有msg类型
    if (type == RTMP_VIDEO || type == RTMP_AVC_SEQUENCE_HEADER)
    {
        rtmp_msg.type_id = RTMP_VIDEO;
        SendRtmpChunks(RTMP_CHUNK_VIDEO_ID, rtmp_msg);
    }
    else if (type == RTMP_AUDIO || type == RTMP_AAC_SEQUENCE_HEADER)
    {
        rtmp_msg.type_id = RTMP_AUDIO;
        SendRtmpChunks(RTMP_CHUNK_AUDIO_ID, rtmp_msg);
    }
    return true;
}
