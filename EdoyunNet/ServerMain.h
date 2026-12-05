#ifndef ENET_SERVER_MAIN_H
#define ENET_SERVER_MAIN_H

#include <cstdint>
#include <cstring>
#include <exception>
#include <iostream>
#include <pthread.h>
#include <signal.h>

#include "EventLoop.h"
#include "ServerConfig.h"

template <typename CreateServer>
int RunServer(int argc, char** argv, const char* name, std::uint32_t threads,
              ServerEndpoint ServerConfig::* endpoint, CreateServer createServer)
{
    const bool help{argc == 2 && (std::strcmp(argv[1], "--help") == 0 ||
                                  std::strcmp(argv[1], "-h") == 0)};
    if (help || argc > 2)
    {
        std::cerr << "Usage: " << name << " [config-file]\n"
                  << "Default config: config/servers.conf\n";
        return help ? 0 : 2;
    }

    try
    {
        const auto config{ServerConfig::Load(argc == 2 ? argv[1] : "config/servers.conf")};
        const auto& address{config.*endpoint};

        // Register the mask before starting workers so only the main thread handles shutdown.
        sigset_t signals;
        sigemptyset(&signals);
        sigaddset(&signals, SIGINT);
        sigaddset(&signals, SIGTERM);
        const int maskError{pthread_sigmask(SIG_BLOCK, &signals, nullptr)};
        if (maskError != 0)
        {
            std::cerr << name << ": could not block signals: " << std::strerror(maskError)
                      << '\n';
            return 1;
        }

        EventLoop loop(threads);
        auto server{createServer(&loop, config)};
        const auto stopServer = [&]() {
            loop.Stop();
            server->Stop();
        };

        int status{1};
        try
        {
            if (!server->Start(address.ip, address.port))
            {
                std::cerr << name << ": failed to listen on " << address.ip << ':' << address.port
                          << '\n';
            }
            else
            {
                std::cout << name << " listening on " << address.ip << ':' << address.port
                          << std::endl;
                int signal{};
                const int error{sigwait(&signals, &signal)};
                if (error == 0)
                {
                    std::cout << name << " stopping" << std::endl;
                    status = 0;
                }
                else
                {
                    std::cerr << name << ": sigwait failed: " << std::strerror(error) << '\n';
                }
            }
        }
        catch (...)
        {
            stopServer();
            throw;
        }
        stopServer();
        return status;
    }
    catch (const std::exception& error)
    {
        std::cerr << name << ": " << error.what() << '\n';
        return 1;
    }
}

#endif
