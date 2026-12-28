/* Drives the launcher's windows as a player would and reads back rewraithed.ini. GitHub's answers
 * come from curl.c. */
#include "launcher_qt.h"

extern "C"
{
#include "lost_levels.h"
#include "proto_disc.h"
#include "update_window.h"
#include <winhttp.h>
}
#include "../common/disc_image.h"

#include <QtWidgets>

#include <functional>

static int step;
static int failures;

static void check(bool ok, const char *what)
{
    if (!ok)
    {
        fprintf(stderr, "FAIL: %s\n", what);
        failures++;
    }
}

static QString iniPath() { return QCoreApplication::applicationDirPath() + "/rewraithed.ini"; }

static bool saved(const QByteArray &line)
{
    QFile file(iniPath());
    return file.open(QIODevice::ReadOnly) && file.readAll().split('\n').contains(line);
}

static QWidget *window(const char *title)
{
    for (QWidget *w : QApplication::topLevelWidgets())
    {
        if (w->isVisible() && w->windowTitle() == title)
        {
            return w;
        }
    }
    return nullptr;
}

static QAbstractButton *button(QWidget *in, const char *text)
{
    for (auto *b : in->findChildren<QAbstractButton *>())
    {
        if (b->text() == text)
        {
            return b;
        }
    }
    return nullptr;
}

/* the Yes or No check on the row of an option's label */
static QAbstractButton *option(QWidget *in, const char *label, const char *answer)
{
    for (auto *l : in->findChildren<QLabel *>())
    {
        for (auto *b : in->findChildren<QCheckBox *>())
        {
            if (l->text() == label && b->text() == answer && b->y() == l->y() && b->x() > l->x() && b->x() < l->x() + 400)
            {
                return b;
            }
        }
    }
    return nullptr;
}

static bool press(QAbstractButton *b, const char *what)
{
    check(b != nullptr, what);
    if (b)
    {
        b->click();
    }
    return b != nullptr;
}

static void drive()
{
    /* A new timer each turn: one cannot fire again while a dialog it opened is up. */
    QTimer::singleShot(20, qApp, drive);

    QWidget *main = window("Rewraithed Launcher");
    QWidget *qols = window("QoLs");

    if (step == 0 && main)
    {
        step = 1;
        press(option(main, "VSync", "No"), "VSync No");
        check(saved("VSync=No"), "VSync=No saved");
        check(saved("PGXP=Yes"), "PGXP is on by default");
        check(saved("QuickMusic=Yes"), "QuickMusic is on by default");
        press(button(main, "QoLs"), "QoLs button"); /* returns once that window closes */
        check(saved("FireReaverLight=No"), "FireReaverLight=No saved");
        check(saved("QuickMusic=No"), "QuickMusic=No saved");
        check(saved("NoPuzzleRespawn=Yes"), "the other options stay");
        step = 2;
        press(button(main, "Play"), "Play button"); /* -uncut with July 14: a message, and no game */
        check(step == 3, "-uncut asks for Retail");
        main->close();
    }
    else if (auto *message = qobject_cast<QMessageBox *>(window("-uncut")); step == 2 && message)
    {
        check(message->text().contains("Retail"), "the message names Retail");
        step = 3;
        message->accept();
    }
    else if (step == 1 && qols)
    {
        press(option(qols, "Enable Reaver dynamic lighting", "No"), "Reaver lighting No");
        press(option(qols, "Faster music change between areas", "No"), "Faster music change No");
        press(button(qols, "OK"), "QoLs OK");
    }
}

/* a game beside the launcher, or in the AppImage's usr/games when none is there */
static void findGame()
{
    QTemporaryDir usr;
    QDir(usr.path()).mkdir("bin");
    const QString bin = usr.path() + "/bin";
    check(gameProgram(bin, "rewraithed") == bin + "/../games/rewraithed", "the AppImage's game");
    QFile game(bin + "/rewraithed");
    check(game.open(QIODevice::WriteOnly), "a game beside the launcher");
    check(gameProgram(bin, "rewraithed") == game.fileName(), "the game beside the launcher comes first");
}

static void write(const QString &path, const QByteArray &bytes)
{
    QFile file(path);
    check(file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size(), qPrintable(path));
}

