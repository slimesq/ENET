#include "ORMManager.h"
#include <chrono>
#include <cstdlib>
#include <dlfcn.h>
#include <filesystem>
#include <stdexcept>

namespace
{
void ConfigureMariaDbPlugins(MYSQL* connection)
{
    const char* overridePath = std::getenv("MARIADB_PLUGIN_DIR");
    if (overridePath && *overridePath)
    {
        return;
    }

    Dl_info library{};
    const void* mysqlInit = dlsym(RTLD_DEFAULT, "mysql_init");
    if (!mysqlInit || dladdr(mysqlInit, &library) == 0 || !library.dli_fname)
    {
        return;
    }

    std::error_code error;
    const auto libraryPath = std::filesystem::canonical(library.dli_fname, error);
    if (error || libraryPath.filename().string().rfind("libmariadb.so", 0) != 0)
    {
        return;
    }

    // Debian packages install Connector/C plugins alongside libmariadb.so.
    const auto pluginDir = libraryPath.parent_path() / "libmariadb3" / "plugin";
    if (std::filesystem::is_directory(pluginDir, error) &&
        mysql_options(connection, MYSQL_PLUGIN_DIR, pluginDir.c_str()) != 0)
    {
        throw std::runtime_error("cannot set MariaDB client plugin directory");
    }
}
} // namespace

std::unique_ptr<ORMManager> ORMManager::instance_ = nullptr;

ORMManager::ORMManager(const std::string& mysqlOptionsPath)
{
    std::unique_ptr<MYSQL, decltype(&mysql_close)> connection(mysql_init(&mysql_), &mysql_close);
    if (!connection)
    {
        throw std::runtime_error("cannot initialize MySQL client");
    }
    if (mysql_options(connection.get(), MYSQL_READ_DEFAULT_FILE, mysqlOptionsPath.c_str()) != 0)
    {
        throw std::runtime_error("cannot set MySQL option file: " + mysqlOptionsPath);
    }
    ConfigureMariaDbPlugins(connection.get());
    if (!mysql_real_connect(connection.get(), nullptr, nullptr, nullptr, nullptr, 0, nullptr, 0))
    {
        throw std::runtime_error(mysql_error(connection.get()));
    }
    connection.release();
    printf("连接成功\n");
}

ORMManager::~ORMManager()
{
    mysql_close(&mysql_);
}

ORMManager* ORMManager::GetInstance(const std::string& mysqlOptionsPath)
{
    static std::once_flag flag;
    std::call_once(flag, [&mysqlOptionsPath]() {
        instance_.reset(new ORMManager(mysqlOptionsPath));  //只会创建一次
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

bool ORMManager::updateClient(const std::string& userCode, long loginTime, bool online)
{
    std::string escapedCode{};
    escapedCode.resize(userCode.size() * 2 + 1);
    auto const length{mysql_real_escape_string(
        &this->mysql_, escapedCode.data(), userCode.data(), userCode.size())};
    if (length == static_cast<unsigned long>(-1))
    {
        printf("Update failed: %s\n", mysql_error(&this->mysql_));
        return false;
    }
    escapedCode.resize(length);

    std::string query;
    if (online)
    {
        query = "UPDATE clients SET USER_ONLINE = 1, USER_RECENTLY_LOGIN = " +
                std::to_string(loginTime) + " WHERE USER_CODE = '" + escapedCode +
                "' AND COALESCE(USER_ONLINE, 0) = 0";
    }
    else
    {
        query = "UPDATE clients SET USER_ONLINE = 0 WHERE USER_CODE = '" + escapedCode +
                "' AND USER_ONLINE = 1 AND USER_RECENTLY_LOGIN = " + std::to_string(loginTime);
    }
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
