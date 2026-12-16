<p align="center">
  <img src="resources/logo-108.png" alt="智朵软联打印客户端" width="96">
</p>

<h1 align="center">智朵软联打印客户端</h1>

<p align="center">
面向商户门店的 Windows 桌面云打印客户端 · C++17 / Qt 5.15
</p>

<p align="center">
<a href="https://github.com/ZhiduoSAAS/print">GitHub 仓库</a> ·
<a href="https://github.com/ZhiduoSAAS/print/issues">问题反馈</a> ·
<a href="LICENSE">Apache-2.0 License</a>
</p>

---

## 简介

**智朵软联打印客户端**安装在商户门店的 Windows 电脑上。登录 SaaS 账号后，客户端通过
原生 WebSocket 二进制协议连接 Go 网关，接收云端下发的打印任务并在本机打印机上完成
出纸；同时在本机提供一个固定的 HTTPS 桥接服务，SaaS 网页可以直接探测客户端状态、
查询打印机并发起立即打印。

一个客户端可以绑定一个发货门店，只处理该门店的任务；未绑定时按商户维度接收任务。
客户端支持开机自启、后台驻留托盘、运行时下发本地 HTTPS 证书以及独立的静默自动更新器。

### 工作原理

```text
                原生 WebSocket 二进制协议 v2
  ┌──────────────┐  打印任务 / 心跳 / 结果回传  ┌──────────────────┐
  │  Go 网关 /   │ ◀──────────────────────────▶ │ 智朵软联打印客户端 │
  │  SaaS 服务   │                              │   (Windows 本机)  │
  └──────────────┘                              └────────┬─────────┘
                                                         │
  ┌──────────────┐  https://local.saimole.cn:8483        │
  │  SaaS 网页   │ ──────────────────────────────────────┤
  └──────────────┘     状态 / 打印机 / 立即打印            ▼
                                                   Windows 打印机
```

## 功能特性

**账号与运行**

- 账号密码登录、记住密码、自动登录；token 失效（401）时自动重新登录，失败则回到登录页
- 开机自启、系统托盘常驻；开机自启且配置正常（可登录、已绑定门店）时静默进入托盘
- 设置窗口合并贺卡样式与常规设置，底部显示登录名、登录时间、运行时长、版本号
- 退出登录、手动检查更新、运行日志查看

**云端打印**

- 连接 Go 网关心跳/事件协议（原生 WebSocket 二进制 v2），断线自动重连
- 接收 `print:job`（贺卡 `card` / 测试页 `test` / 订单小票 `order`），回传 `print:result`
- 上报本机打印机列表、贺卡样式与绑定的发货门店
- 打印队列在独立工作线程执行，不阻塞界面；支持断线期间任务排队/重试

**门店绑定**

- 一台客户端只能绑定一个发货门店，只打印该门店的任务；`branch_id = 0` 的商户级任务
  （如测试页）在已绑定时仍会处理
- 门店列表从服务端拉取并缓存到本地 `settings.ini`，打开设置页先展示缓存再后台刷新；
  开机自启驻留托盘时不请求门店列表
- 已登录但未绑定门店时弹出提示并在设置页红字引导

**贺卡与 HTML 渲染**

- 贺卡样式：尺寸（毫米）、普通 / 左右翻折 / 上下翻折、字体、字号、行距、内容边距、
  特殊字符过滤，右侧实时预览与测试打印
- HTML 贺卡：`content.html` 使用 Qt 富文本引擎渲染（内联样式、`<style>` 块、
  `data:` 内联图片），按 CSS 96dpi 排版后缩放到打印机分辨率
- `Microsoft Print to PDF` 虚拟打印机自动输出到 `文档\智朵打印\贺卡_*.pdf`；
  XPS 虚拟打印机不支持静默打印，会快速返回失败

**本地 HTTPS 桥接**

- 固定监听 `127.0.0.1:8483`，提供 `/status`、`/printers`、`/print.js`、`/print`
- 证书由证书接口在运行时下发，私钥使用 Windows DPAPI 加密缓存，到期前自动续期；
  安装包与仓库不携带任何证书或私钥
- 无需登录云端即可响应本地状态/打印机探测（只要证书可用）

**字体、日志与更新**