static QByteArray read(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

#define NEW "1111111111111111111111111111111111111111"
#define OWN "2222222222222222222222222222222222222222"
#define FILES "https://github.com/fmil95/rewraithed/releases/download/"

static QString answers;     /* the folder of curl.c */
static PortSettings settings;
static HWND owner;
static const QByteArray ours = "a_linux.tar.gz";

static QByteArray sha256(const QByteArray &bytes) { return QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex(); }

/* the parts of GitHub's answer that the launcher reads. The checksum and the size are those of bytes. */
static QByteArray release(const QByteArray &tag, const QByteArray &commit, const QByteArray &file = ours,
                          const QByteArray &bytes = "x", const QByteArray &notes = "Notes")
{
    return "{\"tag_name\":\"" + tag + "\",\"target_commitish\":\"" + commit +
           "\",\"published_at\":\"2026-12-26T05:17:00Z\",\"assets\":[{\"size\":" + QByteArray::number(bytes.size()) +
           ",\"digest\":\"sha256:" + sha256(bytes) + "\",\"browser_download_url\":\"" FILES + tag + "/" + file +
           "\"}],\"body\":\"" + notes + "\"}";
}

static void answer(const QString &name, const QByteArray &bytes) { write(answers + "/" + name, bytes); }
static bool noAnswer(const QString &name) { return QFile::remove(answers + "/" + name); }
static QByteArray requests() { return read(answers + "/requests"); }

static void clearAnswers()
{
    for (const QString &name : QDir(answers).entryList(QDir::Files))
    {
        noAnswer(name);
    }
}

struct Browser : QObject
{
    Q_OBJECT
public:
    QString last;
public slots:
    void open(const QUrl &url) { last = url.toString(); }
};
static Browser browser;

/* the update window as the player sees it: "title | button | button" */
static QString view(QWidget *w)
{
    QMap<int, QString> buttons;
    QString title;
    for (auto *l : w->findChildren<QLabel *>())
    {
        title = l->y() == 50 ? l->text() : title;
    }
    for (auto *b : w->findChildren<QPushButton *>())
    {
        if (b->isVisible() && b->text() != "Open in Browser")
        {
            buttons[b->x()] = b->text();
        }
    }
    return (QStringList(title) + buttons.values()).join(" | ");
}

static QString detail(QWidget *w)
{
    for (auto *l : w->findChildren<QLabel *>())
    {
        if (l->y() == 76)
        {
            return l->text();
        }
    }
    return QString();
}

static QString notes(QWidget *w) { return w->findChild<QPlainTextEdit *>()->toPlainText(); }

static void choose(QWidget *w, int kind)
{
    auto *box = w->findChild<QComboBox *>();
    box->setCurrentIndex(kind);
    emit box->activated(kind);
}

static void key(QWidget *w, int code, Qt::Key name)
{
    QKeyEvent press(QEvent::KeyPress, name, Qt::NoModifier, code + 8, 0, 0);
    QApplication::sendEvent(w, &press);
}

/* Runs something that shows windows. Each step waits until it returns true, then the next one comes.
 * After the last one the windows close. With closes = false, they must do it themselves. */
using Steps = QList<std::function<bool()>>;
static void play(const char *name, const std::function<void()> &run, Steps steps, bool closes = true)
{
    QElapsedTimer clock;
    QTimer timer;
    QString last;
    QObject::connect(&timer, &QTimer::timeout,
                     [&]
                     {
                         if (QWidget *w = window("Update"))
                         {
                             last = view(w);
                         }
                         if ((!steps.isEmpty() || !closes) && clock.elapsed() < 4000)
                         {
                             if (!steps.isEmpty() && steps.first()())
                             {
                                 steps.removeFirst();
                                 clock.restart();
                             }
                             return;
                         }
                         for (const char *title : {"Update", "QoLs", "-uncut", "Game Version", "Lost Levels", "Mods", "Rewraithed Launcher"})
                         {
                             if (QWidget *w = window(title))
                             {
                                 w->close();
                                 return;
                             }
                         }
                     });
    clock.start();
    timer.start(1);
    run();
    if (!steps.isEmpty())
    {
        fprintf(stderr, "FAIL: %s: stopped %d steps before the end (%s)\n", name, (int)steps.size(), qPrintable(last));
        failures++;
    }
}

/* the update window alone, with steps that get it. Its result. */
static int updates(const char *name, const QList<std::function<bool(QWidget *)>> &steps, bool closes = true)
{
    int result = 0;
    Steps all;
    for (const auto &step : steps)
    {
        all << [step]
        {
            QWidget *w = window("Update");
            return w && step(w);
        };
    }
    play(name, [&] { result = update_dialog(owner, &settings, nullptr, 96, nullptr); }, all, closes);
    return result;
}

static std::function<bool(QWidget *)> shows(const char *text)
{
    return [=](QWidget *w) { return view(w) == text; };
}

static std::function<bool(QWidget *)> presses(const char *text)
{
    return [=](QWidget *w) { return press(button(w, text), text); };
}

#define OFFER " | Skip This Update | Remind Me Later | Update Now"

/* the buttons and the texts in each state */
static void states()
{
    const QByteArray version = "v" + QString::fromWCharArray(REWRAITHED_VERSION).toUtf8();
    const QByteArray mine = version.mid(1);
    const struct
    {
        const char *name, *build;
        int nightly;
        QByteArray answer;
        const char *view;
        QString detail, notes;
    } rows[] = {
        {"stable", "stable", 0, release("v99.0", "main", ours, QByteArray(3000000, 'x')), "Stable 99.0 is out" OFFER,
         "December 26, 2026 - 3 MB - you have " + mine, "Notes"},
        {"nightly", OWN, 1, release("nightly", NEW), "Nightly 1111111 is out" OFFER,
         "December 26, 2026 - 0 MB - you have " + mine + " nightly 2222222", "Notes"},
        {"nothing newer", "stable", 0, release(version, "main"), "You have the latest stable version | Close",
         mine + " - December 26, 2026", "Notes"},
        {"the same nightly", OWN, 1, release("nightly", OWN), "You have the latest nightly build | Close",
         mine + " nightly 2222222 - December 26, 2026", "Notes"},
        {"back to stable", OWN, 0, release("v0.1", "main"), "Stable 0.1 is available | Close | Go Back to Stable",
         "December 26, 2026 - 0 MB - it can be older than yours (" + mine + " nightly 2222222)", "Notes"},
        {"no file", "stable", 0, release("v99.0", "main", "b.dmg"), "Stable 99.0 has no file for this system | Close",
         "You have " + mine, "Notes"},
        {"no answer", "stable", 0, "", "GitHub does not have this build now | Close | Try Again", "You have " + mine, ""},
        {"a fault", "stable", 0, "<html>", "GitHub's answer has a fault | Close | Try Again", "You have " + mine, ""},
        {"a long answer", "stable", 0, release("v99.0", "main", ours, "x", QByteArray(2000000, 'x')),
         "Could not reach GitHub | Close | Try Again", "You have " + mine, ""},
        {"own build", "", 0, release("v99.0", "main"), "This is not an official build | Close",
         "Only builds from the project's page update themselves. You have " + mine, ""},
    };
    for (const auto &row : rows)
    {
        clearAnswers();
        if (!row.answer.isEmpty())
        {
            answer(row.nightly ? "nightly" : "latest", row.answer);
        }
        port_settings_defaults(&settings);
        settings.nightly = row.nightly;
        update_build = row.build;
        updates(row.name, {shows(row.view), [&](QWidget *w)
                           {
                               check(detail(w) == row.detail, qPrintable(row.name + (": " + detail(w))));
                               check(notes(w) == row.notes, row.name);
                               check(w->findChild<QComboBox *>()->currentIndex() == row.nightly, row.name);
                               check(w->findChild<QCheckBox *>()->isVisible() == (*row.build != 0), row.name);
                               check(!w->findChild<QProgressBar *>()->isVisible(), row.name);
                               return true;
                           }});
        check(requests().isEmpty() == !*row.build, "only an own build asks nothing");
        check(read(answers + "/sent").toInt() <= (1 << 20) + 16384, "a long answer stops at its limit");
    }

    /* Try Again */
    clearAnswers();
    update_build = "stable";
    updates("try again", {shows("GitHub does not have this build now | Close | Try Again"),
                          [](QWidget *w)
                          {
                              answer("latest", release("v99.0", "main"));
                              return press(button(w, "Try Again"), "Try Again");
                          },
                          shows("Stable 99.0 is out" OFFER)});
}

/* the kind of builds: saved at once, and only where it differs from the launcher's own */
static void picker()
{
    clearAnswers();
    answer("latest", release("v99.0", "main", ours, "x", "stable notes"));
    answer("nightly", release("nightly", NEW, ours, "x", "nightly notes"));
    for (const char *build : {"stable", OWN})
    {
        const bool nightly = *build != 's';
        port_settings_defaults(&settings);
        write(iniPath(), "");
        update_build = build;
        updates("picker", {[&](QWidget *w)
                           {
                               check(w->findChild<QComboBox *>()->currentIndex() == nightly, "the launcher's own kind first");
                               choose(w, !nightly);
                               check(saved(nightly ? "Nightly=No" : "Nightly=Yes"), "saved at once");
                               check(view(w) == "Looking for updates... | Close" && notes(w).isEmpty(), "a new check");
                               return true;
                           },
                           [&](QWidget *w) { return notes(w) == (nightly ? "stable notes" : "nightly notes"); },
                           [&](QWidget *w)
                           {
                               choose(w, nightly);
                               check(!saved("Nightly=No") && !saved("Nightly=Yes"), "the own kind is not saved");
                               return true;
                           },
                           [&](QWidget *w) { return notes(w) == (nightly ? "nightly notes" : "stable notes"); }});
    }

    /* the answer for nightlies comes after the player went back to stable */
    update_build = "stable";
    port_settings_defaults(&settings);
    settings.nightly = 1;
    answer("nightly.hang", "0");
    noAnswer("sent");
    updates("a late answer", {[](QWidget *) { return requests().contains("nightly"); },
                              [](QWidget *w)
                              {
                                  choose(w, 0);
                                  return true;
                              },
                              shows("Stable 99.0 is out" OFFER),
                              [](QWidget *)
                              {
                                  noAnswer("sent");
                                  noAnswer("nightly.hang");
                                  return true;
                              },
                              [](QWidget *) { return QFile::exists(answers + "/sent"); },
                              [n = 0](QWidget *w) mutable
                              {
                                  check(notes(w) == "stable notes", "a late answer is ignored");
                                  return ++n == 20;
                              }});
}

/* skip and later, the check at start, and the browser */
static void choices()
{
    clearAnswers();
    answer("latest", release("v99.0", "main"));
    update_build = "stable";
    port_settings_defaults(&settings);
    write(iniPath(), "");
    check(updates("later", {shows("Stable 99.0 is out" OFFER), presses("Remind Me Later")}) == UPDATE_NEWER, "still out");
    check(read(iniPath()).isEmpty(), "Remind Me Later saves nothing");
    updates("skip", {shows("Stable 99.0 is out" OFFER), presses("Skip This Update")});
    check(saved("SkippedUpdate=99.0"), "the skipped version");
    updates("a check by hand", {shows("Stable 99.0 is out" OFFER)});
    check(saved("SkippedUpdate="), "a check by hand forgets the skipped version");

    updates("check at start", {[](QWidget *w)
                               {
                                   auto *box = button(w, "Check for updates when the launcher starts");
                                   check(box && box->isChecked(), "the check at start is on");
                                   press(box, "check at start");
                                   check(saved("CheckForUpdates=No"), "off");
                                   press(box, "check at start");
                                   check(saved("CheckForUpdates=Yes"), "on");
                                   return true;
                               }});

    updates("browser", {[](QWidget *w)
                        {
                            press(button(w, "Open in Browser"), "Open in Browser");
                            check(browser.last == "https://github.com/fmil95/rewraithed/releases/latest", "the stable page");
                            choose(w, 1);
                            press(button(w, "Open in Browser"), "Open in Browser");
                            check(browser.last == "https://github.com/fmil95/rewraithed/releases/tag/nightly", "the nightly page");
                            choose(w, 0);
                            return true;
                        }});

    /* not in an AppImage, started from the AppImage of another program, and on macOS: the browser gets the file */
    for (const char *folder : {"", "/other"})
    {
        qputenv("APPDIR", folder);
        browser.last.clear();
        updates("download", {shows("Stable 99.0 is out | Skip This Update | Remind Me Later | Download"), presses("Download"),
                             [](QWidget *) { return browser.last == FILES "v99.0/a_linux.tar.gz"; }});
    }
    qputenv("APPDIR", QFile::encodeName(QCoreApplication::applicationDirPath()));
    check(!requests().contains("/download/"), "the launcher itself downloads nothing");
}

/* the AppImage replaces itself, and nothing else in its folder */
static void installUpdate()
{
    QTemporaryDir folder;
    QTemporaryDir made;
    const QString appImage = folder.path() + "/My Rewraithed";
    const auto entries = [&] { return QDir(folder.path()).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot); };
    const QStringList before = {"disc", "My Rewraithed", "rewraithed.ini"};

    QDir(made.path()).mkpath("rewraithedv99.0_linux/disc");
    const QString program = made.path() + "/rewraithedv99.0_linux/Rewraithed";
    QByteArray noise(3000000, 0); /* some megabytes for the progress, which gzip cannot make smaller */
    QRandomGenerator(1).fillRange(reinterpret_cast<quint32 *>(noise.data()), noise.size() / 4);
    write(program, "#!/bin/sh\necho new > \"${0%/*}/started\"\nexit\n" + noise);
    QFile::setPermissions(program, QFile::Permissions(0x7755));
    check(QProcess::execute("bsdtar", {"-C", made.path(), "-czf", made.path() + "/good", "rewraithedv99.0_linux"}) == 0, "bsdtar");
    const QByteArray good = read(made.path() + "/good");
    QByteArray changed = good;
    changed[changed.size() / 2] = changed[changed.size() / 2] ^ 1;

    clearAnswers();
    write(appImage, "old");
    write(folder.path() + "/rewraithed.ini", "settings");
    QDir(folder.path()).mkdir("disc");
    qputenv("APPIMAGE", QFile::encodeName(appImage));
    update_build = "stable";
    port_settings_defaults(&settings);
    answer("latest", release("v99.0", NEW, ours, good));

    /* no download, or one that is not the file of the answer */
    const struct
    {
        const char *name;
        QByteArray file;
        const char *view;
    } rows[] = {
        {"no file", "", "GitHub does not have this build now | Close | Try Again"},
        {"a changed file", changed, "The download is damaged, so it was not installed | Close | Try Again"},
        {"a cut file", good.left(good.size() / 2), "The download is damaged, so it was not installed | Close | Try Again"},
        {"a longer file", good + QByteArray(1000000, 'x'), "Could not download the update | Close | Try Again"},
    };
    for (const auto &row : rows)
    {
        row.file.isEmpty() ? (void)noAnswer(ours) : answer(ours, row.file);
        updates(row.name, {shows("Stable 99.0 is out" OFFER), presses("Update Now"), shows(row.view)});
        check(read(appImage) == "old" && entries() == before, row.name);
    }
    check(read(answers + "/sent").toInt() <= good.size() + 16384, "a longer file stops at the size in the answer");

    /* the right checksum, but not an archive */
    answer("latest", release("v99.0", NEW, ours, "not an archive"));
    answer(ours, "not an archive");
    updates("not an archive", {shows("Stable 99.0 is out" OFFER), presses("Update Now"),
                               shows("Not installed. The old version stays | Close | Try Again")});
    check(read(appImage) == "old" && entries() == before, "not an archive: the old version stays");

    /* Enter and Escape, as the window can open while the player types */
    answer("latest", release("v99.0", NEW, ours, good));
    answer(ours, good);
    noAnswer("requests");
    updates("keys", {shows("Stable 99.0 is out" OFFER),
                     [n = 0](QWidget *w) mutable
                     {
                         key(w, 28, Qt::Key_Return);
                         return ++n == 5;
                     },
                     [](QWidget *w)
                     {
                         key(w, 1, Qt::Key_Escape);
                         return true;
                     }});
    check(!requests().contains("/download/"), "Enter installs nothing");

    /* the second click of a double click does not press Cancel */
    answer("a_linux.tar.gz.hang", "0");
    updates("a double click", {shows("Stable 99.0 is out" OFFER),
                               [](QWidget *w)
                               {
                                   const QPoint place = button(w, "Update Now")->geometry().center();
                                   button(w, "Update Now")->click();
                                   if (auto *next = qobject_cast<QPushButton *>(w->childAt(place)))
                                   {
                                       next->click();
                                   }
                                   check(view(w) == "Stable 99.0 is out | Cancel", "a double click starts the download");
                                   return true;
                               }});
    noAnswer("a_linux.tar.gz.hang");

    /* Cancel, or the close button, at the start, in the middle and while it gets nothing */
    for (const char *at : {"0", "2000000"})
    {
        for (const bool close : {false, true})
        {
            QElapsedTimer clock;
            answer("a_linux.tar.gz.hang", at);
            QList<std::function<bool(QWidget *)>> steps = {
                               shows("Stable 99.0 is out" OFFER),
                               [](QWidget *w)
                               {
                                   noAnswer("sent"); /* the answer of the check */
                                   return press(button(w, "Update Now"), "Update Now");
                               },
                               [&](QWidget *w)
                               {
                                   if (*at == '2' && detail(w) != "Downloading: 2 of 3 MB")
                                   {
                                       return false;
                                   }
                                   check(view(w) == "Stable 99.0 is out | Cancel", "only Cancel while it downloads");
                                   check(detail(w).startsWith("Downloading: "), "the progress");
                                   auto *bar = w->findChild<QProgressBar *>();
                                   check(bar->isVisible() && bar->maximum() == good.size() / 1024, "the progress bar");
                                   check(*at != '2' || (bar->value() > 1400 && bar->value() < 2000), "the bar's place");
                                   check(!button(w, "Check for updates when the launcher starts")->isVisible(), "the bar's place is free");
                                   check(!w->findChild<QComboBox *>()->isEnabled(), "one kind of builds for a download");
                                   clock.start();
                                   close ? (void)w->close() : (void)button(w, "Cancel")->click();
                                   return true;
                               }};
            if (!close)
            {
                steps << [&](QWidget *w)
                {
                    check(view(w) == "Stable 99.0 is out" OFFER, "back after Cancel");
                    return true;
                };
            }
            updates("cancel", steps);
            check(clock.elapsed() < 1000, "the window closes at once");
            check(read(appImage) == "old" && entries() == before, "Cancel writes nothing");
            noAnswer("a_linux.tar.gz.hang");
            for (int i = 0; i < 1000 && read(answers + "/sent").isEmpty(); i++)
            {
                QThread::msleep(10);
            }
            check(!read(answers + "/sent").isEmpty() && read(answers + "/sent").toInt() < good.size(), "Cancel ends the download");
        }
    }

    /* a second try after Cancel, from a nightly back to stable */
    update_build = OWN;
    settings.nightly = 0;
    answer("a_linux.tar.gz.hang", "0");
    const int result = updates("install", {shows("Stable 99.0 is available | Close | Go Back to Stable"), presses("Go Back to Stable"),
                                           presses("Cancel"),
                                           [](QWidget *w)
                                           {
                                               noAnswer("a_linux.tar.gz.hang");
                                               return press(button(w, "Go Back to Stable"), "a second try");
                                           }}, false);
    check(result == UPDATE_INSTALLED, "the update");
    check(read(appImage) == read(program), "the new version");
    for (int i = 0; i < 200 && read(folder.path() + "/started").isEmpty(); i++)
    {
        QThread::msleep(10);
    }
    check(read(folder.path() + "/started") == "new\n", "the new version starts");
    check(read(folder.path() + "/rewraithed.ini") == "settings", "the settings stay");
    check(entries() == QStringList({"disc", "My Rewraithed", "rewraithed.ini", "started"}), "only the new version in the folder");

    /* the system cannot start the new version, but the old one is gone */
    write(program, "no program");
    check(QProcess::execute("bsdtar", {"-C", made.path(), "-czf", made.path() + "/bad", "rewraithedv99.0_linux"}) == 0, "bsdtar");
    answer("latest", release("v99.0", NEW, ours, read(made.path() + "/bad")));
    answer(ours, read(made.path() + "/bad"));
    check(updates("no start", {shows("Stable 99.0 is available | Close | Go Back to Stable"), presses("Go Back to Stable")}, false) == UPDATE_INSTALLED,
          "installed, also without a start");
    check(read(appImage) == "no program", "the version that does not start");
}

