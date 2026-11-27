#include "TcpClient.h"
#include <cstdio>
#include <cstdlib>
#include <sys/socket.h>
#include <sys/sysinfo.h>
#include <arpa/inet.h>
#include <unistd.h>

TcpClient::TcpClient() : sockfd_{-1}
{
}

void TcpClient::Create()
{
    //创建socket
    sockfd_ = ::socket(AF_INET, SOCK_STREAM, 0);
    Monitor_info_.SetIp("172.21.205.121");
    Monitor_info_.port = 9867;
}

bool TcpClient::Connect(std::string ip, uint16_t port)
{
    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = inet_addr(ip.c_str());

    int len = sizeof(sockaddr_in);

    //连接
    if (::connect(sockfd_, (sockaddr*)&addr, len) == -1)
    {
        printf("connect error\n");
        return false;
    }
    return true;
}

void TcpClient::Close()
{
    if (sockfd_)
    {
        ::close(sockfd_);
    }
}

TcpClient::~TcpClient()
{
    Close();
}

void TcpClient::getMonitorInfo()
{
    get_mem_usage();
}

void TcpClient::get_mem_usage()
{
    auto* const file{std::fopen("/proc/meminfo", "r")};
    if (!file)
    {
        printf("open /proc/meminfo failed\n");
        return;
    }

    size_t capacity{0};
    char* line{nullptr};
    long long availableKB{-1};
    while (getline(&line, &capacity, file) != -1)
    {
        if (std::sscanf(line, "MemAvailable: %lld", &availableKB) == 1)
        {
            break;
        }
    }
    std::free(line);
    std::fclose(file);

    struct sysinfo info{};
    if (availableKB < 0 || ::sysinfo(&info) != 0)
    {
        return;
    }
    const double totalKB{static_cast<double>(info.totalram) * info.mem_unit / 1024.0};
    if (totalKB <= 0 || availableKB > totalKB)
    {
        return;
    }
    const double usage{(totalKB - availableKB) * 100 / totalKB};
    this->Monitor_info_.mem = static_cast<uint8_t>(usage);
    this->Send(reinterpret_cast<uint8_t*>(&this->Monitor_info_), this->Monitor_info_.len);
}

void TcpClient::Send(uint8_t* data, uint32_t size)
{
    int len = 0;
    int index = 0;
    while (index != size)
    {
        len = ::send(sockfd_, data + index, size - index, 0);
        if (len < 0)
        {
            break;
        }
        index += len;
    }
}
