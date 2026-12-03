#ifndef _LOADDEFINE_H_
#define _LOADDEFINE_H_
#include <cstdint>
#include <array>
#include <utility>
#include "../LoginServer/define.h"

#pragma pack(push, 1)
//登录
struct Login_Info : public packet_head
{
    Login_Info() : packet_head()
    {
        cmd = Login;
        len = sizeof(Login_Info);
        timestamp = -1;
    }
    uint64_t timestamp;
};

//登录应答
struct LoginReply : public packet_head
{
    LoginReply() : packet_head()
    {
        cmd = Login;  // 查询失败时设为 ERROR
        len = sizeof(LoginReply);
        port = -1;
        ip.fill('\0');
    }
    uint16_t port;
    std::array<char, 16> ip;
};

#pragma pack(pop)

using MonitorPair = std::pair<int const, Monitor_body>;

struct CmpByValue
{
    bool operator()(MonitorPair const& _left, MonitorPair const& _right) const noexcept
    {
        return _left.second.mem < _right.second.mem;
    }
};

#endif
