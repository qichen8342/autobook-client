#ifndef DEBUGTRACE_H
#define DEBUGTRACE_H

#include <QFile>
#include <QDir>
#include <QDateTime>
#include <QTextStream>

inline void debugTrace(const QString& tag)
{
    QFile f(QDir::tempPath() + "/autobook_trace.log");
    if( f.open(QIODevice::Append | QIODevice::Text) ) {
        QTextStream ts(&f);
        ts << QDateTime::currentDateTime().toString(Qt::ISODateWithMs) << " " << tag << "\n";
    }
}

#endif // DEBUGTRACE_H
