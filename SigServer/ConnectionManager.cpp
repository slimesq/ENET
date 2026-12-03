#include "ConnectionManager.h"

std::unique_ptr<ConnectionManager> ConnectionManager::instance_ = nullptr;

ConnectionManager::ConnectionManager()
{
}

ConnectionManager::~ConnectionManager()
{
    Close();
}

ConnectionManager* ConnectionManager::GetInstance()
{
    static std::once_flag flag;
    std::call_once(flag, [&]() {
        instance_.reset(new ConnectionManager());  //只会创建一次
    });
    return instance_.get();
}

void ConnectionManager::AddConn(std::string const& identifier, TcpConnection::Ptr const conn)
{
    if (identifier.empty())
    {
        return;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    this->connMaps_.try_emplace(identifier, conn);
}

void ConnectionManager::RmvConn(std::string const& identifier)
{
    if (identifier.empty())
    {
        return;
    }

    std::lock_guard<std::mutex> lock(mutex_);
    this->connMaps_.erase(identifier);
}

TcpConnection::Ptr ConnectionManager::QueryConn(std::string const& identifier)
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = connMaps_.find(identifier);
    if (it != connMaps_.end())
    {
        return it->second;
    }
    return nullptr;
}

void ConnectionManager::Close()
{
    connMaps_.clear();
}
