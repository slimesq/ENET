#include "../EdoyunNet/EventLoop.h"
#include "SigServer.h"

int main()
{
    EventLoop loop(1);
    auto sig_server = SigServer::Create(&loop);
    if (!sig_server->Start("172.21.205.121", 6539))
    {
        printf("sig server failed\n");
        return 1;
    }
    printf("sig server success\n");
    getchar();
    return 0;
}
