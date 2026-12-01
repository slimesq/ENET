#include <iostream>
#include "EventLoop.h"
#include "TcpServer.h"

int main()
{
    EventLoop loop(2);
    TcpServer server{&loop};
    if (!server.Start("127.0.0.1", 1996))
    {
        std::cout << "server failed" << std::endl;
        return 1;
    }
    std::cout << "server start" << std::endl;
    getchar();
    server.Stop();
    std::cout << "server terminate" << std::endl;
    return 0;
}
