#include "../EdoyunNet/TcpConnection.h"
#include "ServerConfig.h"
#include "define.h"

class LoginConnection : public TcpConnection
{
public:
    LoginConnection(TaskScheduler* scheduler, int socket, const ServerEndpoint& signalEndpoint);
    ~LoginConnection();

protected:
    bool IsTimeout(uint64_t timestamp);
    bool OnRead(BufferReader& buffer);
    void HandleMessage(BufferReader& buffer);

private:
    void HandleRegister(packet_head const* data);
    void HandleLogin(packet_head const* data);
    void HandleDestroy(packet_head const* data);
    const ServerEndpoint signal_endpoint_;
};
