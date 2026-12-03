#include <cstdint>
#include <array>
#include <string>
#include "FixedString.h"

//需要1字节对齐
#pragma pack(push, 1)

//cmd命令
enum Cmd : uint16_t
{
    JOIN = 5,
    OBTAINSTREAM,
    CREATESTREAM,
    PLAYSTREAM,
    DELETESTREAM,
    MOUSE,
    MOUSEMOVE,
    KEY,
    WHEEL,
};

//应答
enum ResultCode
{
    SUCCESSFUL,
    ERROR,
    REQUEST_TIMEOUT,
    ALREADY_REGISTERED,
    USER_DISAPPEAR,
    ALREADY_LOGIN,
    VERIFICATION_FAILED,
};

//客户端状态
enum RoleState
{
    IDLE,    //说明客户端已经创建房间，而且没有去拉流也没有推流
    NONE,    //S=说明当前客户端没有创建房间
    CLOSE,   //客户端断开连接
    PULLER,  //客户端进入拉流模式
    PUSHER,  //客户端开始推流
};

struct packet_head
{
    packet_head() : len(-1), cmd(-1)
    {
    }
    uint16_t len;
    uint16_t cmd;
};

//包体
//创建房间
struct Join_body : public packet_head
{
    Join_body() : packet_head()
    {
        cmd = JOIN;
        len = sizeof(Join_body);
        id.fill('\0');
    }
    void SetId(std::string const& _value)
    {
        protocol::setFixedString(this->id, _value);
    }
    std::string GetId() const
    {
        return protocol::getFixedString(this->id);
    }
    std::array<char, 10> id;
};
//创建房间应答
struct JoinReply_body : public packet_head
{
    JoinReply_body() : packet_head()
    {
        cmd = JOIN;
        len = sizeof(JoinReply_body);
        result = ERROR;
    }
    //设置结果
    void SetCode(ResultCode const code)
    {
        result = code;
    }
    ResultCode result;
};
//获取流
struct ObtainStream_body : public packet_head
{
    ObtainStream_body() : packet_head()
    {
        cmd = OBTAINSTREAM;
        len = sizeof(ObtainStream_body);
        id.fill('\0');
    }
    void SetId(std::string const& _value)
    {
        protocol::setFixedString(this->id, _value);
    }
    std::string GetId() const
    {
        return protocol::getFixedString(this->id);
    }
    std::array<char, 10> id;
};
//获取流应答
struct ObtainStreamReply_body : public packet_head
{
    ObtainStreamReply_body() : packet_head()
    {
        cmd = OBTAINSTREAM;
        len = sizeof(ObtainStreamReply_body);
        result = ERROR;
    }
    void SetCode(ResultCode const code)
    {
        result = code;
    }
    ResultCode result;
};
//创建流
struct CreateStream_body : public packet_head
{
    CreateStream_body() : packet_head()
    {
        cmd = CREATESTREAM;
        len = sizeof(CreateStream_body);
    }
};
//创建流应答 流地址和结果
struct CreateStreamReply_body : public packet_head
{
    CreateStreamReply_body() : packet_head()
    {
        cmd = CREATESTREAM;
        len = sizeof(CreateStreamReply_body);
        result = ERROR;
        streamAddress.fill('\0');
    }
    void SetStreamAddress(std::string const& _value)
    {
        protocol::setFixedString(this->streamAddress, _value);
    }
    std::string GetStreamAddress() const
    {
        return protocol::getFixedString(this->streamAddress);
    }
    void SetCode(ResultCode const code)
    {
        result = code;
    }
    ResultCode result;
    std::array<char, 70> streamAddress;
};

//播放流 提供播放流地址
struct PlayStream_body : public packet_head
{
    PlayStream_body() : packet_head()
    {
        cmd = PLAYSTREAM;
        len = sizeof(PlayStream_body);
        result = ERROR;
        streamAddress.fill('\0');
    }
    void SetStreamAddress(std::string const& _value)
    {
        protocol::setFixedString(this->streamAddress, _value);
    }
    std::string GetStreamAddress() const
    {
        return protocol::getFixedString(this->streamAddress);
    }
    void SetCode(ResultCode const code)
    {
        result = code;
    }
    ResultCode result;
    std::array<char, 70> streamAddress;
};

struct PlayStreamReply_body : public packet_head
{
    PlayStreamReply_body() : packet_head()
    {
        cmd = PLAYSTREAM;
        len = sizeof(PlayStreamReply_body);
        result = ERROR;
    }
    void SetCode(ResultCode const code)
    {
        result = code;
    }
    ResultCode result;
};

struct DeleteStream_body : public packet_head
{
    DeleteStream_body() : packet_head()
    {
        cmd = DELETESTREAM;
        streamCount = -1;
        len = sizeof(DeleteStream_body);
    }
    void SetStreamCount(int const count)
    {
        streamCount = count;
    }
    int streamCount;  //推流的时候，如果发现拉流数量为0,我们就需要停止推流，如果流数量不为0，就说明还有客户端连接，不能停止推流
};

//鼠标键盘信息
enum MouseType : uint8_t
{
    NoButton = 0,
    LeftButton = 1,
    RightButton = 2,
    MiddleButton = 4,
    XButton1 = 8,
    XButton2 = 16,
};

//鼠标键盘按下还是松开
enum MouseKeyType : uint8_t
{
    PRESS,
    RELEASE,
};

//键盘消息
struct Key_body : public packet_head
{
    Key_body() : packet_head()
    {
        cmd = KEY;
        len = sizeof(Key_body);
    }
    //包体先存操作类型，再存键值
    MouseKeyType type;
    uint16_t key;
};

//滚轮消息
struct Wheel_body : public packet_head
{
    Wheel_body() : packet_head()
    {
        cmd = WHEEL;
        len = sizeof(Wheel_body);
    }
    //滚轮方向，+1 向上，-1 向下
    int8_t wheel;
};

//鼠标移动
struct MouseMove_body : public packet_head
{
    MouseMove_body() : packet_head()
    {
        cmd = MOUSEMOVE;
        len = sizeof(MouseMove_body);
    }
    //需要x,y比值
    uint8_t xl_ratio;
    uint8_t xr_ratio;
    uint8_t yl_ratio;
    uint8_t yr_ratio;
};

struct Mouse_body : public packet_head
{
    Mouse_body() : packet_head()
    {
        cmd = MOUSE;
        len = sizeof(Mouse_body);
    }
    MouseKeyType type;
    MouseType mouseType;
};

#pragma pack(pop)