- 手写字体列表来自服务端下发，支持下载、安装与本地缓存，启动时自动注册到 Qt
- 日志写入安装目录 `data\logs\`
- 独立的 `ZhiDuoUpdater.exe`：启动即检查更新，弹窗确认后通过本地 IPC 让客户端退出，
  静默安装新包（`/S`）并自动重启

## 技术栈

| 组件 | 说明 |
|---|---|
| C++17 | 主要开发语言 |
| Qt 5.15.2 | Core / Network / WebSockets / Gui / Widgets / PrintSupport |
| OpenSSL 1.1.1 | Qt TLS 后端、证书查询载荷 AES-256-GCM 解密 |
| CMake ≥ 3.16 + Ninja | 构建系统，MSVC 2019+ |
| Win32 API | 打印机枚举、DPAPI、开机自启、系统托盘 |
| NSIS 3.x | Windows 安装包 |
| Python 3 | `tools/deploy.py` 部署运行库（仅开发/打包使用） |

## 目录结构

```text
src/
  App.*               进程组装、本地退出 IPC、启动与托盘逻辑
  Config.*            本地配置、默认端点与配置缓存
  ConfigFile.*        config.env（证书域名 / 查询密钥）加载
  Logger.*            日志落盘
  main.cpp            程序入口
  net/                登录、二进制协议、WebSocket 客户端、门店服务、云端编排
  print/              打印机枚举、贺卡/HTML 渲染、打印队列
  local/              证书查询与缓存、本地 HTTPS 服务
  ui/                 登录、设置、贺卡样式、字体下载、托盘
  update/             更新检查与独立更新器
  util/               路径、DPAPI、字体安装、开机自启、图标、样式、设备名
resources/            logo、print.js、qrc、exe 图标
tests/                协议黄金帧、证书解密、HTML 渲染自测
docs/                 BUILD.md、本地集成接口.md
packaging/            NSIS 安装脚本与安装包构建脚本
tools/deploy.py       部署 Qt / MSVC CRT / OpenSSL 运行库
```

## 快速开始

### 环境要求

- Windows 7 SP1 及以上（当前构建目标为 x64；32 位可使用 `msvc2019` Qt kit）
- Visual Studio 2019 及以上（MSVC 工具链 + Windows SDK）
- Qt 5.15.2 `msvc2019_64`（需包含 Core、Network、WebSockets、Gui、Widgets、PrintSupport）
- OpenSSL 1.1.1 开发库
- CMake ≥ 3.16、Ninja
- Python 3（仅在运行 `tools/deploy.py` 时需要）
- NSIS 3.x（仅打包安装包时需要）

### 获取代码

```bash
git clone https://github.com/ZhiduoSAAS/print.git
cd cloud-print
```

### 构建（dev 测试通道）

在 x64 Native Tools 命令行（或已执行 `vcvars64.bat` 的终端）中执行：

```bat
cmake -S . -B build64 -G Ninja ^
  -DCMAKE_BUILD_TYPE=Release ^
  -DCMAKE_PREFIX_PATH=C:\Qt\5.15.2\msvc2019_64 ^
  -DOPENSSL_ROOT_DIR=C:\OpenSSL-Win64 ^
  -DZHIDUO_BUILD_CHANNEL=dev
cmake --build build64
python tools\deploy.py build64
```

产物位于 `build64\`：

- `ZhiDuoPrintClient.exe` — 主程序
- `ZhiDuoUpdater.exe` — 独立更新器
- `config.env` — 由 CMake 生成的本地证书配置（若已设置环境变量）

`tools\deploy.py` 会收集 Qt 运行库与插件、MSVC CRT、OpenSSL DLL。可用环境变量
`QTDIR`、`OPENSSL_BIN`、`MSVC_CRT` 覆盖本机默认路径。

> 如果使用 Visual Studio 生成器（`-G "Visual Studio 16 2019" -A x64`），产物在
> `build64\Release\`。`deploy.py` 默认按 Ninja 单配置目录布局查找 exe。
>
> **重要**：拉取包含结构体/头文件变更的提交后，请执行干净构建
> `cmake --build build64 --clean-first`，避免增量目标文件 ABI 不一致导致随机崩溃。

### 运行测试

```bat
cmake -S . -B build64 -G Ninja ^
  -DCMAKE_BUILD_TYPE=Release ^
  -DCMAKE_PREFIX_PATH=C:\Qt\5.15.2\msvc2019_64 ^
  -DOPENSSL_ROOT_DIR=C:\OpenSSL-Win64 ^
  -DZHIDUO_BUILD_CHANNEL=dev ^
  -DZHIDUO_BUILD_TESTS=ON
