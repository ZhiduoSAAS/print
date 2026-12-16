#include "net/BinaryProtocol.h"

#include <QDateTime>
#include <QJsonArray>
#include <QtGlobal>

#include <cmath>
#include <cstring>

#include "net/SocketValueFields.h"

namespace BinaryProtocol {
namespace {

constexpr quint8 kTagNull = 0;
constexpr quint8 kTagFalse = 1;
constexpr quint8 kTagTrue = 2;
constexpr quint8 kTagUint = 3;
constexpr quint8 kTagInt = 4;
constexpr quint8 kTagFloat = 5;
constexpr quint8 kTagString = 6;
constexpr quint8 kTagArray = 7;
constexpr quint8 kTagObject = 8;

constexpr double kMaxSafeInteger = 9007199254740992.0; // 2^53

// 上行事件：只注册打印客户端会发送的三条。
const EventSpec kClientEvents[] = {
    { 0x08, "print:printers",
      { { "request_id", FieldType::String }, { "printers_json", FieldType::Json } }, 2 },
    { 0x09, "print:heartbeat",
      { { "request_id", FieldType::String }, { "at", FieldType::Uint } }, 2 },
    { 0x0A, "print:result",
      { { "job_id", FieldType::String },
        { "ok", FieldType::Bool },
        { "message", FieldType::String },
        { "printer_name", FieldType::String },
        { "printed_at", FieldType::Uint } },
      5 },
};

// 下行事件：打印客户端会收到或需要忽略的事件。
const EventSpec kServerEvents[] = {
    { 0x80, "error",
      { { "code", FieldType::Uint }, { "message", FieldType::String } }, 2 },
    { 0x81, "heartbeat", {}, 0 },
    { 0x82, "system:ready",
      { { "mch_id", FieldType::Uint },
        { "uid", FieldType::Uint },
        { "client_type", FieldType::String },
        { "branches", FieldType::String } },
      4 },
    { 0x86, "print:ready",
      { { "mch_id", FieldType::Uint }, { "uid", FieldType::Uint }, { "at", FieldType::Uint } }, 3 },
    { 0x87, "print:job",
      { { "job_id", FieldType::String },
        { "mch_id", FieldType::Uint },
        { "printer_name", FieldType::String },
        { "template", FieldType::String },
        { "copies", FieldType::Uint },
        { "content_json", FieldType::Json },
        { "order_id", FieldType::String },
        { "branch_id", FieldType::Uint },
        { "created_at", FieldType::Uint } },
      9 },
    { 0x88, "ack",
      { { "request_id", FieldType::String },
        { "code", FieldType::Uint },
        { "message", FieldType::String },
        { "data_json", FieldType::Json } },
      4 },
    { 0x89, "print:printers", { { "payload_json", FieldType::Json } }, 1 },
    { 0x8A, "print:clients", { { "clients_json", FieldType::Json } }, 1 },
    { 0x8B, "print:result",
      { { "job_id", FieldType::String },
        { "ok", FieldType::Bool },
        { "message", FieldType::String },
        { "printer_name", FieldType::String },
        { "printed_at", FieldType::Uint } },
      5 },
    { 0x8C, "print:query_printers",
      { { "at", FieldType::Uint }, { "from_uid", FieldType::Uint } }, 2 },
};

int fieldIndex(const char* name)
{
    for (int i = 0; i < SocketValueSchema::kFieldCount; ++i) {
        if (std::strcmp(SocketValueSchema::kFields[i], name) == 0) {
            return i;
        }
    }
    return -1;
}

quint16 readU16(const QByteArray& data, int offset)
{
    return (quint16(quint8(data.at(offset))) << 8) | quint8(data.at(offset + 1));
}

quint32 readU32(const QByteArray& data, int offset)
{
    return (quint32(quint8(data.at(offset))) << 24)
           | (quint32(quint8(data.at(offset + 1))) << 16)
           | (quint32(quint8(data.at(offset + 2))) << 8) | quint32(quint8(data.at(offset + 3)));
}

quint64 readU64(const QByteArray& data, int offset)
{
    quint64 value = 0;
    for (int i = 0; i < 8; ++i) {
        value = (value << 8) | quint8(data.at(offset + i));
    }
    return value;
}

void appendU16(QByteArray& out, quint16 value)
{
    out.append(char((value >> 8) & 0xFF));
    out.append(char(value & 0xFF));
}

void appendU32(QByteArray& out, quint32 value)
{
    out.append(char((value >> 24) & 0xFF));
    out.append(char((value >> 16) & 0xFF));
    out.append(char((value >> 8) & 0xFF));
    out.append(char(value & 0xFF));
}

void appendU64(QByteArray& out, quint64 value)
{
    for (int shift = 56; shift >= 0; shift -= 8) {
        out.append(char((value >> shift) & 0xFF));
    }
}

bool appendString(QByteArray& out, const QString& text, QString* error)
{
    const QByteArray utf8 = text.toUtf8();
    if (utf8.size() > kMaxFieldLength) {
        if (error) {
            *error = QStringLiteral("字符串超过 32 KiB 上限");
        }
        return false;
    }
    out.append(char(kTagString));
    appendU32(out, quint32(utf8.size()));
    out.append(utf8);
    return true;
}

// QJsonValue 的对象字段必须都在共享字典内；否则线上无法表达。
bool appendValue(QByteArray& out, const QJsonValue& value, int depth, QString* error)
{
    if (depth > kMaxDepth) {
        if (error) {
            *error = QStringLiteral("嵌套超过 32 层");
        }
        return false;
    }
    if (value.isNull() || value.isUndefined()) {
        out.append(char(kTagNull));
        return true;
    }
    if (value.isBool()) {
        out.append(char(value.toBool() ? kTagTrue : kTagFalse));
        return true;
    }
    if (value.isDouble()) {
        const double number = value.toDouble();
        if (!std::isfinite(number)) {
            if (error) {
                *error = QStringLiteral("数值不是有限值");
            }
            return false;
        }
        if (number == std::floor(number) && std::fabs(number) <= kMaxSafeInteger) {
            if (number >= 0) {
                out.append(char(kTagUint));
                appendU64(out, quint64(number));
            } else {
                out.append(char(kTagInt));
                appendU64(out, quint64(qint64(number)));
            }
            return true;
        }
        quint64 bits = 0;
        std::memcpy(&bits, &number, sizeof(bits));
        out.append(char(kTagFloat));
        appendU64(out, bits);
        return true;
    }
    if (value.isString()) {
        return appendString(out, value.toString(), error);
    }
    if (value.isArray()) {
        const QJsonArray array = value.toArray();
        if (array.size() > kMaxFieldLength) {
            if (error) {
                *error = QStringLiteral("数组元素超过上限");
            }
            return false;
        }
        out.append(char(kTagArray));
        appendU32(out, quint32(array.size()));
        for (const QJsonValue& item : array) {
            if (!appendValue(out, item, depth + 1, error)) {
                return false;
            }
        }
        return true;
    }
    if (value.isObject()) {
        const QJsonObject object = value.toObject();
        const int bitmapSize = (SocketValueSchema::kFieldCount + 7) / 8;
        QByteArray bitmap(bitmapSize, '\0');
        int usedSize = 0;
        for (auto it = object.constBegin(); it != object.constEnd(); ++it) {
            const int id = fieldIndex(it.key().toUtf8().constData());
            if (id < 0) {
                if (error) {
                    *error = QStringLiteral("字典外字段: %1").arg(it.key());
                }
                return false;
            }
            bitmap[id / 8] = char(quint8(bitmap.at(id / 8)) | (1 << (id % 8)));
            usedSize = qMax(usedSize, id / 8 + 1);
        }
        out.append(char(kTagObject));
        appendU32(out, SocketValueSchema::kFingerprint);
        appendU16(out, quint16(usedSize));
        out.append(bitmap.constData(), usedSize);
        for (int id = 0; id < SocketValueSchema::kFieldCount; ++id) {
            if ((quint8(bitmap.at(id / 8)) & (1 << (id % 8))) == 0) {
                continue;
            }
            const QJsonValue field =
                object.value(QString::fromUtf8(SocketValueSchema::kFields[id]));
            if (!appendValue(out, field, depth + 1, error)) {
                return false;
            }
        }
        return true;
    }
    if (error) {
        *error = QStringLiteral("不支持的 JSON 值类型");
    }
    return false;
}

bool readUintValue(const QJsonValue& value, quint64* out)
{
    if (value.isDouble()) {
        const double number = value.toDouble();
        if (number < 0 || number != std::floor(number) || number > kMaxSafeInteger) {
            return false;
        }
        *out = quint64(number);
        return true;
    }
    if (value.isString()) {
        bool ok = false;
        *out = value.toString().toULongLong(&ok);
        return ok;
    }
    return false;
}

class Reader {
public:
    explicit Reader(const QByteArray& data) : m_data(data) {}

