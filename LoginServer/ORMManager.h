#ifndef _ORMMANAGER_H_
#define _ORMMANAGER_H_
#include <memory>
#include <mutex>
#include <mysql.h>
#include <optional>
#include <string>

class ORMManager
{
public:
    ~ORMManager();
    static ORMManager* GetInstance(const std::string& mysqlOptionsPath);  //全局实例
    bool UserRegister(char const* name,
                      char const* account,
                      char const* password,
                      char const* usercode,
                      char const* sig_server);
    std::optional<bool> UserLogin(char const* _usercode);
    void UserDestroy(char const* usercode);
    bool insertClient(char const* name,
                      char const* account,
                      char const* password,
                      char const* usercode,
                      int online,
                      long recently_login,
                      char const* sig_server);
    bool updateClient(const std::string& userCode, long loginTime, bool online = true);

protected:
    void deleteClientByUsercode(char const* usercode);
    std::optional<bool> selectClientByUsercode(char const* _usercode);

private:
    explicit ORMManager(const std::string& mysqlOptionsPath);
    MYSQL mysql_;

private:
    static std::unique_ptr<ORMManager> instance_;
};
#endif