cmake --build build64
build64\protocol_smoke.exe
build64\cert_crypto_test.exe
build64\html_render_test.exe
```

| 测试 | 覆盖内容 |
|---|---|
| `protocol_smoke` | 二进制协议心跳短帧、`print:printers` 编码、`print:ready` / `print:job` 解码、坏帧拒绝 |
| `cert_crypto_test` | 证书查询签名、AES-256-GCM 解密、错误 AAD 拒绝 |
| `html_render_test` | HTML 富文本排版渲染 |

## 配置

客户端只有两个运行时配置变量，其余（服务地址、证书名、接口路径、签名与解密方式）
均为固定格式：

```ini
CERT_DOMAIN=local.saimole.cn
CERT_QUERY_KEY=<64 位十六进制查询密钥>
```

查找优先级：

1. 环境变量 `CERT_DOMAIN`、`CERT_QUERY_KEY`
2. `<exe 目录>\config.env`
3. `%PROGRAMDATA%\ZhiDuoPrint\config.env`
4. 用户配置目录下的 `config.env`

仓库只提供 [config.example.env](config.example.env) 模板，**真实的 `config.env` 与查询密钥
不要提交到 Git**。CMake 在配置阶段可从环境变量生成 `config.env` 并复制到 exe 旁；
CI 流水线（如 GitHub Actions）建议把这两个变量配置为 Secret。

构建通道决定默认服务地址：

| `ZHIDUO_BUILD_CHANNEL` | API / WebSocket / 证书查询 |
|---|---|
| `dev` | `dev-saas.zhiduo.net.cn` |
| `release`（默认） | `saas.zhiduo.net.cn` |

本地测试请使用 `build64`（`dev` 通道）；安装包固定使用 `release`（`saas`）通道构建。

## 打包与发布

安装包由 NSIS 脚本 [packaging/zhiduo-print-client.nsi](packaging/zhiduo-print-client.nsi)
生成，推荐使用构建脚本一键完成：

```bat
set CERT_DOMAIN=local.saimole.cn
set CERT_QUERY_KEY=<64 位十六进制查询密钥>
packaging\build-installer.bat
```

脚本会执行：

1. 在独立的 `build-release` 目录以 `-DZHIDUO_BUILD_CHANNEL=release` 配置并编译
2. 调用 `tools\deploy.py` 部署 Qt / CRT / OpenSSL 运行库
3. 将运行所需文件收集到 `dist\staging\`
4. 调用 `makensis` 生成安装包：`dist\智朵软联打印客户端-<版本>-安装包.exe`

> 脚本顶部写有本机默认的 Qt、MSVC、Ninja、NSIS 路径，环境不同时请按需修改。
> 未设置 `CERT_QUERY_KEY` 时脚本会给出警告，安装包不含证书查询密钥。

安装包特性：

- 每机器安装（需要管理员权限），支持静默安装 `/S`（供更新器调用）
- 默认安装目录：存在 D 盘时为 `D:\Program Files (x86)\zhiduo\print`，否则为
  `C:\Program Files (x86)\zhiduo\print`；已有安装时沿用原目录
- 创建开始菜单与桌面快捷方式、添加卸载项
- 为安装目录下的 `data\` 授予普通用户修改权限
- 升级安装保留 `data\` 数据；卸载会移除整个安装目录

## 本地 HTTPS 接口

浏览器页面通过 `https://local.saimole.cn:8483/` 调用本机客户端，需先把
`local.saimole.cn` 解析到 `127.0.0.1`（内网 DNS 或本机 hosts）。端口固定为 8483，
仅监听本机回环地址。

| 接口 | 说明 |
|---|---|
| `GET /status` | 客户端版本、运行状态、云端连接状态、打印机数量、本机贺卡样式 |
| `GET /printers` | 本机打印机列表 |
| `GET /print.js` | 注入 SaaS 页面的 JS 桥接脚本（`window.ZhiDuoPrint` / `window.ZD`） |
| `POST /print` | 立即打印（贺卡 `lines` 或 HTML） |

