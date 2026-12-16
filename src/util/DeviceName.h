#pragma once

#include <QString>

// 获取本机计算机名（登录时作为 device 字段，服务端据此展示打印客户端名称）。
namespace DeviceName {
QString computerName();
}
