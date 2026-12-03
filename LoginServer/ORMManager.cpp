#include "ORMManager.h"
#include <chrono>
#include <cstdlib>
#include <stdexcept>

std::unique_ptr<ORMManager> ORMManager::instance_ = nullptr;

ORMManager::ORMManager()
{
    //初始化mysql
    mysql_init(&mysql_);

    //连接数据库
    char const* password = std::getenv("ENET_DB_PASSWORD");
    if (password == nullptr)
    {
        throw std::runtime_error("ENET_DB_PASSWORD is not set");
    }
    if (mysql_real_connect(&mysql_, "127.0.0.1", "root", password, "users", 3306, NULL, 0) == NULL)
    {
        throw std::runtime_error(mysql_error(&mysql_));
    }
    printf("连接成功\n");
}

ORMManager::~ORMManager()
{
    mysql_close(&mysql_);
}

ORMManager* ORMManager::GetInstance()
{
    static std::once_flag flag;
    std::call_once(flag, [&]() {
        instance_.reset(new ORMManager());  //只会创建一次
    });
    return instance_.get();
}

bool ORMManager::UserRegister(char const* name,
                              char const* account,
                              char const* password,
                              char const* usercode,
                              char const* sig_server)
{
    //获取当前时间
    auto now = std::chrono::system_clock::now();
    auto nowTimestamp =
        std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch()).count();
    return insertClient(name, account, password, usercode, 0, nowTimestamp, sig_server);
}

std::optional<bool> ORMManager::UserLogin(char const* _usercode)
{
    return this->selectClientByUsercode(_usercode);
}

void ORMManager::UserDestroy(char const* usercode)
{
    return deleteClientByUsercode(usercode);
}

bool ORMManager::insertClient(char const* name,
                              char const* account,
                              char const* password,
                              char const* usercode,
                              int online,
                              long recently_login,
                              char const* sig_server)
{
    //新增一个行
    char query[1024];
    sprintf(
        query,
        "INSERT INTO clients (USER_NAME, USER_ACOUNT, USER_PASSWD, USER_CODE, USER_ONLINE, "
        "USER_RECENTLY_LOGIN, USER_SVR_MOUNT) VALUES ('%s', '%s', '%s', '%s', '%d', '%ld', '%s')",
        name,
        account,
        password,
        usercode,
        online,
        recently_login,
        sig_server);
    if (mysql_query(&mysql_, query))
    {
        //大于0失败
        printf("Insert failed: %s\n", mysql_error(&mysql_));
        return false;
    }
    printf("Insert successful\n");
    return true;
}

bool ORMManager::updateClient(std::string const& _usercode, long _recentlyLogin)
{
    std::string escapedCode{};
    escapedCode.resize(_usercode.size() * 2 + 1);
    auto const length{mysql_real_escape_string(
        &this->mysql_, escapedCode.data(), _usercode.data(), _usercode.size())};
    if (length == static_cast<unsigned long>(-1))
    {
        printf("Update failed: %s\n", mysql_error(&this->mysql_));
        return false;
    }
    escapedCode.resize(length);

    std::string const query{
        "UPDATE clients SET USER_ONLINE = 1, USER_RECENTLY_LOGIN = " +
        std::to_string(_recentlyLogin) + " WHERE USER_CODE = '" + escapedCode + "'"};
    if (mysql_query(&this->mysql_, query.c_str()))
    {
        printf("Update failed: %s\n", mysql_error(&this->mysql_));
        return false;
    }
    return mysql_affected_rows(&this->mysql_) > 0;
}

void ORMManager::deleteClientByUsercode(char const* usercode)
{
    char query[1024];
    sprintf(query, "DELETE FROM clients WHERE USER_CODE = '%s'", usercode);
    if (mysql_query(&mysql_, query))
    {
        //大于0失败
        printf("Delete failed: %s\n", mysql_error(&mysql_));
        return;
    }
    else
    {
        printf("Delete successful\n");
    }
}

std::optional<bool> ORMManager::selectClientByUsercode(char const* _usercode)
{
    char query[1024];
    sprintf(query, "SELECT USER_ONLINE FROM clients WHERE USER_CODE = '%s'", _usercode);
    printf("selectClientByUsercode\r\n");
    if (mysql_query(&this->mysql_, query))
    {
        printf("Select failed: %s\n", mysql_error(&this->mysql_));
        return std::nullopt;
    }

    auto* const result{mysql_store_result(&this->mysql_)};
    if (!result)
    {
        return std::nullopt;
    }

    std::optional<bool> online{};
    auto const row{mysql_fetch_row(result)};
    if (row)
    {
        online = row[0] && std::atoi(row[0]) != 0;
    }
    mysql_free_result(result);
    return online;
}
