#ifndef REWRAITHED_RA_LOGIN_H
#define REWRAITHED_RA_LOGIN_H

#include <QByteArray>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QString>

namespace RaLogin
{
QNetworkRequest request();
QByteArray form(const QString &user, const QString &password);

struct Result
{
    QByteArray user;
    QByteArray token;
    QString error;
};

Result parse(QNetworkReply::NetworkError networkError, int httpStatus, const QByteArray &data, const QString &user);
} // namespace RaLogin

#endif
