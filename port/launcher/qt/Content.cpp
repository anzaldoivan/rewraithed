#include "MainWindow.h"
#include "RaLogin.h"
#include "ui_MainWindow.h"

extern "C"
{
#include "dc_disc.h"
#include "lost_levels.h"
#include "pc_disc.h"
#include "proto_areas.h"
#include "proto_disc.h"
}

#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QEventLoop>
#include <QFileDialog>
#include <QFormLayout>
#include <QFutureWatcher>
#include <QInputDialog>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QList>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QProgressDialog>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStringList>
#include <QUrl>
#include <QVBoxLayout>
#include <QtConcurrentRun>

namespace
{
QString mediaMessage(const char *message)
{
    return QString::fromUtf8(message).replace('\\', '/');
}
} // namespace

bool MainWindow::validateContent()
{
    char problem[1024] = {};
    const int movies = MOVIES_DC - ui->gameMovies->currentIndex();
    const bool changedMovies = movies != settings.gameMovies;
    const bool needsDreamcast =
        (!settings.dcModels && ui->dcModels->isChecked()) || (changedMovies && movies == MOVIES_DC);
    const bool needsPrototype = !settings.protoAssets && ui->protoAssets->isChecked();
    if ((needsDreamcast && !dc_disc_locate(nullptr, 0, problem, sizeof(problem))) ||
        (changedMovies && movies == MOVIES_PC && !pc_disc_locate(problem, sizeof(problem))) ||
        (needsPrototype && !proto_disc_locate(nullptr, 0, problem, sizeof(problem))))
    {
        const QSignalBlocker blockMovies(ui->gameMovies);
        const QSignalBlocker blockModels(ui->dcModels);
        const QSignalBlocker blockPrototypeAssets(ui->protoAssets);
        ui->gameMovies->setCurrentIndex(MOVIES_DC - settings.gameMovies);
        ui->dcModels->setChecked(settings.dcModels);
        ui->protoAssets->setChecked(settings.protoAssets);
        QMessageBox::warning(this, tr("Missing media"), mediaMessage(problem));
        return false;
    }
    settings.dcModels = ui->dcModels->isChecked();
    settings.protoAssets = ui->protoAssets->isChecked();
    settings.gameMovies = movies;
    return true;
}

void MainWindow::editMods()
{
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Mods"));
    auto *layout = new QVBoxLayout(&dialog);
    FolderMod folders[MAX_FOLDER_MODS]{};
    const int folderCount = mod_folders_list(folders, MAX_FOLDER_MODS);
    QList<QCheckBox *> boxes;
    for (int i = 0; i < MOD_COUNT + folderCount; i++)
    {
        auto *box = new QCheckBox;
        boxes.append(box);
        layout->addWidget(box);
        if (i < MOD_COUNT)
        {
            box->setText(port_mods[i].name);
            box->setToolTip(port_mods[i].description);
            box->setChecked(settings.mods[i]);
            if (!port_mods[i].available)
            {
                box->setEnabled(false);
                box->setToolTip(tr("Requires a build with the MPEG-2 decoder."));
            }
        }
        else
        {
            const auto &mod = folders[i - MOD_COUNT];
            box->setText(QString::fromUtf8(mod.name) + (mod.author[0] ? tr(" by %1").arg(mod.author) : QString()));
            box->setToolTip(mod.description);
            for (int j = 0; j < settings.folderModCount; j++)
            {
                if (!qstricmp(settings.folderMods[j], mod.folder))
                {
                    box->setChecked(true);
                }
            }
        }
        connect(box, &QCheckBox::clicked, &dialog,
                [&, i, box](bool enabled)
                {
                    char problem[1024] = {};
                    if (enabled &&
                        !(i < MOD_COUNT ? port_mods[i].available(problem, sizeof(problem))
                                        : mod_folders_available(&folders[i - MOD_COUNT], problem, sizeof(problem))))
                    {
                        box->setChecked(false);
                        QMessageBox::warning(&dialog, tr("Missing content"), mediaMessage(problem));
                    }
                });
    }
    auto *open = new QPushButton(tr("Open Mods Folder"));
    layout->addWidget(open);
    connect(open, &QPushButton::clicked, &dialog,
            [this]
            {
                QString path = executableDirectory + "/mods";
                QDir().mkpath(path);
                QDesktopServices::openUrl(QUrl::fromLocalFile(path));
            });
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted)
    {
        return;
    }
    for (int i = 0; i < MOD_COUNT; i++)
    {
        settings.mods[i] = boxes[i]->isChecked();
    }
    settings.folderModCount = 0;
    for (int i = 0; i < folderCount; i++)
    {
        if (boxes[MOD_COUNT + i]->isChecked())
        {
            qstrncpy(settings.folderMods[settings.folderModCount++], folders[i].folder, FOLDER_MOD_NAME);
        }
    }
    saveSettings();
}

