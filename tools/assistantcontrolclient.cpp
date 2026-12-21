#include "assistantcontrolclient.h"

#include <QLocalSocket>

AssistantControlClient::AssistantControlClient(QObject *parent)
    : QObject(parent)
{
}

void AssistantControlClient::setServerName(const QString &name)
{
    if (!name.trimmed().isEmpty()) {
        serverName_ = name.trimmed();
    }
}

bool AssistantControlClient::sendCommand(const QString &command)
{
    if (command.trimmed().isEmpty()) {
        return false;
    }

    QLocalSocket socket;
    socket.connectToServer(serverName_);
    if (!socket.waitForConnected(50)) {
        return false;
    }

    QByteArray payload = command.trimmed().toUtf8();
    payload.append('\n');
    socket.write(payload);
    socket.flush();
    socket.waitForBytesWritten(50);
    socket.disconnectFromServer();
    return true;
}
