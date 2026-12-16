// 二进制协议 v2 冒烟测试：黄金帧由独立 JS 实现（共享字典）生成。
// 手工构建：cmake -DZHIDUO_BUILD_TESTS=ON 后运行 protocol_smoke。

#include <QByteArray>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <cstdio>

#include "net/BinaryProtocol.h"

namespace {

int g_failures = 0;

void check(bool ok, const char* name, const QString& detail = QString())
{
    if (ok) {
        std::printf("PASS %s\n", name);
        return;
    }
    ++g_failures;
    std::printf("FAIL %s%s%s\n", name, detail.isEmpty() ? "" : " - ",
                detail.toUtf8().constData());
}

QByteArray fromHex(const char* hex)
{
    return QByteArray::fromHex(QByteArray(hex));
}

} // namespace

int main()
{
    QString error;

    // 1. 5 字节心跳短帧
    const QByteArray heartbeat = BinaryProtocol::encodeHeartbeat();
    check(heartbeat.toHex().toUpper() == "0005020001", "heartbeat frame",
          heartbeat.toHex());

    // 2. print:printers 编码（与 JS 参考实现逐字节一致）
    QJsonObject printer;
    printer.insert(QStringLiteral("name"), QStringLiteral("HP LaserJet"));
    printer.insert(QStringLiteral("is_default"), true);
    printer.insert(QStringLiteral("status"), QStringLiteral("online"));
    QJsonArray printers;
    printers.append(printer);

    QJsonObject printersFields;
    printersFields.insert(QStringLiteral("request_id"), QStringLiteral("req1"));
    printersFields.insert(QStringLiteral("printers_json"), printers);
    const QByteArray printersFrame =
        BinaryProtocol::encodeEvent(QStringLiteral("print:printers"), printersFields, &error);
    check(!printersFrame.isEmpty(), "print:printers encodes", error);
    check(printersFrame.size() > 11 && quint8(printersFrame.at(2)) == 2,
          "print:printers version");
    check(printersFrame.size() > 9
              && (quint8(printersFrame.at(7)) == 0x00 && quint8(printersFrame.at(8)) == 0x08),
          "print:printers event id");
    check(printersFrame.mid(11).toHex().toUpper()
              == "0600000004726571310700000001085F8E1977000D00000000002000080000000020"
                 "06000000066F6E6C696E65060000000B4850204C617365724A657402",
          "print:printers payload", printersFrame.mid(11).toHex().toUpper());

    // 3. print:ready（0x86）解码
    QString event;
    QJsonObject data;
    const QByteArray ready =
        fromHex("0026026AE924000086001B03000000000000007B03000000000000000703000001A19EB4A000");
    BinaryProtocol::DecodeResult result =
        BinaryProtocol::decodeServerFrame(ready, &event, &data, &error);
    check(result == BinaryProtocol::DecodeResult::Ok && event == QLatin1String("print:ready"),
          "decode print:ready", error);
    check(data.value(QStringLiteral("mch_id")).toDouble() == 123.0, "print:ready mch_id");
    check(data.value(QStringLiteral("uid")).toDouble() == 7.0, "print:ready uid");
    check(data.value(QStringLiteral("at")).toDouble() == 1793664000000.0, "print:ready at");

    // 4. print:job（0x87）解码：含嵌套 content（lines + config）
    const QByteArray job = fromHex(
        "00E3026AE92400008700D80600000004706A5F3103000000000000007B060000000B4850204C61736572"
        "4A6574060000000463617264030000000000000001085F8E1977000E0000000000000000000000000006"
        "085F8E1977001000000000000000000000000000100201085F8E1977000E000000000000000000000000"
        "006003000000000000005A03000000000000005A030000000000000010020700000001085F8E1977000E"
        "08000000000000000000000000080600000006E5BCA0E4B889060000000663656E746572060000000003"
        "000000000000000003000001A19EB4A000");
    event.clear();
    data = QJsonObject();
    result = BinaryProtocol::decodeServerFrame(job, &event, &data, &error);
    check(result == BinaryProtocol::DecodeResult::Ok && event == QLatin1String("print:job"),
          "decode print:job", error);
    check(data.value(QStringLiteral("job_id")).toString() == QLatin1String("pj_1"),
          "print:job job_id");
    check(data.value(QStringLiteral("template")).toString() == QLatin1String("card"),
          "print:job template");
    check(data.value(QStringLiteral("copies")).toInt() == 1, "print:job copies");
    const QJsonObject content = data.value(QStringLiteral("content_json")).toObject();
    const QJsonArray lines = content.value(QStringLiteral("lines")).toArray();
    check(lines.size() == 1, "print:job content lines");
    check(lines.at(0).toObject().value(QStringLiteral("text")).toString()
              == QStringLiteral("张三"),
          "print:job line text");
    check(lines.at(0).toObject().value(QStringLiteral("align")).toString()
              == QLatin1String("center"),
          "print:job line align");
    const QJsonObject config = content.value(QStringLiteral("config")).toObject();
    check(config.value(QStringLiteral("size")).toObject().value(QStringLiteral("w")).toInt() == 90,
          "print:job config size");
    check(config.value(QStringLiteral("font_size")).toInt() == 16, "print:job font_size");
    check(config.value(QStringLiteral("filter_special_chars")).toBool(), "print:job filter");

    // 5. 未知事件应被忽略而不是报错
    QByteArray unknown = ready;
    unknown[7] = char(0x00);
    unknown[8] = char(0xFE);
    event.clear();
    result = BinaryProtocol::decodeServerFrame(unknown, &event, &data, &error);
    check(result == BinaryProtocol::DecodeResult::UnknownEvent, "unknown event ignored");

    // 6. 长度不符必须拒绝
    QByteArray broken = ready;
    broken[0] = char(0x00);
    broken[1] = char(0x01);
    result = BinaryProtocol::decodeServerFrame(broken, &event, &data, &error);
    check(result == BinaryProtocol::DecodeResult::Invalid, "bad frame rejected");

    if (g_failures == 0) {
        std::printf("ALL PASS\n");
    } else {
        std::printf("%d FAILURE(S)\n", g_failures);
    }
    return g_failures == 0 ? 0 : 1;
}