/* the window that opens by itself, or not */
static void alert(QApplication &app)
{
    static const struct
    {
        const char *name, *build, *ini, *button;
        bool opens;
    } rows[] = {
        {"on by default", "stable", "", "Update!", true},
        {"a nightly", OWN, "", "Update!", true},
        {"nightlies in a stable build", "stable", "Nightly=Yes\n", "Update!", true},
        {"another skipped version", "stable", "SkippedUpdate=98.0\n", "Update!", true},
        {"a skipped version", "stable", "SkippedUpdate=99.0\n", "Update!", false},
        {"a skipped nightly", OWN, "SkippedUpdate=1111111\n", "Update!", false},
        {"back to stable", OWN, "Nightly=No\n", "Update", false},
        {"off", "stable", "CheckForUpdates=No\n", "Update", false},
        {"an own build", "", "", "Update", false},
        {"no answer", "stable", "", "Update", false},
    };
    for (const auto &row : rows)
    {
        const bool asks = *row.build && strcmp(row.name, "off") != 0;
        clearAnswers();
        if (strcmp(row.name, "no answer") != 0)
        {
            answer("latest", release("v99.0", "main"));
            answer("nightly", release("nightly", NEW));
        }
        write(iniPath(), QByteArray("[Game]\n") + row.ini);
        update_build = row.build;
        play(row.name, [&] { startLauncher(app); },
             {[&]
              {
                  QWidget *main = window("Rewraithed Launcher");
                  return main && (row.opens ? window("Update") != nullptr : button(main, row.button) != nullptr);
              },
              [&, n = 0]() mutable
              {
                  check((window("Update") != nullptr) == row.opens, row.name);
                  check(button(window("Rewraithed Launcher"), row.button) != nullptr, row.name);
                  return ++n == (row.opens ? 1 : 100);
              }});
        check(requests().count('\n') == asks, row.name);
    }

    /* another window is open when the answer comes: only the button tells */
    clearAnswers();
    answer("latest", release("v99.0", "main"));
    answer("latest.hang", "0");
    write(iniPath(), "");
    update_build = "stable";
    QWidget *main = nullptr;
    play("another window", [&] { startLauncher(app); },
         {[&]
          {
              if ((main = window("Rewraithed Launcher")))
              {
                  QTimer::singleShot(0, main, [=] { button(main, "QoLs")->click(); });
              }
              return main != nullptr;
          },
          [] { return window("QoLs") && QFile::remove(answers + "/latest.hang"); },
          [&] { return button(main, "Update!") != nullptr; },
          [&]
          {
              check(!window("Update"), "no alert over another window");
              return press(button(window("QoLs"), "Cancel"), "QoLs Cancel");
          },
          [&, n = 0]() mutable
          {
              check(!window("Update"), "also not after it");
              return ++n == 50;
          },
          [&]
          {
              QTimer::singleShot(0, main, [=] { button(main, "Update!")->click(); });
              return true;
          },
          [] { return window("Update") && view(window("Update")) == "Stable 99.0 is out" OFFER; },
          /* an option of the main window keeps what the update window saved */
          [] { return press(button(window("Update"), "Skip This Update"), "Skip This Update"); },
          [&] { return window("Update") == nullptr && press(option(main, "VSync", "No"), "VSync"); }});
    check(saved("SkippedUpdate=99.0") && saved("VSync=No"), "the main window keeps the skipped version");

    /* the check at start answers after the player chose the other kind of builds */
    clearAnswers();
    answer("nightly", release("nightly", NEW));
    answer("nightly.hang", "0");
    answer("latest", release("v0.1", "main"));
    write(iniPath(), "[Game]\nNightly=Yes\n");
    play("a late check at start", [&] { startLauncher(app); },
         {[&]
          {
              if ((main = window("Rewraithed Launcher")))
              {
                  QTimer::singleShot(0, main, [=] { button(main, "Update")->click(); });
              }
              return main != nullptr;
          },
          []
          {
              QWidget *w = window("Update");
              if (w)
              {
                  choose(w, 0);
              }
              return w != nullptr;
          },
          [] { return view(window("Update")) == "You have the latest stable version | Close"; },
          [] { return press(button(window("Update"), "Close"), "Close") && noAnswer("nightly.hang"); },
          [&, n = 0]() mutable
          {
              check(!window("Update") && button(main, "Update"), "no alert for the other kind");
              return ++n == 100;
          }});
}

