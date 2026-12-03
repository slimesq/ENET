#include "SigConnection.h"
#include "ConnectionManager.h"
#include <algorithm>

SigConnection::SigConnection(TaskScheduler* scheduler, int socket)
    : TcpConnection(scheduler, socket), state_(NONE)
{
    //设置回调函数，处理读数据
    this->SetReadCallback([this](std::shared_ptr<TcpConnection> conn, BufferReader& buffer) {
        return this->OnRead(buffer);
    });

    //设置关闭回调，释放资源
    this->SetCloseCallback([this](std::shared_ptr<TcpConnection> conn) { this->DisConnected(); });
}

SigConnection::~SigConnection() = default;

void SigConnection::DisConnected()
{
    printf("disConnect");
    Clear();
}

void SigConnection::AddCustom(std::string const& code)
{
    //添加客户,这个客户可能是拉流器可能是推流器
    for (auto const& identifier : this->objects_)
    {
        if (identifier == code)  //目标客户端已经添加
        {
            return;
        }
    }
    objects_.push_back(code);
}

void SigConnection::RemoveCustom(std::string const& code)
{
    if (objects_.empty())
    {
        return;
    }
    objects_.erase(std::remove(objects_.begin(), objects_.end(), code), objects_.end());
    if (objects_.empty())
    {
        state_ = IDLE;  //说明当前没有控制端，自己也不是控制端
        this->conn_.reset();
        this->streamAddress_.clear();
    }
}

bool SigConnection::OnRead(BufferReader& buffer)
{
    while (buffer.ReadableBytes() > 0)
    {
        auto const before{buffer.ReadableBytes()};
        this->HandleMessage(buffer);
        if (buffer.ReadableBytes() == before)
        {
            break;
        }
    }
    return true;
}

void SigConnection::HandleMessage(BufferReader& buffer)
{
    if (buffer.ReadableBytes() < sizeof(packet_head))
    {
        //数据不完整
        return;
    }
    packet_head* data = (packet_head*)buffer.Peek();
    if (buffer.ReadableBytes() < data->len)  //数据还是不完整
    {
        return;
    }
    switch (data->cmd)
    {
        case JOIN:
            HandleJoin(data);
            break;
        case OBTAINSTREAM:
            HandleObtainStream(data);
            break;
        case CREATESTREAM:
            HandleCreateStream(data);
            break;
        case DELETESTREAM:
            HandleDeleteStream(data);
            break;
        case MOUSE:
        case MOUSEMOVE:
        case KEY:
        case WHEEL:
            HandleOtherMessage(data);
            break;
        default:
            break;
    }
    //更新缓冲区
    buffer.Retrieve(data->len);
}

void SigConnection::Clear()
{
    if (this->state_ == CLOSE)
    {
        return;
    }
    state_ = CLOSE;
    conn_ = nullptr;
    this->streamAddress_.clear();
    DeleteStream_body body;  //需要通知所有关心者这个删除流通知
    for (auto iter : objects_)
    {
        TcpConnection::Ptr con = ConnectionManager::GetInstance()->QueryConn(iter);
        if (con)
        {
            auto ctrCon = std::dynamic_pointer_cast<SigConnection>(con);
            if (ctrCon)
            {
                ctrCon->RemoveCustom(code_);
                body.SetStreamCount(ctrCon->objects_.size());
                ctrCon->Send((char const*)&body, body.len);
            }
        }
    }
    objects_.clear();
    ConnectionManager::GetInstance()->RmvConn(code_);
    printf("con size: %d\n", ConnectionManager::GetInstance()->Size());
}

void SigConnection::HandleJoin(packet_head const* data)
{
    //准备一个应答
    JoinReply_body reply_body;
    Join_body* body = (Join_body*)data;
    if (this->IsNotJoined())
    {
        std::string code = body->GetId();
        TcpConnection::Ptr ptr =
            ConnectionManager::GetInstance()->QueryConn(code);  //是不是已经存在
        if (ptr)
        {
            reply_body.SetCode(ERROR);
            this->Send((char const*)&reply_body, reply_body.len);
            return;
        }
        code_ = code;
        state_ = IDLE;
        ConnectionManager::GetInstance()->AddConn(code, shared_from_this());
        printf("Join count: %d\n", ConnectionManager::GetInstance()->Size());
        reply_body.SetCode(SUCCESSFUL);
        this->Send((char const*)&reply_body, reply_body.len);
        return;
    }
    //已经创建
    reply_body.SetCode(ERROR);
    this->Send((char const*)&reply_body, reply_body.len);
}

void SigConnection::HandleObtainStream(packet_head const* data)
{
    //获取流
    ObtainStream_body* body = (ObtainStream_body*)data;
    return this->DoObtainStream(body);
}

