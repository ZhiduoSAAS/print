#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QString>

// 原生 WebSocket 二进制协议 v2（Go 网关 src/app/gateway/socket）。
// 帧结构：total_len:u16 | version:u8 | unix_time:u32 | event:u16 | data_len:u16 | values...
// 多字节数值一律大端；无业务数据的心跳使用 5 字节短帧。
namespace BinaryProtocol {

constexpr int kHeaderSize = 11;
constexpr int kHeartbeatSize = 5;
constexpr quint8 kVersion = 2;
constexpr int kMaxFrameSize = 0xFFFF;
constexpr int kMaxFieldLength = 32 * 1024;
constexpr int kMaxDepth = 32;

// 业务字段类型；Json 在线上是递归类型化值，不是 JSON 文本。
enum class FieldType { String, Uint, Bool, Json };

struct FieldSpec {
    const char* name;
    FieldType type;
};

struct EventSpec {
    quint8 id;
    const char* name;
    FieldSpec fields[12];
    int fieldCount;
};

// 上行事件（客户端 → 网关）按名称查找；仅注册打印客户端会发送的事件。
const EventSpec* clientEventByName(const QString& name);

// 下行事件（网关 → 客户端）按 ID 查找。
const EventSpec* serverEventById(quint8 id);

// 编码一条上行事件；fields 按事件定义的字段名取值，顺序由注册表决定。
// 失败返回空 QByteArray，并把原因写入 error。
QByteArray encodeEvent(const QString& event, const QJsonObject& fields, QString* error);

// 编码 5 字节心跳短帧（上行 heartbeat）。
QByteArray encodeHeartbeat();

enum class DecodeResult {
    Ok,          // 已解码
    UnknownEvent, // 未注册的新事件：忽略即可（向前兼容）
    Invalid,      // 帧格式或字段类型非法
};

// 解码一条下行帧。成功时写入事件名与字段对象；心跳短帧返回 name="heartbeat"。
DecodeResult decodeServerFrame(const QByteArray& frame, QString* event, QJsonObject* data,
                               QString* error);

} // namespace BinaryProtocol