/* Play with -uncut in a game folder of its own, where a small script stands in for the game */
struct UncutGame
{
    QTemporaryDir folder;
    QFile program{QCoreApplication::applicationDirPath() + "/rewraithed"};

    UncutGame()
    {
        qputenv("APPIMAGE", QFile::encodeName(path("x")));
        write(program.fileName(), "#!/bin/sh\n: > started\n");
        program.setPermissions(QFile::Permissions(0x7755));
        for (const char *name : {"proto", "lost", "old", "none"})
        {
            QDir(folder.path()).mkdir(name);
        }
        retailDisc("disc");
        writeIni();
    }
    ~UncutGame() { program.remove(); }

    QString path(const QString &name) const { return folder.path() + "/" + name; }
    void writeIni() const
    {
        write(path("rewraithed.ini"), "[Game]\nGameVersion=Retail\nParameters=-uncut\n[Folders]\nProto=" + QFile::encodeName(path("old")) + "\n");
    }
    void retailDisc(const QString &name) const
    {
        QDir(folder.path()).mkpath(name);
        disc_retail();
        disc_write(QFile::encodeName(path(name + "/game.bin")), WHOLE_SECTOR, IMAGE_SECTORS);
    }
    /* the prototypes' discs in that folder, but not the one that is missing */
    void discs(const QString &name, int missing = -1) const
    {
        for (int disc = 0; disc < PROTO_DISC_COUNT; disc++)
        {
            const QString image = path(name + "/" + QString::number(disc) + ".img");
            QDir().mkpath(QFileInfo(image).path());
            disc_prototype(disc);
            disc_write(QFile::encodeName(image), SECTOR, IMAGE_SECTORS);
            if (disc == missing)
            {
                QFile::remove(image);
            }
        }
    }
    void lostLevels(int version) const { write(path("lost/index.txt"), "version " + QByteArray::number(version) + "\n"); }
    QString chosen(const QByteArray &key) const
    {
        for (const QByteArray &line : read(path("rewraithed.ini")).split('\n'))
        {
            if (line.startsWith(key + "="))
            {
                return QFile::decodeName(line.mid(key.size() + 1)).replace('\\', '/');
            }
        }
        return QString();
    }
    bool started()
    {
        for (int i = 0; i < 100 && !QFile::exists(path("started")); i++)
        {
            QThread::msleep(10);
        }
        return QFile::remove(path("started"));
    }
};

