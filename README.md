# ENET

ECloudAssistant 的 Linux 服务端源码，迁移自 `GOICDZDYLMRXH9QB_20250515144010A008.rar` 中的 `ENET/`。归档自带的旧 `build/` 产物没有迁入。

| 模块 | 可执行文件 | 职责 | 默认监听端口 |
| --- | --- | --- | --- |
| `LoadBanceServer` | `LoadBanceSvr` | 选择登录服务器 | 8523 |
| `LoginServer` | `LoginSvr` | MySQL 用户查询，返回信令服务器地址 | 9867 |
| `SigServer` | `SigSvr` | 识别码注册、建流协调和输入事件转发 | 6539 |
| `RtmpServer` | `RtmpSvr` | RTMP 发布、播放与流会话分发 | 1935 |
| `EdoyunNet` | 静态库 | Linux `epoll`、TCP 连接、定时器和缓冲区 | — |

`TCPServer/` 与 `EdoyunNet/main.cpp` 是演示代码，不参与顶层构建。

## 构建

`ENET` 在 Linux 上编译和运行。使用 Windows 上的 VS Code 时，通过 Remote-SSH 或 Remote-WSL 打开 Linux 上的仓库。按 `Ctrl+Shift+B` 会在当前仓库运行 `scripts/build-linux.sh`，产物位于 `build/make-debug/bin/`。缺少 MariaDB 客户端开发文件时，脚本会在 Linux 用户的缓存目录下载并解包所需依赖。

在 Linux 环境中准备 CMake、Ninja、支持 C++17 的编译器、线程库，以及 MySQL 或 MariaDB 客户端开发文件，然后运行：

```sh
cmake --preset linux-debug
cmake --build --preset linux-debug
```

Release 使用 `linux-release` 预设。没有 Ninja 时可改用 `linux-make-debug` 预设和系统的 Make。可执行文件生成于所选构建目录的 `bin/`，`compile_commands.json` 生成于对应构建目录。VS Code 配置可把编译数据库复制到工作区根目录供 clangd 使用。

若只需先编译不依赖数据库的三个服务，可在配置时使用 `-DENET_BUILD_LOGIN_SERVER=OFF`，例如 `cmake --preset linux-make-debug -DENET_BUILD_LOGIN_SERVER=OFF`。完整登录链仍需要 `LoginSvr`。

## 配置与启停

四个服务共用 [config/servers.conf](config/servers.conf)。每组 `listen_ip` 和 `listen_port` 决定该服务的 IPv4 监听地址和端口。仓库配置使用 Ubuntu 联调机的 `192.168.31.74`。换机器时使用实际网卡地址，同机测试可用 `127.0.0.1`。登录或信令服务监听 `0.0.0.0` 时，需要填写对应的 `advertise_ip`；监听具体地址时，省略该项会通告监听地址。登录服务上报的端口来自 `login.listen_port`，登录成功返回的信令端口来自 `signal.listen_port`。

配置文件使用 `key = value` 格式，`#` 后写注释。每个监听端口应在 `1` 到 `65535` 之间，同一监听地址上的各服务使用不同的端口。

| 配置项 | 用途 |
| --- | --- |
| `load.listen_ip` / `load.listen_port` | 负载服务监听地址和端口 |
| `login.listen_ip` / `login.listen_port` | 登录服务监听地址和端口 |
| `signal.listen_ip` / `signal.listen_port` | 信令服务监听地址和端口 |
| `rtmp.listen_ip` / `rtmp.listen_port` | RTMP 服务监听地址和端口 |
| `login.advertise_ip` / `signal.advertise_ip` | 告知客户端的真实地址。监听 `0.0.0.0` 时必填，否则可省略并使用对应的监听地址 |
| `login.load_ip` | 登录服务连接负载的 IPv4 地址。省略时使用 `load.listen_ip`，负载监听 `0.0.0.0` 时默认连接本机 `127.0.0.1` |

构建完成后，在 Linux 仓库根目录运行以下命令。

```sh
./scripts/services.sh start
./scripts/services.sh status
./scripts/services.sh stop
```

脚本按负载、登录、信令、RTMP 的顺序启动，按相反顺序停止。默认运行记录和服务日志保存在 `build/service-runtime/`。

启动 `LoginSvr` 前，在 `servers.conf` 同目录创建私有的 `mysql.cnf`，并填写 `[client]` 中的 `host`、`port`、`user`、`password`、`database`。仓库默认路径已加入 `.gitignore`。

```sh
test -e config/mysql.cnf || install -m 600 config/mysql.cnf.example config/mysql.cnf
```

以上命令用于首次创建文件。使用自定义 `--config` 路径时，把 `mysql.cnf` 放在所选 `servers.conf` 旁边。登录服务启动时检查文件是否可读，首次处理数据库业务时才连接 MySQL。修改连接配置后重启 `login` 服务。

若 MariaDB 客户端库从缓存目录解包并提示找不到认证插件，在 `[client]` 中用 `plugin-dir` 指定解包后的插件目录。用引号包住含有 `#` 等特殊字符的密码。

单独管理一个服务时，在动作后加 `load`、`login`、`signal` 或 `rtmp`。也可直接在前台运行可执行文件，按 `Ctrl+C` 退出。

```sh
./scripts/services.sh start signal
./scripts/services.sh stop signal
./build/ninja-debug/bin/SigSvr config/servers.conf
```

前台运行时，省略路径会从当前目录读取 `config/servers.conf`。脚本以仓库内的配置为默认值，也可用 `--config FILE` 指定另一份完整配置，用 `--bin-dir DIR` 指定构建产物所在的 `bin/` 目录。重启服务会重新读取配置。

```sh
./scripts/services.sh start --config /path/to/servers.conf --bin-dir build/make-debug/bin
```

`status` 和 `stop` 按脚本记录查找进程。通过 `--state-dir DIR` 指定独立运行目录时，后续管理这组进程也要使用同一目录。

## 与客户端联调前

在 Windows 的 `ECloudAssistant.exe` 同级目录下编辑 `config/servers.conf`。将 `load.ip`、`load.port` 指向负载服务，将 `rtmp.ip`、`rtmp.port` 指向 RTMP 服务。使用 Windows 能访问的 IPv4 和端口，保存后重启客户端。登录和信令入口由服务端按上述配置发送给客户端。

本项目的分阶段学习路线、源码阅读顺序、实验与验收标准见 [项目学习规划](docs/项目学习规划.md)，其中也列出了 ECloudAssistant 客户端的对应阅读入口。
