#pragma once
#include <QString>
#include <QStringList>
#include <QHash>

/**
 * 将报表 key（如 "tase/yleinen"）映射为“可翻译的显示名”。
 * 注意：显示名进入 .ts，key 仍用于内部逻辑（保存/加载）。
 */
class ReportKeyNames
{
public:
    // 返回用于 UI 的显示名（已翻译）。未收录的 key（例如用户复制出来的报表）
    // 依次取设置 "<key>/nimi" 的多语言名称、报表定义里的 nimi / muoto，
    // 最后才原样返回 key。
    static QString displayName(const QString& key);

    // 列出某一类报表（"tase/" 或 "tulos/"）的报表 key。
    // 设置里同一前缀下还存着 "tase/PMA/nimi" 这类“报表名称翻译”，
    // 它们不是报表，必须排除，否则下拉框会出现原始 key 和重复项。
    static QStringList reportKeys(const QString& prefix);

    // 暴露完整表，便于枚举或测试
    static const QHash<QString, QString>& table();
};