/* a message with this text, and the player's answer */
static std::function<bool()> message(const char *title, const QString &text, const char *answer)
{
    return [=]
    {
        auto *box = qobject_cast<QMessageBox *>(window(title));
        if (!box)
        {
            return false;
        }
        check(box->text() == text, qPrintable("the message: " + box->text() + "\nis not: " + text));
        return press(box->button(*answer == 'Y' ? QMessageBox::Yes : QMessageBox::No), answer);
    };
}

/* the folder picker: a folder, or "" for Cancel */
static std::function<bool()> picks(const char *title, const QString &folder)
{
    return [=]
    {
        auto *dialog = qobject_cast<QFileDialog *>(window(title));
        if (!dialog)
        {
            return false;
        }
        dialog->setDirectory(folder);
        folder.isEmpty() ? dialog->reject() : static_cast<QDialog *>(dialog)->accept();
        return true;
    };
}

/* what -uncut needs: the message names what is missing, until the folder that the player picks has it */
static void uncut(QApplication &app)
{
    static const char *const names[] = {"February 4, 1999", "February 16, 1999", "April 14, 1999", "May 12, 1999"};
    static_assert(std::size(names) == PROTO_DISC_COUNT);
    static const char *const lostLevels = "-uncut needs the Lost Levels (the Undercity and other cut areas). They aren't loaded, or were "
        "loaded with an older version of Rewraithed.\n\nLoad the Lost Levels now, then play? This takes a minute or two.";
    int version = 1;

    const auto needs = [](const QList<int> &discs, const QString &question, bool lost = true)
    {
        QString text = "-uncut needs these, which weren't found:\n";
        for (int disc : discs)
        {
            text += QString::fromUtf8("\u2022 the ") + names[disc] + " prototype\n";
        }
        return text + (lost ? QString::fromUtf8("\u2022 the Lost Levels, from Soul Reaver 1 & 2 Remastered (the next step)\n") : QString()) +
               "\nEach prototype is your own disc image (its .cue and .bin, or a .bin or .img alone), in a folder with any name. "
               "Load Earlier Areas can also unpack it from its archive (.7z or .zip).\n\n" + question;
    };
    const auto first = [](const QString &folder)
    { return "It was looked for in:\n" + folder + "\n\nDo you want to find the folder that has it?"; };
    const auto again = [](const QString &folder)
    { return "It isn't in that folder either:\n" + folder + "\n\nDo you want to choose another folder?"; };
    const auto run = [&](const char *name, Steps steps)
    {
        steps.prepend([]
                      {
                          QWidget *main = window("Rewraithed Launcher");
                          if (main)
                          {
                              QTimer::singleShot(0, main, [=] { button(main, "Play")->click(); });
                          }
                          return main != nullptr;
                      });
        play(name, [&] { startLauncher(app); }, steps);
    };
    const auto lost = message("Lost Levels", lostLevels, "No");
    /* the folder old has no discs: the player picks another one, and then the rest */
    const auto pickFirst = [&](const UncutGame &game, const char *folder, const Steps &rest)
    {
        return Steps{message("-uncut", needs({0, 1, 2, 3}, first(game.path("old"))), "Yes"),
                     picks("-uncut", *folder ? game.path(folder) : QString())} + rest;
    };

    {
        UncutGame game;
        const QString old = game.path("old");

        run("nothing there", {message("-uncut", needs({0, 1, 2, 3}, first(old)), "No")});
        check(game.chosen("Proto") == old, "No keeps the folder");
        run("cancel", pickFirst(game, "", {}));
        check(game.chosen("Proto") == old, "Cancel keeps the folder");

        /* a folder with three of the four, and then the right one */
        game.discs("three", PROTO_DISC_APRIL);
        game.discs("any name");
        run("another folder", pickFirst(game, "three",
                                        {message("-uncut", needs({2}, again(game.path("three"))), "Yes"), picks("-uncut", game.path("none")),
                                         message("-uncut", needs({0, 1, 2, 3}, again(game.path("none"))), "Yes"), picks("-uncut", game.path("any name")), lost}));
        check(game.chosen("Proto") == game.path("any name"), "the picked folder is saved");

        game.writeIni();
        run("no after a wrong folder", pickFirst(game, "three", {message("-uncut", needs({2}, again(game.path("three"))), "No")}));
        check(game.chosen("Proto") == old, "No keeps the folder, also after a wrong one");
        run("cancel after a wrong folder", pickFirst(game, "three", {message("-uncut", needs({2}, again(game.path("three"))), "Yes"), picks("-uncut", "")}));
        check(game.chosen("Proto") == old, "Cancel keeps the folder, also after a wrong one");

        /* a game folder, which has them in its proto folder */
        game.discs("other game/proto");
        run("a game folder", pickFirst(game, "other game", {lost}));
        check(game.chosen("Proto") == game.path("other game/proto"), "the proto folder inside is saved");
        game.writeIni();
        game.discs("third game/proto/mine", PROTO_DISC_MAY);
        run("a game folder without May", pickFirst(game, "third game", {message("-uncut", needs({3}, again(game.path("third game"))), "No")}));

        /* a folder of the player's own that also has an empty proto folder */
        QDir(game.path("any name")).mkdir("proto");
        run("not the folder inside", pickFirst(game, "any name", {lost}));
        check(game.chosen("Proto") == game.path("any name"), "the folder itself is saved");
        check(!game.started(), "no game without the files");
    }

    UncutGame game;
    for (int disc = 0; disc < PROTO_DISC_COUNT; disc++)
    {
        game.discs("proto", disc);
        run(names[disc], {message("-uncut", needs({disc}, first(game.path("old"))), "No")});
    }
    game.discs("proto");
    run("only the Lost Levels missing", {lost});
    game.lostLevels(version);
    run("old Lost Levels", {lost});
    check(!game.started(), "no game without the Lost Levels");

    while (!lost_levels_ready() && version < 1000)
    {
        game.lostLevels(++version);
    }
    run("all there", {});
    check(game.started(), "the game starts");

    /* the game's own disc is found in the same way */
    const QString image = "The disc image of Soul Reaver (the US release: its .cue and .bin, or its .bin or .img alone) wasn't found.\n\n";
    game.retailDisc("other game/disc");
    QFile::remove(game.path("disc/game.bin"));
    disc_set_date(1999, 7, 14);
    disc_write(QFile::encodeName(game.path("none/july.bin")), WHOLE_SECTOR, IMAGE_SECTORS);
    const QString july = "The game needs the disc image of the US release of Soul Reaver. This one is not it:\n" + game.path("none/july.bin") +
                         "\n\nIt is the July 14, 1999 prototype, which is another Game Version in the launcher.\n\n";
    run("the disc of a game folder", {message("Game Version", image + first(game.path("disc")), "Yes"), picks("Game Version", game.path("none")),
                                      message("Game Version", july + again(game.path("none")), "Yes"), picks("Game Version", game.path("other game"))});
    check(game.chosen("Disc") == game.path("other game/disc"), "the disc folder inside is saved");
    check(game.started(), "the game starts with that disc");
}

