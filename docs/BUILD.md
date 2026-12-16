# 智朵软联打印客户端 — 构建说明

## 技术栈

- C++17
- Qt 5.15.2（最后一个同时支持 Windows 7、32 位、64 位的 Qt 版本）
- CMake ≥ 3.16
- MSVC 2019（x86 + x64 双 kit）
- OpenSSL 1.1.1（Win7 兼容）

> 出站 HTTPS/WebSocket 走 Qt Network 自带的 OpenSSL；入站本地 HTTPS 用随包证书。

## 1. 安装工具链

| 组件 | 说明 |
|---|---|
| Visual Studio 2019（含 MSVC v142 工具集 + Windows 10 SDK） | 或 "Visual Studio 2019 Build Tools" |
| CMake | https://cmake.org/download/ |
| Qt 5.15.2 | 安装 `msvc2019`（32 位）与 `msvc2019_64`（64 位）两个 kit |
| OpenSSL 1.1.1 | 32/64 位 `libssl-1_1.dll` / `libcrypto-1_1.dll`，随包分发到 exe 目录 |

> 注意：Qt 5.15.2 官方离线安装器需 Qt 账号。构建 Win7 目标时务必选 5.15.2（5.15.3+ / Qt6 不支持 Win7）。

## 2. 配置 Qt 路径

用 CMake 图形界面或命令行传入 `CMAKE_PREFIX_PATH` 指向 Qt kit 的 `lib/cmake`：

```
# 64 位
cmake -S . -B build64 -G "Visual Studio 16 2019" -A x64 ^
  -DCMAKE_PREFIX_PATH=C:\Qt\5.15.2\msvc2019_64

# 32 位
cmake -S . -B build32 -G "Visual Studio 16 2019" -A Win32 ^
  -DCMAKE_PREFIX_PATH=C:\Qt\5.15.2\msvc2019
```

## 3. 编译

```
cmake --build build64 --config Release
cmake --build build32 --config Release
```

产物在 `build64/Release/ZhiDuoPrintClient.exe` 与 `build32/Release/`。

> 拉取包含结构体/头文件变更的提交后，请执行一次干净构建：`cmake --build build64 --clean-first`。
> 增量构建可能残留旧目标文件，造成 ABI 不一致和随机崩溃（例如本地 `/print` 解析请求体时闪退）。

## 4. 证书与 config.env

本地 HTTPS 证书由技术中心证书接口在运行时下发，安装包/仓库不再需要携带私钥：

- 查询：`GET {构建通道}/api/tech/cert/query?cert=local-saimole-cn&domain={CERT_DOMAIN}&ts=...&nonce=...&sign=...`
- 签名：`HMAC-SHA256(CERT_QUERY_KEY, domain + "\n" + ts + "\n" + nonce)`（十六进制）
- 载荷：`Base64(IV + AES-256-GCM(JSON))`，密钥 `SHA-256(CERT_QUERY_KEY)`，AAD `ts.nonce`
- 缓存：`<安装目录>\data\certs`，私钥用 DPAPI 加密；
  到期前 15 天自动刷新
- 安装包不携带任何证书或私钥；没有下发证书时本地 HTTPS 不启动。
  旧域名 `print.zhiduo.net.cn` 不再被信任，只监听并服务 `local.saimole.cn`

`config.env` 只有两个变量，其余（服务地址、证书名、接口路径）均为固定格式。
`CERT_DOMAIN` 测试与正式环境统一为 `local.saimole.cn`：

```
CERT_DOMAIN=local.saimole.cn
CERT_QUERY_KEY=<64 位十六进制查询密钥>
```

查找顺序：环境变量 > `<exe目录>/config.env` > `%PROGRAMDATA%\ZhiDuoPrint\config.env`
> 用户配置目录 `/config.env`。模板见 `config.example.env`，真实文件不要提交 Git。

运行数据统一放在安装目录的 `data\` 下：

- `data\settings.ini`：账号、token、贺卡样式等（token/密码仍用 DPAPI 加密）
- `data\logs\`：运行日志
- `data\certs\`：运行时下发证书与加密私钥
- `data\fonts\`：下载字体缓存，启动时自动注册到 Qt

安装程序会创建 `data\` 并授予 Users 修改权限；旧版
`%APPDATA%\Saimole\ZhiDuoPrintClient` 下的配置、字体和证书会在首次启动时迁移。

## 5. 运行前准备（本地 HTTPS 集成）

浏览器页面通过 `https://local.saimole.cn:8483/` 访问本地客户端，因此需要：

1. 内网/本机 DNS 把 `local.saimole.cn` 解析到 `127.0.0.1`
   （或 hosts 添加一行 `127.0.0.1 local.saimole.cn`）。
