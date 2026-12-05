#include "ServerConfig.h"

#include <arpa/inet.h>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string_view>
#include <unordered_map>

namespace
{
constexpr std::string_view AnyIp = "0.0.0.0";

std::string_view Trim(std::string_view text)
{
    const auto first = text.find_first_not_of(" \t\r");
    if (first == std::string_view::npos)
    {
        return {};
    }
    return text.substr(first, text.find_last_not_of(" \t\r") - first + 1);
}

struct Setting
{
    std::string value;
    std::size_t line = 0;
};

class ConfigReader
{
public:
    explicit ConfigReader(const std::string& path) : path_(path)
    {
        std::ifstream input(path_);
        if (!input)
        {
            Fail(0, "cannot open configuration file");
        }
        std::string line;
        std::size_t lineNumber = 0;
        while (std::getline(input, line))
        {
            ++lineNumber;
            const auto content = Trim(std::string_view(line).substr(0, line.find('#')));
            if (content.empty())
            {
                continue;
            }
            const auto equals = content.find('=');
            if (equals == std::string_view::npos)
            {
                Fail(lineNumber, "expected key=value");
            }

            const std::string key(Trim(content.substr(0, equals)));
            const auto setting = settings_.find(key);
            if (setting == settings_.end())
            {
                Fail(lineNumber, "unknown setting '" + key + "'");
            }
            if (setting->second.line != 0)
            {
                Fail(lineNumber, "duplicate setting '" + key + "'");
            }
            const auto value = Trim(content.substr(equals + 1));
            if (value.empty())
            {
                Fail(lineNumber, "empty value for '" + key + "'");
            }
            setting->second = {std::string(value), lineNumber};
        }
        if (input.bad() || !input.eof())
        {
            Fail(0, "cannot read configuration file");
        }
    }

    ServerEndpoint Endpoint(const std::string& service) const
    {
        return {Ip(service + ".listen_ip", true), Port(service + ".listen_port")};
    }

    std::string AdvertiseIp(const std::string& key, const std::string& listenIp) const
    {
        const auto& setting = settings_.at(key);
        if (setting.line == 0 && listenIp == AnyIp)
        {
            Fail(0, "missing setting '" + key + "' for wildcard listener");
        }
        return Ip(key, false, listenIp);
    }

    std::string Ip(const std::string& key, bool allowWildcard, const std::string& fallback = {}) const
    {
        const auto& setting = settings_.at(key);
        if (setting.line == 0)
        {
            if (fallback.empty())
            {
                Fail(0, "missing setting '" + key + "'");
            }
            return fallback;
        }

        in_addr address{};
        if (setting.value.find('\0') != std::string::npos ||
            inet_pton(AF_INET, setting.value.c_str(), &address) != 1)
        {
            Fail(setting.line, "expected a numeric IPv4 address for '" + key + "'");
        }
        const auto hostAddress = ntohl(address.s_addr);
        if ((!allowWildcard && hostAddress == INADDR_ANY) ||
            hostAddress == INADDR_BROADCAST || IN_MULTICAST(hostAddress))
        {
            Fail(setting.line, "IPv4 address is not usable for '" + key + "'");
        }
        return setting.value;
    }

private:
    std::uint16_t Port(const std::string& key) const
    {
        const auto& setting = settings_.at(key);
        if (setting.line == 0)
        {
            Fail(0, "missing setting '" + key + "'");
        }
        unsigned port = 0;
        const auto* end = setting.value.data() + setting.value.size();
        const auto result = std::from_chars(setting.value.data(), end, port);
        if (result.ec != std::errc{} || result.ptr != end || port == 0 || port > 65535)
        {
            Fail(setting.line, "expected a TCP port from 1 to 65535 for '" + key + "'");
        }
        return static_cast<std::uint16_t>(port);
    }

    [[noreturn]] void Fail(std::size_t line, const std::string& message) const
    {
        const auto location = line == 0 ? path_ : path_ + ":" + std::to_string(line);
        throw std::runtime_error(location + ": " + message);
    }

    std::string path_;
    std::unordered_map<std::string, Setting> settings_{
        {"load.listen_ip", {}},
        {"load.listen_port", {}},
        {"login.listen_ip", {}},
        {"login.listen_port", {}},
        {"login.advertise_ip", {}},
        {"login.load_ip", {}},
        {"signal.listen_ip", {}},
        {"signal.listen_port", {}},
        {"signal.advertise_ip", {}},
        {"rtmp.listen_ip", {}},
        {"rtmp.listen_port", {}},
    };
};
} // namespace

ServerConfig ServerConfig::Load(const std::string& path)
{
    const ConfigReader reader(path);
    ServerConfig config;
    config.load = reader.Endpoint("load");
    config.login = reader.Endpoint("login");
    config.signal = reader.Endpoint("signal");
    config.rtmp = reader.Endpoint("rtmp");
    config.loginAdvertiseIp = reader.AdvertiseIp("login.advertise_ip", config.login.ip);
    config.signalAdvertiseIp = reader.AdvertiseIp("signal.advertise_ip", config.signal.ip);
    config.loginLoadIp =
        reader.Ip("login.load_ip", false, config.load.ip == AnyIp ? "127.0.0.1" : config.load.ip);
    config.mysqlOptionsPath =
        std::filesystem::absolute(std::filesystem::path(path).parent_path() / "mysql.cnf").string();
    return config;
}