/* the World Map in the Mods window needs the player's Remaster */
static void worldMap(QApplication &app)
{
    static const char *const files[] = {"TEXTURES.BIG", "AREA", "PIX/MAP_EMPTY_HD.DDS"};
    static const QString missing = "The World Map takes its pictures from Soul Reaver 1 & 2 Remastered, which wasn't found in Steam's libraries.";
    UncutGame game;
    const QByteArray home = qgetenv("HOME");
    const auto install = [&](const QString &name)
    {
        for (const char *file : files)
        {
            QDir().mkpath(QFileInfo(game.path(name + "/1/" + file)).path());
            write(game.path(name + "/1/" + file), "x");
        }
    };
    const auto row = []
    {
        QWidget *w = window("Mods");
        return w ? w->findChild<QTreeWidget *>()->topLevelItem(0) : nullptr;
    };
    const auto run = [&](const char *name, bool on, const Steps &answers, bool stays)
    {
        Steps steps{[]
                    {
                        QWidget *main = window("Rewraithed Launcher");
                        if (main)
                        {
                            QTimer::singleShot(0, main, [=] { button(main, "Mods")->click(); });
                        }
                        return main != nullptr;
                    },
                    [=]
                    {
                        if (!row())
                        {
                            return false;
                        }
                        check(row()->text(0) == "World Map" && row()->text(1) == "Built in", "the mod's row");
                        check((row()->checkState(0) == Qt::Checked) == on, "on or off as saved");
                        QTimer::singleShot(0, window("Mods"), [=] { row()->setCheckState(0, on ? Qt::Unchecked : Qt::Checked); });
                        return true;
                    }};
        steps += answers;
        steps << [=] { return row() && (row()->checkState(0) == Qt::Checked) == stays; }
              << [] { return press(button(window("Mods"), "OK"), "Mods OK"); };
        play(name, [&] { startLauncher(app); }, steps);
        check(game.chosen("WorldMap") == (stays ? "Yes" : "No"), name);
    };
    const auto question = [&](const char *answer)
    {
        return message("World Map", missing + "\n\nIt was looked for in:\n" + game.path("remaster") + "\n\nDo you want to find the folder that has it?", answer);
    };

    qputenv("HOME", QFile::encodeName(game.path("home")));
    install("my copy");
    run("no Remaster", false, {question("No")}, false);
    run("the player's folder", false, {question("Yes"), picks("World Map", game.path("my copy"))}, true);
    check(game.chosen("Remaster") == game.path("my copy"), "the folder of the Remaster is saved");
    run("off again", true, {}, false);

    game.writeIni();
    install("home/.local/share/Steam/steamapps/common/Soul Reaver I-II");
    run("Steam has it", false, {}, true);
    check(game.chosen("Remaster").isEmpty(), "Steam's folder is not saved");
    qputenv("HOME", home);
}

