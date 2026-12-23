/* Drives the launcher's windows as a player would and reads back rewraithed.ini. */
#include "launcher_qt.h"

#include <QtWidgets>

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
        press(button(main, "QoLs"), "QoLs button"); /* returns once that window closes */
        check(saved("FireReaverLight=No"), "FireReaverLight=No saved");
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
        press(button(qols, "OK"), "QoLs OK");
    }
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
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