void MainWindow::importAreas(bool lost)
{
    const QString title = lost ? ui->lost->text() : ui->earlier->text();
    if (!lost || !lost_levels_ready())
    {
        char folder[1024] = {};
        if (lost && !lost_levels_find_remaster(folder, sizeof(folder)))
        {
            QString path = QFileDialog::getExistingDirectory(this, tr("Select Soul Reaver I-II Remastered"));
            if (path.isEmpty())
            {
                return;
            }
            if (!lost_levels_check_remaster(path.toLocal8Bit().constData(), folder, sizeof(folder)))
            {
                QMessageBox::warning(this, title, tr("Select the folder containing TEXTURES.BIG or its parent."));
                return;
            }
        }
        QProgressDialog progress(tr("Reading game files…"), QString(), 0, 0, this);
        progress.setWindowTitle(title);
        progress.setCancelButton(nullptr);
        progress.setWindowModality(Qt::ApplicationModal);
        progress.setMinimumDuration(0);
        QFutureWatcher<bool> watcher;
        char report[8192] = {};
        auto updateProgress = [](void *ctx, const char *text)
        {
            auto *target = static_cast<QProgressDialog *>(ctx);
            QMetaObject::invokeMethod(target, &QProgressDialog::setLabelText, Qt::QueuedConnection,
                                      QString::fromUtf8(text));
        };
        QEventLoop loop;
        connect(&watcher, &QFutureWatcher<bool>::finished, &loop, &QEventLoop::quit);
        watcher.setFuture(QtConcurrent::run(
            [&]
            {
                return (lost ? lost_levels_extract(folder, updateProgress, &progress, report, sizeof(report))
                             : proto_areas_extract(updateProgress, &progress, report, sizeof(report))) > 0;
            }));
        progress.show();
        loop.exec();
        watcher.waitForFinished();
        progress.hide();
        if (!watcher.result())
        {
            QMessageBox::warning(this, title,
                                 report[0] ? QString::fromUtf8(report)
                                           : tr("Place dated prototype archives or extracted disc folders in proto/ "
                                                "(for example 1999-07-14)."));
            return;
        }
        if (report[0])
        {
            QMessageBox::information(this, title, QString::fromUtf8(report));
        }
    }
    QStringList labels;
    QString date = "lost";
    bool ok = false;
    if (lost)
    {
        for (auto &level : lost_levels)
        {
            labels << QString("%1 — %2").arg(level.group, level.name);
        }
    }
    else
    {
        char dates[128][PROTO_DATE_SIZE];
        const int dateCount = qMin(128, proto_areas_dates(dates, 128));
        QStringList choices;
        for (int i = 0; i < dateCount; i++)
        {
            choices << dates[i];
        }
        date = QInputDialog::getItem(this, title, tr("Prototype"), choices, 0, false, &ok);
        if (!ok)
        {
            return;
        }
        auto add = [](void *ctx, const char *unit, int startable)
        {
            if (startable)
            {
                static_cast<QStringList *>(ctx)->append(unit);
            }
        };
        if (proto_areas_read(date.toLatin1().constData(), add, nullptr, &labels) != 1 || labels.isEmpty())
        {
            QMessageBox::warning(this, title, tr("Incompatible level format or no startable areas."));
            return;
        }
    }
    QString choice = QInputDialog::getItem(
        this, title, lost ? tr("Object textures, animated textures and sound are unfinished.") : tr("Area"), labels, 0,
        false, &ok);
    if (!ok)
    {
        return;
    }
    QString unit = lost ? QString(lost_levels[labels.indexOf(choice)].unit) : choice;
    ui->area->addItem(date + " / " + choice, unit);
    int index = ui->area->count() - 1;
    ui->area->setItemData(index, date, Qt::UserRole + 1);
    ui->area->setCurrentIndex(index);
}

QNetworkRequest RaLogin::request()
{
    QNetworkRequest request(QUrl("https://retroachievements.org/dorequest.php"));
    // Match the Windows launcher's numeric beta version.
    QByteArray version(REWRAITHED_VERSION);
    if (!version.isEmpty() && version.back() >= 'a' && version.back() <= 'z')
    {
        int beta = version.back() - 'a' + 1;
        version.chop(1);
        version += "." + QByteArray::number(beta);
    }
    request.setRawHeader("User-Agent", "Rewraithed/" + version + " (Linux) Launcher");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/x-www-form-urlencoded");
    request.setTransferTimeout(30000);
    return request;
}

QByteArray RaLogin::form(const QString &user, const QString &password)
{
    return "r=login2&u=" + QUrl::toPercentEncoding(user.trimmed()) + "&p=" + QUrl::toPercentEncoding(password);
}