void SigConnection::HandleCreateStream(packet_head const* data)
{
    CreateStream_body* body = (CreateStream_body*)data;
    return this->DoCreateStream(body);
}

void SigConnection::HandleDeleteStream(packet_head const* data)
{
    if (this->IsBusy())
    {
        Clear();
    }
}

void SigConnection::HandleOtherMessage(packet_head const* data)
{
    //鼠标，键盘消息 ,转发
    if (conn_ && state_ == PULLER)  //说明当前是在拉流，
    {
        conn_->Send((char const*)data, data->len);
    }
}

void SigConnection::DoObtainStream(packet_head const* data)
{
    ObtainStreamReply_body reply;
    CreateStream_body create_reply;
    std::string code = ((ObtainStream_body*)data)->GetId();
    TcpConnection::Ptr conn = ConnectionManager::GetInstance()->QueryConn(code);
    if (!conn)
    {
        printf("远程目标不存在\n");
        reply.SetCode(ERROR);
        this->Send((char const*)&reply, reply.len);
        return;
    }
    if (conn == shared_from_this())  //不能控制自己
    {
        printf("不能控制自己\n");
        reply.SetCode(ERROR);
        this->Send((char const*)&reply, reply.len);
        return;
    }
    if (this->IsIdle())  //本身是空闲就去获取流
    {
        auto con = std::dynamic_pointer_cast<SigConnection>(conn);
        switch (con->GetRoleState())
        {
            case IDLE:  //目标是空闲，我们就去通知他去推流
                printf("目标空闲\n");
                this->state_ = PULLER;
                this->AddCustom(code);  //添加被控端
                con->AddCustom(code_);  //被控端需要添加控制端
                reply.SetCode(SUCCESSFUL);
                conn_ = conn;  //我们就可以通过这个目标(被控端)连接器来转发消息
                //通知被控端来创建流
                con->Send((char const*)&create_reply, create_reply.len);
                this->Send((char const*)&reply, reply.len);
                break;
            case NONE:
                printf("目标没上线\n");
                reply.SetCode(ERROR);
                this->Send((char const*)&reply, reply.len);
                break;
            case CLOSE:
                printf("目标离线\n");
                reply.SetCode(ERROR);
                this->Send((char const*)&reply, reply.len);
                break;
            case PULLER:  //目标拉流(控制端) 控制端不能控制控制端
                printf("目标忙碌\n");
                reply.SetCode(ERROR);
                this->Send((char const*)&reply, reply.len);
                break;
            case PUSHER:  //推流说明他是被控端，所以我们可以去拉流
                if (con->GetStreamAddress().empty())  //异常
                {
                    printf("目标正在推流，但是流地址异常\n");
                    reply.SetCode(ERROR);
                    this->Send((char const*)&reply, reply.len);
                }
                else  //在推流，而且流地址正常
                {
                    printf("目标正在推流\n");
                    this->state_ = PULLER;
                    this->AddCustom(code);
                    con->AddCustom(code_);
                    this->conn_ = conn;
                    //在推流 流已经存在，就不需要重新创建流，我们只需要播放流；
                    PlayStream_body play_body;
                    play_body.SetCode(SUCCESSFUL);
                    play_body.SetStreamAddress(con->GetStreamAddress());
                    this->Send((char const*)&play_body, play_body.len);
                }
                break;
            default:
                break;
        }
    }
    else  //本身是忙碌
    {
        //返回错误
        reply.SetCode(ERROR);
        this->Send((char const*)&reply, reply.len);
    }
}

void SigConnection::DoCreateStream(packet_head const* data)
{
    PlayStream_body body;
    CreateStreamReply_body* reply = (CreateStreamReply_body*)data;
    auto const streamAddr{reply->result == SUCCESSFUL ? reply->GetStreamAddress() : std::string{}};
    auto const subscribers{this->objects_};
    for (auto const& identifier : subscribers)
    {
        auto const con{std::dynamic_pointer_cast<SigConnection>(
            ConnectionManager::GetInstance()->QueryConn(identifier))};
        if (!con || con->state_ != PULLER || con->conn_.get() != this)
        {
            this->RemoveCustom(identifier);
            continue;
        }
        if (streamAddr.empty())
        {
            con->RemoveCustom(this->code_);
            this->RemoveCustom(identifier);
            body.SetCode(ERROR);
        }
        else
        {
            this->state_ = PUSHER;
            this->streamAddress_ = streamAddr;
            body.SetCode(SUCCESSFUL);
            body.SetStreamAddress(streamAddr);
        }
        con->Send((char const*)&body, body.len);
    }
}
