#ifndef INTEGRATIONTESTLOG_H
#define INTEGRATIONTESTLOG_H

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QTextStream>
#include <QDateTime>
#include <QMetaType>
#include <QString>
#include <QStandardPaths>

#include "integrationtesthooks.h"

class IntegrationTestLog
{
public:
    static bool enabled()
    {
        return IntegrationTestHooks::mode();
    }

    static bool shouldLogTositeLoaded(int tositeId)
    {
        const int targetId = IntegrationTestHooks::openTositeId();
        return enabled() && (targetId <= 0 || targetId == tositeId);
    }

    static bool shouldLogStatementPdf(const QString& query, QString* statementDate = nullptr)
    {
        if( !enabled() || !query.startsWith("0/TP_") ) {
            return false;
        }
        if( statementDate ) {
            *statementDate = query.mid(5);
        }
        return true;
    }

    template<typename... Args>
    static void info(Args&&... args)
    {
        if( !enabled() ) {
            return;
        }
        write(qInfo(), std::forward<Args>(args)...);
    }

    template<typename... Args>
    static void warning(Args&&... args)
    {
        if( !enabled() ) {
            return;
        }
        write(qWarning(), std::forward<Args>(args)...);
    }

    template<typename... Args>
    static void configWarning(Args&&... args)
    {
        write(qWarning(), std::forward<Args>(args)...);
    }

private:
    static void append(QDebug&)
    {
    }

    template<typename First, typename... Rest>
    static void append(QDebug& debug, First&& first, Rest&&... rest)
    {
        debug << std::forward<First>(first);
        append(debug, std::forward<Rest>(rest)...);
    }

    template<typename... Args>
    static void write(QDebug debug, Args&&... args)
    {
        debug << "[LI]";
        append(debug, std::forward<Args>(args)...);
        appendToFile(std::forward<Args>(args)...);
    }

    static QString logFilePath()
    {
        return QDir::temp().filePath("autobook_integration_test.log");
    }

    static void appendToFile()
    {
    }

    template<typename... Args>
    static void appendToFile(Args&&... args)
    {
        QFile file(logFilePath());
        if( !file.open(QIODevice::Append | QIODevice::Text) ) {
            return;
        }

        QTextStream stream(&file);
        stream.setEncoding(QStringConverter::Utf8);
        stream << QDateTime::currentDateTime().toString(Qt::ISODateWithMs) << " [LI]";
        appendText(stream, std::forward<Args>(args)...);
        stream << '\n';
    }

    static void appendText(QTextStream&)
    {
    }

    template<typename First, typename... Rest>
    static void appendText(QTextStream& stream, First&& first, Rest&&... rest)
    {
        stream << ' ' << toString(std::forward<First>(first));
        appendText(stream, std::forward<Rest>(rest)...);
    }

    static QString toString(const QString& value)
    {
        return value;
    }

    static QString toString(QStringView value)
    {
        return value.toString();
    }

    static QString toString(QLatin1StringView value)
    {
        return value.toString();
    }

    static QString toString(const char* value)
    {
        return QString::fromUtf8(value ? value : "");
    }

    static QString toString(bool value)
    {
        return value ? QStringLiteral("true") : QStringLiteral("false");
    }

    template<std::size_t N>
    static QString toString(const char (&value)[N])
    {
        return QString::fromUtf8(value);
    }

    template<typename T>
    static QString toString(const T& value)
    {
        return QVariant::fromValue(value).toString();
    }
};

#endif // INTEGRATIONTESTLOG_H
