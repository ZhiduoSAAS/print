cmake_minimum_required(VERSION 3.16)

project(ZhiDuoPrintClient VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

# 兼容 Windows 7（0x0601 = Win7）
if(WIN32)
    add_compile_definitions(WINVER=0x0601 _WIN32_WINNT=0x0601 NOMINMAX UNICODE _UNICODE)
endif()

# 源码为 UTF-8（含中文注释/字面量），避免 MSVC 按 GBK(936) 误读
if(MSVC)
    add_compile_options(/utf-8)
endif()

# 可选：静态链接 MSVC 运行时（便于 Win7/32 位分发，减少 DLL 依赖）
option(ZHIDUO_STATIC_RUNTIME "Link against static MSVC runtime" OFF)
if(MSVC AND ZHIDUO_STATIC_RUNTIME)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

find_package(Qt5 5.15 REQUIRED COMPONENTS Core Network WebSockets Gui Widgets PrintSupport)
find_package(OpenSSL REQUIRED)

# 构建通道：dev → dev-saas；release → saas。
# 证书查询的域名/密钥由流水线环境变量注入，不写入仓库。
set(ZHIDUO_BUILD_CHANNEL "release" CACHE STRING "dev or release")
set_property(CACHE ZHIDUO_BUILD_CHANNEL PROPERTY STRINGS dev release)
if(ZHIDUO_BUILD_CHANNEL STREQUAL "dev")
    set(ZD_DEFAULT_API_BASE "https://dev-saas.zhiduo.net.cn/api")
    set(ZD_DEFAULT_WS_URL "wss://dev-saas.zhiduo.net.cn")
    set(ZD_DEFAULT_CERT_BASE "https://dev-saas.zhiduo.net.cn")
else()
    set(ZD_DEFAULT_API_BASE "https://saas.zhiduo.net.cn/api")
    set(ZD_DEFAULT_WS_URL "wss://saas.zhiduo.net.cn")
    set(ZD_DEFAULT_CERT_BASE "https://saas.zhiduo.net.cn")
endif()

# 只有两个运行时变量；可在命令行 -D 覆盖，未设置时读同名环境变量（CI 流水线变量）
foreach(name CERT_DOMAIN CERT_QUERY_KEY)
    if(NOT DEFINED ZHIDUO_${name} OR "${ZHIDUO_${name}}" STREQUAL "")
        if(DEFINED ENV{${name}})
            set(ZHIDUO_${name} "$ENV{${name}}")
        endif()
    endif()
endforeach()

# 流水线变量为空且已有生成文件时保留它（避免本地重新配置把已注入的配置清空）；
# CI 每次都是全新构建目录，首次配置一定会生成。
if(NOT "${ZHIDUO_CERT_DOMAIN}" STREQUAL ""
   OR NOT "${ZHIDUO_CERT_QUERY_KEY}" STREQUAL ""
   OR NOT EXISTS ${CMAKE_CURRENT_BINARY_DIR}/config.env)
    configure_file(${CMAKE_SOURCE_DIR}/config.env.in
                   ${CMAKE_CURRENT_BINARY_DIR}/config.env @ONLY)
endif()

set(SOURCES
    src/main.cpp
    src/App.cpp
    src/Config.cpp
    src/ConfigFile.cpp
    src/Logger.cpp
    src/net/LoginService.cpp
    src/net/BranchService.cpp
    src/net/BinaryProtocol.cpp
    src/net/BinarySocketClient.cpp
    src/net/CloudService.cpp
    src/print/PrinterEnumerator.cpp
    src/print/CardConfig.cpp
    src/print/CardRenderer.cpp
    src/print/HtmlRenderer.cpp
    src/print/PrintPage.cpp
    src/print/PrintManager.cpp
    src/local/CertCrypto.cpp
    src/local/CertFetcher.cpp
    src/local/CertStore.cpp
    src/local/LocalHttpsServer.cpp
    src/update/UpdateService.cpp
    src/ui/CardSettingsWindow.cpp
    src/ui/FontDownloadWindow.cpp
    src/ui/LoginWindow.cpp
    src/ui/SettingsWindow.cpp
    src/ui/TrayIcon.cpp
    src/util/AppIcon.cpp
    src/util/AppPaths.cpp
    src/util/Style.cpp
    src/util/WinAutoStart.cpp
    src/util/DeviceName.cpp
    src/util/Crypto.cpp
    src/util/FontInstaller.cpp
    resources/resources.qrc
)

set(HEADERS
    src/App.h
    src/Config.h
    src/ConfigFile.h
    src/Logger.h
    src/net/LoginService.h
    src/net/BranchService.h
    src/net/BinaryProtocol.h
    src/net/BinarySocketClient.h
    src/net/SocketValueFields.h
    src/net/CloudService.h
    src/print/PrinterInfo.h
    src/print/PrinterEnumerator.h
    src/print/CardConfig.h
    src/print/CardRenderer.h
    src/print/HtmlRenderer.h
    src/print/PrintPage.h
    src/print/TextWrap.h
    src/print/PrintManager.h
    src/local/CertCrypto.h
    src/local/CertFetcher.h
    src/local/CertStore.h
    src/local/LocalHttpsServer.h
    src/update/UpdateService.h
    src/ui/CardSettingsWindow.h
    src/ui/FontDownloadWindow.h
    src/ui/LoginWindow.h
    src/ui/SettingsWindow.h
    src/ui/TrayIcon.h
    src/util/AppIcon.h
    src/util/AppPaths.h
    src/util/Style.h
    src/util/WinAutoStart.h
    src/util/DeviceName.h
    src/util/Crypto.h
    src/util/FontCatalog.h
    src/util/FontInstaller.h
)

# Windows 可执行文件图标（resources/app.ico，由项目 logo 生成）
if(WIN32 AND MSVC)
    # 图标复制到构建目录，rc 里用相对路径，避免源码路径含中文时 rc 解析失败
    configure_file(${CMAKE_SOURCE_DIR}/resources/app.ico
                   ${CMAKE_CURRENT_BINARY_DIR}/app.ico COPYONLY)
    list(APPEND SOURCES ${CMAKE_SOURCE_DIR}/resources/app.rc)
endif()

add_executable(${PROJECT_NAME} WIN32 ${SOURCES} ${HEADERS})

target_include_directories(${PROJECT_NAME} PRIVATE src)

# 发布包不带 PDB；生成 map 便于崩溃栈定位（不改变代码布局）
if(MSVC)
    target_link_options(${PROJECT_NAME} PRIVATE
        "/MAP:${CMAKE_CURRENT_BINARY_DIR}/ZhiDuoPrintClient.map")
endif()

target_link_libraries(${PROJECT_NAME} PRIVATE
    Qt5::Core
    Qt5::Network
    Qt5::WebSockets
    Qt5::Gui
    Qt5::Widgets
    Qt5::PrintSupport
    OpenSSL::Crypto
)

target_compile_definitions(${PROJECT_NAME} PRIVATE
    "ZHIDUO_DEFAULT_API_BASE=\"${ZD_DEFAULT_API_BASE}\""
    "ZHIDUO_DEFAULT_WS_URL=\"${ZD_DEFAULT_WS_URL}\""
    "ZHIDUO_DEFAULT_CERT_BASE=\"${ZD_DEFAULT_CERT_BASE}\""
)

# 独立静默更新器：由客户端复制到临时目录后启动，等待客户端退出再替换文件
add_executable(ZhiDuoUpdater WIN32 src/update/UpdaterMain.cpp)
target_include_directories(ZhiDuoUpdater PRIVATE src)
target_link_libraries(ZhiDuoUpdater PRIVATE Qt5::Core Qt5::Network)
if(WIN32)
    target_link_libraries(ZhiDuoUpdater PRIVATE shell32.lib)
endif()

if(WIN32)
    target_link_libraries(${PROJECT_NAME} PRIVATE
        winspool.lib
        advapi32.lib
        shell32.lib
        ws2_32.lib
        crypt32.lib
    )
endif()

# 可选：协议冒烟测试（黄金帧由独立 JS 实现生成）
option(ZHIDUO_BUILD_TESTS "Build protocol smoke test" OFF)
if(ZHIDUO_BUILD_TESTS)
    add_executable(protocol_smoke tests/protocol_smoke.cpp src/net/BinaryProtocol.cpp)
    target_include_directories(protocol_smoke PRIVATE src)
    target_link_libraries(protocol_smoke PRIVATE Qt5::Core)

    add_executable(cert_crypto_test tests/cert_crypto_test.cpp src/local/CertCrypto.cpp)
    target_include_directories(cert_crypto_test PRIVATE src)
    target_link_libraries(cert_crypto_test PRIVATE Qt5::Core OpenSSL::Crypto)

    add_executable(html_render_test
        tests/html_render_test.cpp
        src/print/HtmlRenderer.cpp
        src/print/PrintPage.cpp)
    target_include_directories(html_render_test PRIVATE src)
    target_link_libraries(html_render_test PRIVATE Qt5::Gui Qt5::PrintSupport)
endif()

# 构建后把流水线注入的 config.env 放到可执行文件旁；证书由运行时接口下发，不随包分发
add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_BINARY_DIR}/config.env $<TARGET_FILE_DIR:${PROJECT_NAME}>/config.env
    COMMENT "Copying config.env next to executable"
)
