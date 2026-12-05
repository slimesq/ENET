#include "TcpClient.h"

#include <arpa/inet.h>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <poll.h>
#include <sys/socket.h>
#include <sys/sysinfo.h>
#include <unistd.h>

TcpClient::TcpClient(const ServerEndpoint& destination, const ServerEndpoint& advertisedLogin)
    : destination_(destination)
{
    monitor_info_.SetIp(advertisedLogin.ip);
    monitor_info_.port = advertisedLogin.port;
}

TcpClient::~TcpClient()
{
    Close();
}

void TcpClient::Connect()
{
    sockfd_ = ::socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (sockfd_ < 0)
    {
        return;
    }

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(destination_.port);
    if (inet_pton(AF_INET, destination_.ip.c_str(), &address.sin_addr) != 1)
    {
        Close();
        return;
    }

    if (::connect(sockfd_, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == 0)
    {
        return;
    }
    if (errno == EINPROGRESS)
    {
        connecting_ = true;
        return;
    }
    Close();
}

bool TcpClient::IsConnected()
{
    if (!connecting_)
    {
        return sockfd_ >= 0;
    }

    pollfd status{sockfd_, POLLOUT, 0};
    if (::poll(&status, 1, 0) <= 0)
    {
        return false;
    }
    int error{};
    socklen_t length{sizeof(error)};
    if (getsockopt(sockfd_, SOL_SOCKET, SO_ERROR, &error, &length) != 0 || error != 0)
    {
        Close();
        return false;
    }
    connecting_ = false;
    return true;
}

void TcpClient::Close()
{
    if (sockfd_ >= 0)
    {
        ::close(sockfd_);
        sockfd_ = -1;
    }
    connecting_ = false;
    sent_ = 0;
}

void TcpClient::Report()
{
    if (sockfd_ < 0)
    {
        Connect();
    }
    if (!IsConnected() || (sent_ == 0 && !SampleMemoryUsage()))
    {
        return;
    }

    const auto* data{reinterpret_cast<const char*>(&monitor_info_)};
    const auto remaining{sizeof(monitor_info_) - sent_};
    const auto written{::send(sockfd_, data + sent_, remaining, MSG_NOSIGNAL)};
    if (written > 0)
    {
        const auto count{static_cast<std::size_t>(written)};
        sent_ = count == remaining ? 0 : sent_ + count;
    }
    else if (written == 0 || (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR))
    {
        Close();
    }
}

bool TcpClient::SampleMemoryUsage()
{
    auto* const file{std::fopen("/proc/meminfo", "r")};
    if (!file)
    {
        return false;
    }

    std::size_t capacity{0};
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
        return false;
    }
    const double totalKB{static_cast<double>(info.totalram) * info.mem_unit / 1024.0};
    if (totalKB <= 0 || availableKB > totalKB)
    {
        return false;
    }
    monitor_info_.mem = static_cast<std::uint8_t>((totalKB - availableKB) * 100 / totalKB);
    return true;
}
