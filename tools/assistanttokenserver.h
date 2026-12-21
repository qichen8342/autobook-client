#pragma once

#include <QObject>
#include <QString>

class QLocalServer;
class QLocalSocket;

class AssistantTokenServer : public QObject
{
    Q_OBJECT
public:
    explicit AssistantTokenServer(QObject *parent = nullptr);

private slots:
    void handleNewConnection();

private:
    void aloitaKuuntelu();
    void kasittelePyynto(QLocalSocket* socket);
    QByteArray vastausJson(const QByteArray& command) const;

    QLocalServer* server_ = nullptr;
    QString serverName_ = QStringLiteral("kitsas_assistant_token");
};