    int offset() const { return m_offset; }
    QString error() const { return m_error; }

    bool take(int size)
    {
        if (size < 0 || m_offset + size > m_data.size()) {
            m_error = QStringLiteral("帧数据被截断");
            return false;
        }
        return true;
    }

    quint8 peekTag()
    {
        if (!take(1)) {
            return 0xFF;
        }
        return quint8(m_data.at(m_offset));
    }

    bool u8(quint8* out)
    {
        if (!take(1)) {
            return false;
        }
        *out = quint8(m_data.at(m_offset));
        ++m_offset;
        return true;
    }

    bool u16(quint16* out)
    {
        if (!take(2)) {
            return false;
        }
        *out = readU16(m_data, m_offset);
        m_offset += 2;
        return true;
    }

    bool u32(quint32* out)
    {
        if (!take(4)) {
            return false;
        }
        *out = readU32(m_data, m_offset);
        m_offset += 4;
        return true;
    }

    bool u64(quint64* out)
    {
        if (!take(8)) {
            return false;
        }
        *out = readU64(m_data, m_offset);
        m_offset += 8;
        return true;
    }

    bool value(int depth, QJsonValue* out)
    {
        if (depth > kMaxDepth) {
            m_error = QStringLiteral("嵌套超过 32 层");
            return false;
        }
        quint8 tag = 0;
        if (!u8(&tag)) {
            return false;
        }
        switch (tag) {
        case kTagNull:
            *out = QJsonValue(QJsonValue::Null);
            return true;
        case kTagFalse:
            *out = QJsonValue(false);
            return true;
        case kTagTrue:
            *out = QJsonValue(true);
            return true;
        case kTagUint: {
            quint64 bits = 0;
            if (!u64(&bits)) {
                return false;
            }
            *out = bits > quint64(kMaxSafeInteger) ? QJsonValue(QString::number(bits))
                                                   : QJsonValue(double(bits));
            return true;
        }
        case kTagInt: {
            quint64 bits = 0;
            if (!u64(&bits)) {
                return false;
            }
            const qint64 number = qint64(bits);
            *out = (number > qint64(kMaxSafeInteger) || number < -qint64(kMaxSafeInteger))
                       ? QJsonValue(QString::number(number))
                       : QJsonValue(double(number));
            return true;
        }
        case kTagFloat: {
            quint64 bits = 0;
            if (!u64(&bits)) {
                return false;
            }
            double number = 0;
            std::memcpy(&number, &bits, sizeof(number));
            if (!std::isfinite(number)) {
                m_error = QStringLiteral("非法 float64");
                return false;
            }
            *out = QJsonValue(number);
            return true;
        }
        case kTagString: {
            quint32 size = 0;
            if (!u32(&size)) {
                return false;
            }
            if (size > quint32(kMaxFieldLength) || !take(int(size))) {
                m_error = QStringLiteral("字符串超过上限或被截断");
                return false;
            }
            const QByteArray bytes = m_data.mid(m_offset, int(size));
            m_offset += int(size);
            const QString text = QString::fromUtf8(bytes);
            if (text.toUtf8() != bytes) {
                m_error = QStringLiteral("字符串不是合法 UTF-8");
                return false;
            }
            *out = QJsonValue(text);
            return true;
        }
        case kTagArray: {
            quint32 count = 0;
            if (!u32(&count)) {
                return false;
            }
            if (count > quint32(kMaxFieldLength)) {
                m_error = QStringLiteral("数组元素超过上限");
                return false;
            }
            QJsonArray array;
            for (quint32 i = 0; i < count; ++i) {
                QJsonValue item;
                if (!value(depth + 1, &item)) {
                    return false;
                }
                array.append(item);
            }
            *out = QJsonValue(array);
            return true;
        }
        case kTagObject: {
            quint32 fingerprint = 0;
            if (!u32(&fingerprint)) {
                return false;
            }
            Q_UNUSED(fingerprint);
            quint16 size = 0;
            if (!u16(&size)) {
                return false;
            }
            const int maxSize = (SocketValueSchema::kFieldCount + 7) / 8;
            if (int(size) > maxSize) {
                m_error = QStringLiteral("对象位图超过字典范围");
                return false;
            }
            if (!take(int(size))) {
                return false;
            }
            const QByteArray bitmap = m_data.mid(m_offset, int(size));
            m_offset += int(size);
            if (size > 0 && bitmap.at(size - 1) == '\0') {
                m_error = QStringLiteral("对象位图非规范（末尾全零）");
                return false;
            }
            QJsonObject object;
            for (int id = 0; id < int(size) * 8; ++id) {
                if ((quint8(bitmap.at(id / 8)) & (1 << (id % 8))) == 0) {
                    continue;
                }
                QJsonValue item;
                if (!value(depth + 1, &item)) {
                    return false;
                }
                if (id < SocketValueSchema::kFieldCount) {
                    object.insert(QString::fromUtf8(SocketValueSchema::kFields[id]), item);
                }
            }
            *out = QJsonValue(object);
            return true;
        }
        default:
            m_error = QStringLiteral("未知类型标签 0x%1").arg(tag, 2, 16, QLatin1Char('0'));
            return false;
        }
    }

private:
    const QByteArray& m_data;
    int m_offset = kHeaderSize;
    QString m_error;
};

} // namespace

const EventSpec* clientEventByName(const QString& name)
{
    for (const EventSpec& event : kClientEvents) {
        if (name == QLatin1String(event.name)) {
            return &event;
        }
    }
    return nullptr;
}

const EventSpec* serverEventById(quint8 id)
{
    for (const EventSpec& event : kServerEvents) {
        if (event.id == id) {
            return &event;
        }
    }
    return nullptr;
}

QByteArray encodeEvent(const QString& event, const QJsonObject& fields, QString* error)
{
    const EventSpec* spec = clientEventByName(event);
    if (!spec) {
        if (error) {
            *error = QStringLiteral("未注册的上行事件: %1").arg(event);
        }
        return QByteArray();
    }

    QByteArray body;
    for (int i = 0; i < spec->fieldCount; ++i) {
        const FieldSpec& field = spec->fields[i];
        const QJsonValue value = fields.value(QString::fromUtf8(field.name));
        switch (field.type) {
        case FieldType::String: {
            if (!value.isString()) {
                if (error) {
                    *error = QStringLiteral("字段 %1 必须是字符串").arg(field.name);
                }
                return QByteArray();
            }
            if (!appendString(body, value.toString(), error)) {
                return QByteArray();
            }
            break;
        }
        case FieldType::Uint: {
            quint64 number = 0;
            if (!readUintValue(value, &number)) {
                if (error) {
                    *error = QStringLiteral("字段 %1 必须是无符号整数").arg(field.name);
                }
                return QByteArray();
            }
            body.append(char(kTagUint));
            appendU64(body, number);
            break;
        }
        case FieldType::Bool: {
            if (!value.isBool()) {
                if (error) {
                    *error = QStringLiteral("字段 %1 必须是布尔值").arg(field.name);
                }
                return QByteArray();
            }
            body.append(char(value.toBool() ? kTagTrue : kTagFalse));
            break;
        }
        case FieldType::Json: {
            if (!appendValue(body, value, 0, error)) {
                return QByteArray();
            }
            break;
        }
        }
    }

    if (kHeaderSize + body.size() > kMaxFrameSize) {
        if (error) {
            *error = QStringLiteral("帧超过 65535 字节");
        }
        return QByteArray();
    }

    QByteArray frame;
    frame.reserve(kHeaderSize + body.size());
    appendU16(frame, quint16(kHeaderSize + body.size()));
    frame.append(char(kVersion));
    appendU32(frame, quint32(QDateTime::currentSecsSinceEpoch()));
    appendU16(frame, spec->id);
    appendU16(frame, quint16(body.size()));
    frame.append(body);
    return frame;
}

QByteArray encodeHeartbeat()
{
    QByteArray frame;
    frame.reserve(kHeartbeatSize);
    appendU16(frame, kHeartbeatSize);
    frame.append(char(kVersion));
    appendU16(frame, 0x01);
    return frame;
}

DecodeResult decodeServerFrame(const QByteArray& frame, QString* event, QJsonObject* data,
                               QString* error)
{
    if (frame.size() == kHeartbeatSize) {
        if (quint8(frame.at(2)) != kVersion) {
            if (error) {
                *error = QStringLiteral("心跳帧版本不是 v2");
            }
            return DecodeResult::Invalid;
        }
        if (readU16(frame, 0) != kHeartbeatSize) {
            if (error) {
                *error = QStringLiteral("心跳帧长度不符");
            }
            return DecodeResult::Invalid;
        }
        if (readU16(frame, 3) != 0x81) {
            if (error) {
                *error = QStringLiteral("未知心跳事件");
            }
            return DecodeResult::Invalid;
        }
        if (event) {
            *event = QStringLiteral("heartbeat");
        }
        if (data) {
            *data = QJsonObject();
        }
        return DecodeResult::Ok;
    }
    if (frame.size() < kHeaderSize || frame.size() > kMaxFrameSize) {
        if (error) {
            *error = QStringLiteral("帧长度非法");
        }
        return DecodeResult::Invalid;
    }
    if (quint8(frame.at(2)) != kVersion) {
        if (error) {
            *error = QStringLiteral("协议版本不是 v2");
        }
        return DecodeResult::Invalid;
    }
    if (readU16(frame, 0) != quint16(frame.size())) {
        if (error) {
            *error = QStringLiteral("整帧长度不符");
        }
        return DecodeResult::Invalid;
    }
    if (readU16(frame, 9) != quint16(frame.size() - kHeaderSize)) {
        if (error) {
            *error = QStringLiteral("数据区长度不符");
        }
        return DecodeResult::Invalid;
    }
    const quint16 rawId = readU16(frame, 7);
    if (rawId > 255) {
        if (error) {
            *error = QStringLiteral("未知事件 ID");
        }
        return DecodeResult::Invalid;
    }
    const EventSpec* spec = serverEventById(quint8(rawId));
    if (!spec) {
        if (error) {
            *error = QStringLiteral("未注册的下行事件 0x%1")
                         .arg(rawId, 2, 16, QLatin1Char('0'));
        }
        return DecodeResult::UnknownEvent;
    }

    Reader reader(frame);
    QJsonObject fields;
    for (int i = 0; i < spec->fieldCount; ++i) {
        const FieldSpec& field = spec->fields[i];
        const quint8 tag = reader.peekTag();
        QJsonValue value;
        switch (field.type) {
        case FieldType::String:
            if (tag != kTagString) {
                if (error) {
                    *error = QStringLiteral("字段 %1 类型不是字符串").arg(field.name);
                }
                return DecodeResult::Invalid;
            }
            break;
        case FieldType::Uint:
            if (tag != kTagUint) {
                if (error) {
                    *error = QStringLiteral("字段 %1 类型不是 uint64").arg(field.name);
                }
                return DecodeResult::Invalid;
            }
            break;
        case FieldType::Bool:
            if (tag != kTagFalse && tag != kTagTrue) {
                if (error) {
                    *error = QStringLiteral("字段 %1 类型不是布尔").arg(field.name);
                }
                return DecodeResult::Invalid;
            }
            break;
        case FieldType::Json:
            break;
        }
        if (!reader.value(0, &value)) {
            if (error) {
                *error = reader.error();
            }
            return DecodeResult::Invalid;
        }
        fields.insert(QString::fromUtf8(field.name), value);
    }

    if (event) {
        *event = QString::fromUtf8(spec->name);
    }
    if (data) {
        *data = fields;
    }
    return DecodeResult::Ok;
}

} // namespace BinaryProtocol
