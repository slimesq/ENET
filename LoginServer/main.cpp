#include <stdio.h>
#include "../EdoyunNet/EventLoop.h"
#include "LoginServer.h"

int main()
{
    EventLoop loop(1);
    auto login_server = LoginServer::Create(&loop);
    if (!login_server->Start("172.21.205.121", 9867))
    {
        printf("LoginServer server failed\n");
        return 1;
    }
    printf("LoginServer server success\n");
    getchar();
    return 0;
}