RaLogin::Result RaLogin::parse(QNetworkReply::NetworkError networkError, int httpStatus, const QByteArray &data,
                               const QString &user)
{
    auto fail = [](const QString &message) { return Result{{}, {}, message}; };
    if (httpStatus == 429)
    {
        return fail(QObject::tr("Too many sign-in attempts. Wait before trying again (HTTP 429)."));
    }
    if (httpStatus >= 500)
    {
        return fail(QObject::tr("RetroAchievements is unavailable (HTTP %1). Try again later.").arg(httpStatus));
    }
    if (httpStatus >= 300 && httpStatus < 400)
    {
        return fail(QObject::tr("Unexpected redirect from RetroAchievements (HTTP %1). Check your network.").arg(httpStatus));
    }
    if (!httpStatus || (httpStatus == 200 && networkError != QNetworkReply::NoError))
    {
        switch (networkError)
        {
        case QNetworkReply::HostNotFoundError:
            return fail(QObject::tr("Could not resolve retroachievements.org. Check your DNS connection."));
        case QNetworkReply::SslHandshakeFailedError:
            return fail(QObject::tr("Secure connection failed. Check your system clock and CA certificates."));
        case QNetworkReply::TimeoutError:
        case QNetworkReply::OperationCanceledError:
            return fail(QObject::tr("The connection to RetroAchievements timed out."));
        default:
            return fail(QObject::tr("Could not connect to RetroAchievements (network error %1).").arg(networkError));
        }
    }

    auto json = QJsonDocument::fromJson(data).object();
    if (json["Code"].toString() == "invalid_credentials")
    {
        return fail(QObject::tr("RetroAchievements rejected the username or password."));
    }
    if (!json["Success"].toBool() || httpStatus != 200)
    {
        // Never echo arbitrary response bodies, which may contain credentials.
        if (json["Code"].toString() == "access_denied" || httpStatus == 403)
        {
            return fail(
                QObject::tr("RetroAchievements denied access (HTTP %1). Check your account on the website.").arg(httpStatus));
        }
        if (json["Success"].isBool() || json.contains("Error"))
        {
            return fail(QObject::tr("RetroAchievements rejected sign-in (HTTP %1). Verify your account on the website.")
                            .arg(httpStatus));
        }
        return fail(QObject::tr("Unexpected RetroAchievements response (HTTP %1).").arg(httpStatus));
    }

    auto valid = [](const QByteArray &value, size_t capacity)
    {
        return !value.isEmpty() && size_t(value.size()) < capacity && !value.contains('\r') && !value.contains('\n') &&
               !value.contains('\0');
    };
    QByteArray token = json["Token"].toString().toUtf8();
    QByteArray name = json["User"].toString(user.trimmed()).toUtf8();
    if (!valid(name, sizeof(PortSettings::raUser)) || !valid(token, sizeof(PortSettings::raToken)))
    {
        return fail(QObject::tr("RetroAchievements returned an invalid username or login token."));
    }
    return {name, token, {}};
}

void MainWindow::account()
{
    QDialog dialog(this);
    dialog.setWindowTitle(tr("RetroAchievements"));
    auto *layout = new QFormLayout(&dialog);
    QLineEdit user(settings.raUser);
    QLineEdit password;
    password.setEchoMode(QLineEdit::Password);
    layout->addRow(tr("Username"), &user);
    layout->addRow(tr("Password"), &password);
    QLabel status(tr("Casual mode. Only your username and login token are saved."));
    status.setTextFormat(Qt::PlainText);
    status.setWordWrap(true);
    layout->addRow(&status);
    QDialogButtonBox buttons(QDialogButtonBox::Cancel);
    auto *login = buttons.addButton(tr("Sign in"), QDialogButtonBox::AcceptRole);
    auto *logout = buttons.addButton(tr("Sign out"), QDialogButtonBox::DestructiveRole);
    logout->setEnabled(settings.raToken[0] != 0);
    layout->addRow(&buttons);
    QNetworkAccessManager network;
    auto commit = [&](QByteArray name, QByteArray token)
    {
        const PortSettings previousSettings = settings;
        const QSignalBlocker blockAchievements(ui->achievements);
        qstrncpy(settings.raUser, name.constData(), sizeof(settings.raUser));
        qstrncpy(settings.raToken, token.constData(), sizeof(settings.raToken));
        ui->achievements->setChecked(!token.isEmpty());
        if (saveSettings())
        {
            dialog.accept();
        }
        else
        {
            settings = previousSettings;
            ui->achievements->setChecked(previousSettings.achievements);
            status.setText(tr("Could not save account changes."));
        }
    };
    connect(&buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(logout, &QPushButton::clicked, &dialog, [&] { commit({}, {}); });
    connect(login, &QPushButton::clicked, &dialog,
            [&]
            {
                if (user.text().trimmed().isEmpty() || password.text().isEmpty())
                {
                    status.setText(tr("Enter your username and password."));
                    return;
                }
                auto *reply = network.post(RaLogin::request(), RaLogin::form(user.text(), password.text()));
                password.clear();
                password.setEnabled(false);
                logout->setEnabled(false);
                login->setEnabled(false);
                user.setEnabled(false);
                status.setText(tr("Signing in…"));
                connect(reply, &QNetworkReply::finished, &dialog,
                        [&, reply]
                        {
                            auto result = RaLogin::parse(
                                reply->error(), reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(),
                                reply->readAll(), user.text());
                            reply->deleteLater();
                            login->setEnabled(true);
                            logout->setEnabled(settings.raToken[0] != 0);
                            user.setEnabled(true);
                            password.setEnabled(true);
                            if (!result.error.isEmpty())
                            {
                                status.setText(result.error);
                                password.setFocus();
                                return;
                            }
                            commit(result.user, result.token);
                        });
            });
    dialog.exec();
}
