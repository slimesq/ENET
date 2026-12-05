#ifndef _TCPSOCKET_H_
#define _TCPSOCKET_H_
#include <cstdint>
#include <string>

class SocketUtil
{
public:
    static void SetNonBlock(int sockfd);
    static void SetBlock(int sockfd);
    static void SetReuseAddr(int sockfd);
    static void SetReusePort(int sockfd);
    static void SetKeepAlive(int sockfd);
    static void SetSendBufSize(int sockfd, int size);
    static void SetRecvBufSize(int sockfd, int size);
};

class TcpSocket
{
public:
    TcpSocket();
    virtual ~TcpSocket();
    TcpSocket(TcpSocket const&) = delete;
    TcpSocket& operator=(TcpSocket const&) = delete;
    int Create();
    bool Bind(std::string ip, uint16_t port);
    bool Listen(int backlog);
    int Accept();
    void Close();
    void ShutdownWrite();
    int GetSocket() const
    {
        return sockfd_;
    }

private:
    int sockfd_ = -1;
};
#endif
