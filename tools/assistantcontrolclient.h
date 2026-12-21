#pragma once

#include <QObject>
#include <QString>

class AssistantControlClient : public QObject
{
    Q_OBJECT
public:
    explicit AssistantControlClient(QObject *parent = nullptr);

    void setServerName(const QString &name);
    bool sendCommand(const QString &command);

private:
    QString serverName_ = "kitsas_assistant_control";
};