完整 payload、翻折面映射、HTML 渲染规则与云端协议说明见
[docs/本地集成接口.md](docs/本地集成接口.md)。

## 云端协议与门店绑定

- 连接地址：`wss://{构建通道}/socket?token=<token>&client_type=print`
- 帧格式：11 字节头部（大端）+ 类型化值，字段名使用共享字段字典；
  实现见 `src/net/BinaryProtocol.cpp` 与 `src/net/BinarySocketClient.cpp`
- 心跳：`print:heartbeat`（`0x09`），30 秒一次
- 上报：`print:printers`（`0x08`）、`print:result`（`0x0A`）
- 下行：`print:ready`（`0x86`）、`print:job`（`0x87`）、`print:query_printers`（`0x8C`）
- 门店过滤：客户端在 `print:printers` 上报 `branch_id`；收到 `print:job` 时若任务
  `branch_id` 与绑定门店不一致则忽略并记录日志

事件字段、黄金帧示例与完整说明见 [docs/本地集成接口.md](docs/本地集成接口.md)。

## 数据目录

运行数据统一放在 **安装目录的 `data\`** 下：

| 路径 | 内容 |
|---|---|
| `data\settings.ini` | 账号、token、密码、贺卡样式、打印机、门店绑定与门店列表缓存等 |
| `data\logs\` | 运行日志、更新器日志 |
| `data\certs\` | 运行时下发的证书与 DPAPI 加密私钥 |
| `data\fonts\` | 下载字体缓存，启动时注册到 Qt |

密码与 token 使用 Windows DPAPI 加密后存储。旧版本位于
`%APPDATA%\Saimole\ZhiDuoPrintClient` 的配置、字体和证书会在首次启动时自动迁移。

## 自动更新

客户端启动时会把 `ZhiDuoUpdater.exe` 复制到临时目录并拉起，由独立的更新器进程完成：

1. 请求 `{api_base}/print/update` 获取最新版本、安装包地址与更新说明
2. 发现新版本时弹出确认框（`force_update` 为真时仅提示）
3. 通过本地 IPC（`ZhiDuoPrintClientUpdate_<用户名>`）让运行中的客户端正常退出
4. 下载安装包到临时目录，以 `/S` 静默安装并等待安装完成
5. 重新启动客户端

安装在 Program Files 目录时，静默安装需要一次 Windows UAC 授权。更新器日志位于
`data\logs\updater_*.log`。

## 安全说明

- 仓库不包含任何证书、私钥或证书查询密钥；`config.env`、`/certs/` 已在
  `.gitignore` 中忽略
- 本地 HTTPS 证书与私钥在运行时由证书接口下发，私钥仅以 DPAPI 加密形式缓存在本机
- 本地 HTTPS 服务仅监听 `127.0.0.1:8483`；HTML 图片只允许 `data:` 内联地址，
  不加载远程 URL 或本地文件
- 请勿在 Issue、日志或提交中暴露 token、密码、查询密钥等敏感信息；发现安全问题请
  通过私密渠道联系维护者

## 平台支持

- 当前支持 Windows 7 SP1 及以上（主构建目标 x64）
- macOS 版本在规划中，需要替换 Win32 打印枚举、DPAPI、注册表自启与证书存储实现

## 文档与反馈

- [docs/BUILD.md](docs/BUILD.md)：构建环境、证书方案、分发与流水线说明
- [docs/本地集成接口.md](docs/本地集成接口.md)：本地 HTTPS 接口、打印 payload 与云端协议
- 问题反馈与功能建议：[GitHub Issues](https://github.com/ZhiduoSAAS/print/issues)

## 贡献

欢迎提交 Issue 与 Pull Request：

1. Fork 仓库并从 `master` 创建功能分支
2. 保持代码风格与现有模块划分一致，更新相关文档
3. 提交前执行干净构建并运行 `protocol_smoke`、`cert_crypto_test`、`html_render_test`
4. 不要在提交中包含 `config.env`、证书、密钥或任何账号凭据

## 许可证

本项目基于 [Apache License 2.0](LICENSE) 开源。第三方依赖（Qt、OpenSSL、NSIS 等）
遵循各自许可证。
