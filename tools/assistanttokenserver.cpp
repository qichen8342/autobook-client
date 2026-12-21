#include "assistanttokenserver.h"

#include <QLocalServer>
#include <QLocalSocket>
#include <QJsonDocument>
#include <QJsonObject>

#include "db/asetusmodel.h"
#include "db/kirjanpito.h"
#include "pilvi/pilvimodel.h"

namespace {

QString nykyKirjanpidonOsoite()
{
    if( !kp()->asetukset() ) {
        return QString();
    }

    const QString katuosoite = kp()->asetukset()->asetus(AsetusModel::Katuosoite).trimmed();
    const QString postinumero = kp()->asetukset()->asetus(AsetusModel::Postinumero).trimmed();
    const QString kaupunki = kp()->asetukset()->asetus(AsetusModel::Kaupunki).trimmed();

    QStringList rivit;
    if( !katuosoite.isEmpty() ) {
        rivit.append(katuosoite);
    }

    const QString postirivi = QStringLiteral("%1 %2").arg(postinumero, kaupunki).trimmed();
    if( !postirivi.isEmpty() ) {
        rivit.append(postirivi);
    }

    return rivit.join(QStringLiteral(", "));
}

QByteArray jsonBytes(const QJsonObject& object)
{
    return QJsonDocument(object).toJson(QJsonDocument::Compact);
}

}

AssistantTokenServer::AssistantTokenServer(QObject *parent)
    : QObject(parent),
      server_(new QLocalServer(this))
{
    connect(server_, &QLocalServer::newConnection, this, &AssistantTokenServer::handleNewConnection);
    aloitaKuuntelu();
}

void AssistantTokenServer::aloitaKuuntelu()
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

void AssistantTokenServer::handleNewConnection()
{
    while( server_->hasPendingConnections() ) {
        QLocalSocket* socket = server_->nextPendingConnection();
        if( !socket ) {
            continue;
        }

        connect(socket, &QLocalSocket::readyRead, this, [this, socket]() {
            kasittelePyynto(socket);
        });
        connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
    }
}

void AssistantTokenServer::kasittelePyynto(QLocalSocket *socket)
{
    if( !socket ) {
        return;
    }

    const QByteArray command = socket->readAll().trimmed();
    if( command.isEmpty() ) {
        return;
    }

    socket->write(vastausJson(command));
    socket->flush();
    socket->disconnectFromServer();
}

QByteArray AssistantTokenServer::vastausJson(const QByteArray& command) const
{
    const PilviModel* pilvi = kp()->pilvi();
    const QString token = pilvi ? pilvi->token().trimmed() : QString();
    const QString email = pilvi ? pilvi->kayttaja().email().trimmed() : QString();
    const QString name = pilvi ? pilvi->kayttaja().nimi().trimmed() : QString();
    const QString company = kp()->asetukset() ? kp()->asetukset()->nimi().trimmed() : QString();
    const QString address = nykyKirjanpidonOsoite();
    const bool hasLogin = !token.isEmpty() || !email.isEmpty();
    const int cloudId = pilvi ? pilvi->pilviId() : 0;

    if( command == "GET_TOKEN" ) {
        if( token.isEmpty() ) {
            return jsonBytes(QJsonObject{
                { QStringLiteral("ok"), false },
                { QStringLiteral("error"), QStringLiteral("no_token") }
            });
        }

        return jsonBytes(QJsonObject{
            { QStringLiteral("ok"), true },
            { QStringLiteral("token"), token },
            { QStringLiteral("scope"), cloudId > 0 ? QStringLiteral("cloud") : QStringLiteral("user") },
            { QStringLiteral("cloud_id"), cloudId }
        });
    }

    if( command == "GET_USER" ) {
        return jsonBytes(QJsonObject{
            { QStringLiteral("ok"), hasLogin || !company.isEmpty() },
            { QStringLiteral("logged_in"), hasLogin },
            { QStringLiteral("email"), email },
            { QStringLiteral("name"), name },
            { QStringLiteral("company"), company },
            { QStringLiteral("address"), address },
            { QStringLiteral("cloud_id"), cloudId }
        });
    }

    return jsonBytes(QJsonObject{
        { QStringLiteral("ok"), false },
        { QStringLiteral("error"), QStringLiteral("unknown_command") }
    });
}