/* a redirect: only for a download, and only to HTTPS */
static void redirects()
{
    static const struct
    {
        const char *name;
        const wchar_t *verb;
        const char *to;
        DWORD status;
        bool gets;
    } rows[] = {
        {"GET to HTTPS", L"GET", "https://other.example/b", 200, true},
        {"GET to HTTP", L"GET", "http://other.example/b", 0, false},
        {"POST", L"POST", "https://other.example/b", 302, false},
    };
    for (const auto &row : rows)
    {
        clearAnswers();
        answer("a.redirect", row.to);
        answer("b", "b");
        HINTERNET session = WinHttpOpen(L"test", 0, nullptr, nullptr, 0);
        HINTERNET connect = WinHttpConnect(session, L"first.example", 443, 0);
        HINTERNET request = WinHttpOpenRequest(connect, row.verb, L"/a", nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE);
        DWORD status = 0, size = sizeof(status);
        char password[] = "password";
        WinHttpSendRequest(request, nullptr, 0, password, 8, 8, 0);
        const bool got = WinHttpReceiveResponse(request, nullptr);
        WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE, nullptr, &status, &size, nullptr);
        check(got == (row.status != 0) && status == row.status, row.name);
        check(requests().contains("other.example") == row.gets, row.name);
        WinHttpCloseHandle(request);
        WinHttpCloseHandle(connect);
        WinHttpCloseHandle(session);
    }
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QTemporaryDir folder;
    answers = folder.path();
    qputenv("CURL_ANSWERS", QFile::encodeName(answers));
    QDesktopServices::setUrlHandler("https", &browser, "open");
    WNDCLASSW wc = {};
    wc.lpfnWndProc = DefWindowProcW;
    wc.lpszClassName = L"Owner";
    RegisterClassW(&wc);
    owner = CreateWindowExW(0, L"Owner", L"", 0, 0, 0, 100, 100, nullptr, nullptr, nullptr, nullptr);

    findGame();
    redirects();
    const QByteArray image = QFile::encodeName(QCoreApplication::applicationDirPath() + "/x");
    qputenv("APPDIR", QFile::encodeName(QCoreApplication::applicationDirPath()));
    qputenv("APPIMAGE", image);
    states();
    picker();
    choices();
    installUpdate();
    qputenv("APPIMAGE", image);
    alert(app);

    clearAnswers();
    update_build = "";
    uncut(app);
    worldMap(app);
    qputenv("APPIMAGE", image);
    QFile file(iniPath());
    if (!file.open(QIODevice::WriteOnly))
    {
        return 2;
    }
    file.write("[Display]\nVSync=Yes\nFireReaverLight=Yes\n[Game]\nGameVersion=July14\nParameters=-uncut\n");
    file.close();

    QTimer::singleShot(20, &app, drive);
    startLauncher(app);
    check(step == 3, "closed by the test");
    file.remove();
    return failures != 0;
}

#include "launcher.moc"