2. 客户端固定监听 `127.0.0.1:8483`（HTTPS），端口不可修改。
3. 前端页面的本地地址必须为 `https://local.saimole.cn:8483`
   （Vue 端 `src/utils/printer.ts` 的 `LOCAL_ORIGIN` 需同步修改）。

## 6. 分发（Win7 / 32 位）

本机可直接用部署脚本一键打包（Qt 运行库 + MSVC CRT + OpenSSL）：

```
python tools\deploy.py build64
```

脚本等价于手工执行下面三步：

1. `windeployqt --release ... ZhiDuoPrintClient.exe` 收集 Qt 运行库与 `platforms\qwindows.dll`；
2. 拷贝 MSVC 运行库（`vcruntime140.dll`、`msvcp140.dll` 等）到 exe 目录；
3. 拷贝 OpenSSL 1.1.1 到 exe 目录（**Qt 5.15 的 TLS 后端，windeployqt 不自动带**）。

> 64 位程序需要 `libssl-1_1-x64.dll` + `libcrypto-1_1-x64.dll`；32 位程序放 `libssl-1_1.dll`
> + `libcrypto-1_1.dll`。二者缺一，本地 HTTPS 会“监听不到”、出站登录/WebSocket 会 TLS 失败。

### 安装包（固定 release/saas）

`packaging\build-installer.bat` 会配置并构建独立的 `build-release` 目录，固定使用
`-DZHIDUO_BUILD_CHANNEL=release`（`saas.zhiduo.net.cn`），部署运行库后调用 NSIS：

```bat
packaging\build-installer.bat
```

输出 `dist\智朵软联打印客户端-<版本>-安装包.exe`。本机 `build64` 保持 `dev` 通道，
只用于测试环境，不参与安装包构建。打包前如需把证书查询配置注入安装包：

```bat
set CERT_DOMAIN=local.saimole.cn
set CERT_QUERY_KEY=<64 位十六进制查询密钥>
packaging\build-installer.bat
```

## 7. 协议自测

二进制协议编解码带有独立黄金帧测试（与 Vue/Go 的共享字典对齐）：

```
cmake -S . -B build64 -G "Visual Studio 16 2019" -A x64 ^
  -DCMAKE_PREFIX_PATH=C:\Qt\5.15.2\msvc2019_64 -DZHIDUO_BUILD_TESTS=ON
cmake --build build64 --config Release
build64\Release\protocol_smoke.exe
build64\Release\cert_crypto_test.exe
```

覆盖心跳短帧、`print:printers` 逐字节编码、`print:ready` / `print:job`（含嵌套
`content`）解码、未知事件忽略和坏帧拒绝；以及证书查询签名、AES-GCM 解密和错误
AAD 拒绝。

## 8. CI / GitHub 流水线

- 构建通道：`-DZHIDUO_BUILD_CHANNEL=dev` 使用 `dev-saas.zhiduo.net.cn`，
  `release` 使用 `saas.zhiduo.net.cn`（API、WebSocket、证书查询同源）
- 流水线变量只配两个（如 GitHub Actions Secrets）：`CERT_DOMAIN`、`CERT_QUERY_KEY`
- CMake 在配置阶段从环境变量生成 `config.env`，`POST_BUILD` 复制到 exe 旁；
  仓库里只有 [config.env.in](config.env.in) 和 [config.example.env](config.example.env)
- 不要在流水线脚本里 `echo` 密钥；构建工作区不要缓存或作为构件上传源码
- 构建机需要 OpenSSL 1.1.1 开发库（头文件 + `libcrypto.lib`）；未自动找到时传
  `-DOPENSSL_ROOT_DIR=<OpenSSL 根目录>`

## 9. 冒烟测试

1. 启动客户端，驻留系统托盘；未登录时自动弹出登录窗口，登录后托盘显示已连接，日志落盘到 `<安装目录>\data\logs`。
2. 推送 `print:job`，验证贺卡按尺寸/样式/字体/间距/行距/对齐正确出图并回传 `print:result`。
3. 本地 HTTPS：
   ```
   curl --resolve local.saimole.cn:8483:127.0.0.1 https://local.saimole.cn:8483/status
   curl --resolve local.saimole.cn:8483:127.0.0.1 https://local.saimole.cn:8483/printers
   curl --resolve local.saimole.cn:8483:127.0.0.1 https://local.saimole.cn:8483/print.js
   curl -X POST --resolve local.saimole.cn:8483:127.0.0.1 ^
        -H "Content-Type: application/json" -d "{...}" ^
        https://local.saimole.cn:8483/print
   ```
4. Win7 32/64 位虚拟机各跑一次，确认无缺 DLL、无 API 缺失。
