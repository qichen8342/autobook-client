#pragma once

#include <QObject>
#include <QString>

class QLocalServer;
class QLocalSocket;

class AssistantInfoPipeServer : public QObject
{
    Q_OBJECT
public:
    explicit AssistantInfoPipeServer(QObject *parent = nullptr);

private slots:
    void handleNewConnection();

private:
    void startListening();
    void handleRequest(QLocalSocket* socket);
    QByteArray responseJson(const QByteArray& command) const;

    QLocalServer* server_ = nullptr;
    QString serverName_ = QStringLiteral("kitsas_assistant_token");
};
