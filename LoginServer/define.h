#ifndef _DEFINE_H_
#define _DEFINE_H_
#include <cstdint>
#include <string>
#include <array>
#include <sys/sysinfo.h>
#include <string.h>
#include "FixedString.h"

#pragma pack(push, 1)
enum Cmd : uint16_t
{
    Monitor,
    ERROR,
    Login,
    Register,
    Destroy,
};

enum ResultCode
{
    S_OK = 0,
    SERVER_ERROR,
    REQUEST_TIMEOUT,
    ALREADY_REGISTERED,
    USER_DISAPPEAR,
    ALREADY_LOGIN,
    VERIFICATION_FAILED
};

struct packet_head
{
    packet_head() : len(-1), cmd(-1)
    {
    }
    uint16_t len;
    uint16_t cmd;
};

struct UserRegister : public packet_head
{
    UserRegister() : packet_head()
    {
        cmd = Register;
        len = sizeof(UserRegister);
    }
    void SetCode(std::string const& _value)
    {
        protocol::setFixedString(this->code, _value);
    }
    std::string GetCode() const
    {
        return protocol::getFixedString(this->code);
    }
    void SetName(std::string const& _value)
    {
        protocol::setFixedString(this->name, _value);
    }
    std::string GetName() const
    {
        return protocol::getFixedString(this->name);
    }
    void SetCount(std::string const& _value)
    {
        protocol::setFixedString(this->count, _value);
    }
    std::string GetCount() const
    {
        return protocol::getFixedString(this->count);
    }
    void SetPasswd(std::string const& _value)
    {
        protocol::setFixedString(this->passwd, _value);
    }
    std::string GetPasswd() const
    {
        return protocol::getFixedString(this->passwd);
    }
    std::array<char, 20> code{};
    std::array<char, 20> name{};
    std::array<char, 12> count{};
    std::array<char, 20> passwd{};
    uint64_t timestamp;
};

struct UserLogin : public packet_head
{
    UserLogin() : packet_head()
    {
        cmd = Login;
        len = sizeof(UserLogin);
    }
    void SetCode(std::string const& _value)
    {
        protocol::setFixedString(this->code, _value);
    }
    std::string GetCode() const
    {
        return protocol::getFixedString(this->code);
    }
    void SetCount(std::string const& _value)
    {
        protocol::setFixedString(this->count, _value);
    }
    std::string GetCount() const
    {
        return protocol::getFixedString(this->count);
    }
    void SetPasswd(std::string const& _value)
    {
        protocol::setFixedString(this->passwd, _value);
    }
    std::string GetPasswd() const
    {
        return protocol::getFixedString(this->passwd);
    }
    std::array<char, 20> code{};
    std::array<char, 12> count{};
    std::array<char, 33> passwd{};  //Md5
    uint64_t timestamp;
};

struct RegisterResult : public packet_head
{
    RegisterResult() : packet_head()
    {
        cmd = Register;
        len = sizeof(RegisterResult);
    }
    ResultCode resultCode;
};

struct LoginResult : public packet_head
{
    LoginResult() : packet_head()
    {
        cmd = Login;
        len = sizeof(LoginResult);
    }
    void SetIp(std::string const& _value)
    {
        protocol::setFixedString(this->ctrSvrIp, _value);
        this->ctrSvrIp.back() = '\0';
    }
    std::string GetIp() const
    {
        return protocol::getFixedString(this->ctrSvrIp);
    }
    ResultCode resultCode;
    uint16_t port{0};
    std::array<char, 16> ctrSvrIp{};
};

struct UserDestroy : public packet_head
{
    UserDestroy() : packet_head()
    {
        cmd = Destroy;
        len = sizeof(UserDestroy);
    }
    void SetCode(std::string const& _value)
    {
        protocol::setFixedString(this->code, _value);
    }
    std::string GetCode() const
    {
        return protocol::getFixedString(this->code);
    }
    std::array<char, 20> code{};
};

struct Monitor_body : public packet_head
{
    Monitor_body() : packet_head()
    {
        cmd = Monitor;
        len = sizeof(Monitor_body);
        ip.fill('\0');
    }
    void SetIp(std::string const& _value)
    {
        protocol::setFixedString(this->ip, _value);
        this->ip.back() = '\0';
    }
    std::string GetIp() const
    {
        return protocol::getFixedString(this->ip);
    }
    uint8_t mem;
    std::array<char, 16> ip;
    uint16_t port;
};
#pragma pack(pop)
#endif
