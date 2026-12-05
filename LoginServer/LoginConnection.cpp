#include "LoginConnection.h"
#include "ORMManager.h"
#include <chrono>
#include <cstdio>
#include <exception>
#include <utility>
#define TIMEOUT 60

LoginConnection::LoginConnection(TaskScheduler* scheduler, int socket,
                                 const ServerEndpoint& signalEndpoint,
                                 const std::string& mysqlOptionsPath)
    : TcpConnection(scheduler, socket),
      signal_endpoint_(signalEndpoint),
      mysql_options_path_(mysqlOptionsPath)
{
    this->SetReadCallback([this](std::shared_ptr<TcpConnection>, BufferReader& buffer) {
        try
        {
            return this->OnRead(buffer);
        }
        catch (const std::exception& error)
        {
            std::fprintf(stderr, "LoginSvr: %s\n", error.what());
            return false;
        }
    });
    this->SetCloseCallback([this](const std::shared_ptr<TcpConnection>&) {
        if (logged_in_code_)
        {
            try
            {
                ORMManager::GetInstance(mysql_options_path_)
                    ->updateClient(*logged_in_code_, logged_in_at_, false);
            }
            catch (const std::exception& error)
            {
                std::fprintf(stderr, "LoginSvr: session cleanup failed: %s\n", error.what());
            }
        }
    });
}

LoginConnection::~LoginConnection() = default;

bool LoginConnection::OnRead(BufferReader& buffer)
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

void LoginConnection::HandleMessage(BufferReader& buffer)
{
    if (buffer.ReadableBytes() < sizeof(packet_head))
    {
        return;
    }
    auto const* head{reinterpret_cast<packet_head const*>(buffer.Peek())};
    if (buffer.ReadableBytes() < head->len)
    {
        return;
    }
    switch (head->cmd)
    {
        case Login:
            this->HandleLogin(head);
            break;
        case Register:
            this->HandleRegister(head);
            break;
        case Destroy:
            this->HandleDestroy(head);
            break;
        default:
            break;
    }
    //更新buffer
    buffer.Retrieve(head->len);
}

bool LoginConnection::IsTimeout(uint64_t timestamp)  //true就是超时
{
    //获取当前时间
    auto now = std::chrono::system_clock::now();
    auto nowTimestamp =
        std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch()).count();

    //计算差值
    auto const current{static_cast<uint64_t>(nowTimestamp)};
    return (current < timestamp ? timestamp - current : current - timestamp) > TIMEOUT;
}

void LoginConnection::HandleRegister(packet_head const* data)
{
    RegisterResult reply;
    //我们需要判断用户是否注册
    UserRegister* login = (UserRegister*)data;
    uint64_t time = login->timestamp;
    if (IsTimeout(time))
    {
        reply.resultCode = REQUEST_TIMEOUT;
    }
    else
    {
        std::string code = login->GetCode();
        //通过数据库来查询code是否存在
        auto* const orm{ORMManager::GetInstance(mysql_options_path_)};
        auto const online{orm->UserLogin(code.c_str())};
        if (!online.has_value())  //未注册
        {
            auto const registered{orm->UserRegister(login->GetName().c_str(),
                                                    login->GetCount().c_str(),
                                                    login->GetPasswd().c_str(),
                                                    code.c_str(),
                                                    signal_endpoint_.ip.c_str())};
            reply.resultCode = registered ? S_OK : SERVER_ERROR;
        }
        else
        {
            reply.resultCode = ALREADY_REGISTERED;
        }
    }
    this->Send((char const*)&reply, reply.len);
}

void LoginConnection::HandleLogin(packet_head const* data)
{
    LoginResult reply;
    UserLogin* login = (UserLogin*)data;
    uint64_t time = login->timestamp;
    printf("time: %ld\n", time);
    if (logged_in_code_)
    {
        reply.resultCode = ALREADY_LOGIN;
    }
    else if (IsTimeout(time))
    {
        reply.resultCode = REQUEST_TIMEOUT;
    }
    else
    {
        //我们需要判断用户是否存在
        std::string code = login->GetCode();
        //通过数据库来查询code是否存在
        auto* const orm{ORMManager::GetInstance(mysql_options_path_)};
        auto const online{orm->UserLogin(code.c_str())};
        if (!online.has_value())  //用户未注册
        {
            reply.resultCode = SERVER_ERROR;
        }
        else
        {
            //判断用户是否一级登录
            if (*online)  //在线
            {
                printf("online \n");
                reply.resultCode = ALREADY_LOGIN;
            }
            else
            {
                auto const now{std::chrono::system_clock::now()};
                auto const nowTimestamp{
                    std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch())
                        .count()};
                if (orm->updateClient(code, nowTimestamp))
                {
                    logged_in_code_.emplace(std::move(code));
                    logged_in_at_ = nowTimestamp;
                    printf("login \n");
                    reply.resultCode = S_OK;
                    reply.SetIp(signal_endpoint_.ip);
                    reply.port = signal_endpoint_.port;
                    printf("fanhui ip:%s\r\n", reply.GetIp().c_str());
                }
                else
                {
                    reply.resultCode = SERVER_ERROR;
                }
            }
        }
    }

    this->Send((char const*)&reply, reply.len);
}

void LoginConnection::HandleDestroy(packet_head const* data)
{
    //注销
    UserDestroy* destroy = (UserDestroy*)data;
    ORMManager::GetInstance(mysql_options_path_)->UserDestroy(destroy->GetCode().c_str());
}
