#include "assistantinfopipeserver.h"

#include <QLocalServer>
#include <QLocalSocket>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>

#include "db/asetusmodel.h"
#include "db/kirjanpito.h"
#include "pilvi/pilvimodel.h"

namespace {

QString currentBookAddress()
{
    if( !kp()->asetukset() ) {
        return QString();
    }

    const QString street = kp()->asetukset()->asetus(AsetusModel::Katuosoite).trimmed();
    const QString postCode = kp()->asetukset()->asetus(AsetusModel::Postinumero).trimmed();
    const QString city = kp()->asetukset()->asetus(AsetusModel::Kaupunki).trimmed();

    QStringList rows;
    if( !street.isEmpty() ) {
        rows.append(street);
    }

    const QString postalRow = QStringLiteral("%1 %2").arg(postCode, city).trimmed();
    if( !postalRow.isEmpty() ) {
        rows.append(postalRow);
    }

    return rows.join(QStringLiteral(", "));
}

QByteArray compactJson(const QJsonObject& object)
{
    return QJsonDocument(object).toJson(QJsonDocument::Compact);
}

}

AssistantInfoPipeServer::AssistantInfoPipeServer(QObject *parent)
    : QObject(parent),
      server_(new QLocalServer(this))
{
    connect(server_, &QLocalServer::newConnection, this, &AssistantInfoPipeServer::handleNewConnection);
    startListening();
}

void AssistantInfoPipeServer::startListening()
{
    if( server_->isListening() ) {
        return;
    }

    QLocalServer::removeServer(serverName_);
    if( !server_->listen(serverName_) ) {
        QLocalServer::removeServer(serverName_);
        server_->listen(serverName_);
    }
}

void AssistantInfoPipeServer::handleNewConnection()
{
    while( server_->hasPendingConnections() ) {
        QLocalSocket* socket = server_->nextPendingConnection();
        if( !socket ) {
            continue;
        }

        connect(socket, &QLocalSocket::readyRead, this, [this, socket]() {
            handleRequest(socket);
        });
        connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
    }
}

void AssistantInfoPipeServer::handleRequest(QLocalSocket *socket)
{
    if( !socket ) {
        return;
    }

    const QByteArray command = socket->readAll().trimmed();
    if( command.isEmpty() ) {
        return;
    }

    socket->write(responseJson(command));
    socket->flush();
    socket->disconnectFromServer();
}

QByteArray AssistantInfoPipeServer::responseJson(const QByteArray& command) const
{
    const PilviModel* pilvi = kp()->pilvi();
    const QString token = pilvi ? pilvi->token().trimmed() : QString();
    const QString email = pilvi ? pilvi->kayttaja().email().trimmed() : QString();
    const QString name = pilvi ? pilvi->kayttaja().nimi().trimmed() : QString();
    const QString company = kp()->asetukset() ? kp()->asetukset()->nimi().trimmed() : QString();
    const QString address = currentBookAddress();
    const bool hasLogin = !token.isEmpty() || !email.isEmpty();
    const int cloudId = pilvi ? pilvi->pilviId() : 0;

    if( command == "GET_TOKEN" ) {
        if( token.isEmpty() ) {
            return compactJson(QJsonObject{
                { QStringLiteral("ok"), false },
                { QStringLiteral("error"), QStringLiteral("no_token") }
            });
        }

        return compactJson(QJsonObject{
            { QStringLiteral("ok"), true },
            { QStringLiteral("token"), token },
            { QStringLiteral("scope"), cloudId > 0 ? QStringLiteral("cloud") : QStringLiteral("user") },
            { QStringLiteral("cloud_id"), cloudId }
        });
    }

    if( command == "GET_USER" ) {
        return compactJson(QJsonObject{
            { QStringLiteral("ok"), hasLogin || !company.isEmpty() },
            { QStringLiteral("logged_in"), hasLogin },
            { QStringLiteral("email"), email },
            { QStringLiteral("name"), name },
            { QStringLiteral("company"), company },
            { QStringLiteral("address"), address },
            { QStringLiteral("cloud_id"), cloudId }
        });
    }

    return compactJson(QJsonObject{
        { QStringLiteral("ok"), false },
        { QStringLiteral("error"), QStringLiteral("unknown_command") }
    });
}
