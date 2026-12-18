#include "MainWindow.h"
#include "ui_MainWindow.h"

#include "areas.h"
#include "control_labels.h"
#include "options.h"

#include <SDL.h>
#include "scancodes_linux.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QList>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStatusBar>

#include <cstddef>
#include <cstring>
#include <functional>
#include <iterator>
#include <set>
#include <utility>

extern "C" int port_find_disc_in(const char *directory, char *out, std::size_t size);

MainWindow::MainWindow(QString executableDirectory, QString settingsPath, QWidget *parent)
    : QMainWindow(parent),
      ui(new Ui::MainWindow),
      executableDirectory(std::move(executableDirectory)),
      settingsPath(std::move(settingsPath))
{
    initializeControls();
    if (loadSettings())
    {
        // Autosave must never run while populating the window.
        connectControls();
    }
}

void MainWindow::initializeControls()
{
    ui->setupUi(this);
    setWindowIcon(QIcon(QStringLiteral(":/rewraithed-launcher.ico")));
    ui->renderer->setEnabled(false);
    populateAreas();
    ui->version->setText(tr("Version %1").arg(REWRAITHED_VERSION));
    const char *names[] = {"Windowed", "Fullscreen", "Borderless"};
    for (int id : display_order)
    {
        ui->display->addItem(names[id], id);
    }
    for (int count : port_samples)
    {
        ui->antialiasing->addItem(count ? QString::number(count) + "x" : tr("Off"), count);
    }
    for (int rate : port_rates)
    {
        ui->fpsLimit->addItem(QString::number(rate), rate);
    }
    const bool videoInitialized = SDL_InitSubSystem(SDL_INIT_VIDEO) == 0;
    const int modeCount = videoInitialized ? SDL_GetNumDisplayModes(0) : 0;
    for (auto size : resolutions)
    {
        std::set<int, std::greater<int>> rates;
        for (int i = 0; i < modeCount; i++)
        {
            SDL_DisplayMode mode{};
            if (SDL_GetDisplayMode(0, i, &mode) == 0 && mode.w == size.w && mode.h == size.h && mode.refresh_rate > 1)
            {
                rates.insert(mode.refresh_rate);
            }
        }
        QString base = QString::number(size.w) + "x" + QString::number(size.h);
        if (rates.empty())
        {
            ui->resolution->addItem(base);
        }
        for (int rate : rates)
        {
            ui->resolution->addItem(base + "@" + QString::number(rate));
        }
    }
    if (videoInitialized)
    {
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
    }
#ifdef NDEBUG
    ui->debugMenu->setEnabled(false);
    ui->debugMenu->setToolTip(tr("Only available in Debug builds."));
#endif
}

void MainWindow::populateAreas()
{
    for (const auto &area : launcher_areas)
    {
        ui->area->addItem(QString::fromUtf8(area.label), QString::fromLatin1(area.unit));
    }
}

std::array<MainWindow::BooleanBinding, 9> MainWindow::booleanBindings() const
{
    return {{{ui->vsync, &PortSettings::vsync},
             {ui->pillarbox, &PortSettings::pillarbox},
             {ui->noLetterbox, &PortSettings::noLetterbox},
             {ui->focusWindow, &PortSettings::focusWindow},
             {ui->pgxp, &PortSettings::pgxp},
             {ui->logging, &PortSettings::logging},
             {ui->debugMenu, &PortSettings::debugMenu},
             {ui->discordPresence, &PortSettings::discordPresence},
             {ui->joystick, &PortSettings::joystick}}};
}

void MainWindow::connectControls()
{
    const auto combos = {
        ui->gameVersion, ui->area,        ui->skipIntros,     ui->display,
        ui->resolution,  ui->scaleLinear, ui->filtering,      ui->antialiasing,
        ui->fpsLimit,    ui->dithering,   ui->blendDistances, ui->gameMovies,
    };
    for (auto *combo : combos)
    {
        connect(combo, qOverload<int>(&QComboBox::currentIndexChanged), this, &MainWindow::saveSettings);
    }
    connect(ui->resolution->lineEdit(), &QLineEdit::editingFinished, this, &MainWindow::saveSettings);
    connect(ui->parameters, &QLineEdit::editingFinished, this, &MainWindow::saveSettings);
    for (const auto &binding : booleanBindings())
    {
        connect(binding.control, &QCheckBox::toggled, this, &MainWindow::saveSettings);
    }
    connect(ui->keyboard, &QPushButton::clicked, this, [this] { editOptions(0); });
    connect(ui->controller, &QPushButton::clicked, this, [this] { editOptions(1); });
    connect(ui->qols, &QPushButton::clicked, this, [this] { editOptions(2); });
    connect(ui->mods, &QPushButton::clicked, this, &MainWindow::editMods);
    connect(ui->earlier, &QPushButton::clicked, this, [this] { importAreas(false); });
    connect(ui->lost, &QPushButton::clicked, this, [this] { importAreas(true); });
    connect(ui->login, &QPushButton::clicked, this, &MainWindow::account);
    for (auto *box : {ui->dcModels, ui->protoAssets, ui->achievements})
    {
        connect(box, &QCheckBox::toggled, this, &MainWindow::saveSettings);
    }
    connect(ui->playButton, &QPushButton::clicked, this, &MainWindow::play);
}

MainWindow::~MainWindow()
{
    delete ui;
}

bool MainWindow::loadSettings()
{
    port_settings_defaults(&settings);
    if (QFileInfo::exists(settingsPath) && !port_settings_load(&settings, settingsPath.toLocal8Bit().constData()))
    {
        ui->centralwidget->setEnabled(false);
        statusBar()->showMessage(tr("Could not read settings. Editing is disabled to protect your file."));
        return false;
    }

    ui->gameVersion->setCurrentIndex(settings.gameVersion);
    int areaIndex = ui->area->findData(QString::fromLocal8Bit(settings.area));
    if (settings.earlierAreas[0])
    {
        ui->area->addItem(QString("%1 / %2").arg(settings.earlierAreas, settings.area),
                          QString::fromUtf8(settings.area));
        areaIndex = ui->area->count() - 1;
        ui->area->setItemData(areaIndex, QByteArray(settings.earlierAreas), Qt::UserRole + 1);
    }
    else if (areaIndex < 0 && settings.area[0])
    {
        ui->area->addItem(tr("Unavailable area: %1").arg(QString::fromLocal8Bit(settings.area)),
                          QString::fromLocal8Bit(settings.area));
        areaIndex = ui->area->count() - 1;
    }
    ui->area->setCurrentIndex(areaIndex < 0 ? 0 : areaIndex);
    ui->skipIntros->setCurrentIndex(settings.skipIntros);
    ui->display->setCurrentIndex(ui->display->findData(settings.display));
    ui->gameMovies->setCurrentIndex(MOVIES_DC - settings.gameMovies);
    ui->dcModels->setChecked(settings.dcModels);
    ui->protoAssets->setChecked(settings.protoAssets);
    ui->scaleLinear->setCurrentIndex(settings.scaleLinear);
    ui->filtering->setCurrentIndex(settings.filtering);
    ui->blendDistances->setCurrentIndex(settings.blendDistances);
    ui->dithering->setCurrentIndex(settings.dithering);
    for (auto [combo, value] :
         {std::make_pair(ui->antialiasing, settings.antialiasing), std::make_pair(ui->fpsLimit, settings.fpsLimit)})
    {
        int index = combo->findData(value);
        if (index < 0)
        {
            index = combo->count();
            combo->addItem(QString::number(value), value);
        }
        combo->setCurrentIndex(index);
    }
    QString resolution = QStringLiteral("%1x%2").arg(settings.width).arg(settings.height);
    if (settings.refresh > 0)
    {
        resolution += QStringLiteral("@%1").arg(settings.refresh);
    }
    ui->resolution->setCurrentText(resolution);
    for (const auto &binding : booleanBindings())
    {
        binding.control->setChecked(settings.*binding.field != 0);
    }
    ui->achievements->setChecked(settings.achievements);
    ui->parameters->setText(QString::fromLocal8Bit(settings.parameters));
    return true;
}

bool MainWindow::saveSettings()
{
    if (!validateContent())
    {
        return false;
    }
    settings.achievements = ui->achievements->isChecked();
    qstrncpy(settings.earlierAreas, ui->area->currentData(Qt::UserRole + 1).toByteArray().constData(),
             sizeof(settings.earlierAreas));
    settings.gameVersion = ui->gameVersion->currentIndex();
    settings.skipIntros = ui->skipIntros->currentIndex();
    settings.display = ui->display->currentData().toInt();
    settings.scaleLinear = ui->scaleLinear->currentIndex();
    settings.filtering = ui->filtering->currentIndex();
    settings.blendDistances = ui->blendDistances->currentIndex();
    settings.dithering = ui->dithering->currentIndex();
    settings.antialiasing = ui->antialiasing->currentData().toInt();
    settings.fpsLimit = ui->fpsLimit->currentData().toInt();
    if (!port_settings_resolution(&settings, ui->resolution->currentText().toLatin1().constData()))
    {
        statusBar()->showMessage(tr("Enter a resolution such as 1280x960 or 1920x1080@60."), 5000);
        return false;
    }
    QByteArray area = ui->area->currentData().toString().toLocal8Bit();
    qstrncpy(settings.area, area.constData(), sizeof(settings.area));
    for (const auto &binding : booleanBindings())
    {
        settings.*binding.field = binding.control->isChecked();
    }
    QByteArray parameters = ui->parameters->text().toLocal8Bit();
    if (parameters.size() >= qsizetype(sizeof(settings.parameters)))
    {
        statusBar()->showMessage(tr("Parameters exceed the 255-byte limit."), 5000);
        return false;
    }
    qstrncpy(settings.parameters, parameters.constData(), sizeof(settings.parameters));
    if (!port_settings_save(&settings, settingsPath.toLocal8Bit().constData()))
    {
        statusBar()->showMessage(tr("Could not save settings"), 5000);
        return false;
    }
    return true;
}

void MainWindow::play()
{
    if (!saveSettings())
    {
        return;
    }
    if (port_experimental(&settings) &&
        QMessageBox::warning(
            this, tr("Experimental Features"),
            tr("%1 is experimental and may cause visual artifacts or change gameplay. Continue?")
                .arg(settings.pgxp ? (settings.dcModels ? tr("PGXP with DC models") : tr("PGXP")) : tr("DC models")),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
    {
        return;
    }
    const bool achievementsExcluded = settings.gameVersion == GAME_JULY14 || settings.earlierAreas[0] || settings.area[0] ||
                                      !ui->parameters->text().trimmed().isEmpty() || port_debug_active(&settings);
    if (settings.achievements && settings.raToken[0] && achievementsExcluded &&
        QMessageBox::warning(this, tr("RetroAchievements"),
                             tr("Achievements will stay off this session because of the game version, area, parameters "
                                "or debug menu. Play anyway?"),
                             QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
    {
        return;
    }
    const QString name =
        settings.gameVersion == GAME_JULY14 ? QStringLiteral("rewraithed-jly14") : QStringLiteral("rewraithed");
    const QString program = executableDirectory + QLatin1Char('/') + name;
    const QString discDirectory = executableDirectory + (settings.gameVersion == GAME_JULY14 ? "/proto/1999-07-14" : "/disc");
    char image[1024];
    if (QFileInfo(program).isExecutable() && !ui->parameters->text().contains("-cd", Qt::CaseInsensitive) &&
        !port_find_disc_in(discDirectory.toLocal8Bit().constData(), image, sizeof(image)))
    {
        QMessageBox::critical(this, tr("Missing disc"), tr("Place your disc image and cue sheet in %1.").arg(discDirectory));
        return;
    }
    if (!QProcess::startDetached(program, {}, executableDirectory))
    {
        QMessageBox::critical(this, tr("Unable to launch"), tr("Could not start %1").arg(program));
    }
    else
    {
        close();
    }
}

namespace
{
class KeyButton final : public QPushButton
{
  public:
    std::function<void(const char *)> assign;
    QString previous;
    KeyButton()
    {
        setCheckable(true);
        setAutoDefault(false);
        connect(this, &QPushButton::toggled, this,
                [this](bool capture)
                {
                    if (capture)
                    {
                        setFocus();
                        previous = text();
                        setText(tr("Press a key…"));
                    }
                    else if (text() == tr("Press a key…"))
                    {
                        setText(previous);
                    }
                });
    }
    bool event(QEvent *event) override
    {
        if (isChecked() && event->type() == QEvent::KeyPress)
        {
            auto *key = static_cast<QKeyEvent *>(event);
            unsigned scan = key->nativeScanCode() - 8;
            SDL_Scancode code =
                scan < std::size(linux_scancode_table) ? linux_scancode_table[scan] : SDL_SCANCODE_UNKNOWN;
            if (key->key() == Qt::Key_Backspace)
            {
                assign("");
            }
            else if (code != SDL_SCANCODE_UNKNOWN && code != SDL_SCANCODE_F12 && *SDL_GetScancodeName(code))
            {
                assign(SDL_GetScancodeName(code));
            }
            setChecked(false);
            return true;
        }
        return QPushButton::event(event);
    }
    void focusOutEvent(QFocusEvent *event) override
    {
        setChecked(false);
        QPushButton::focusOutEvent(event);
    }
};
} // namespace

void MainWindow::editOptions(int page)
{
    QDialog dialog(this);
    dialog.setWindowTitle(page == 0 ? ui->keyboard->text() : page == 1 ? ui->controller->text() : ui->qols->text());
    auto *form = new QFormLayout(&dialog);
    PortSettings draft = settings;
    auto option = [&](QString label, int &value)
    {
        auto *box = new QCheckBox(label);
        form->addRow(box);
        box->setChecked(value);
        connect(box, &QCheckBox::toggled, &dialog, [&value](bool enabled) { value = enabled; });
        return box;
    };
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    if (page == 2)
    {
        option(tr("Add health and energy rechargers in Underworld"), draft.underChargers);
        option(tr("Disable respawning enemies in block puzzles"), draft.noPuzzleRespawn);
    }
    else
    {
        bool pad = page == 1;
        auto *enabled =
            pad ? option(tr("Enable Joystick"), draft.joystick) : option(tr("Invert Aim Controls"), draft.invertAim);
        if (!pad)
        {
            form->addRow(new QLabel(tr("Select a key and press its replacement. Backspace clears it.")));
        }
        QList<KeyButton *> keys;
        QList<QComboBox *> choices;
        auto slotName = [&draft](int i) { return port_key_slot(&draft, i); };
        for (int i = 0; i < (pad ? int(BIND_COUNT) : int(MOUSE_COUNT)); ++i)
        {
            auto *combo = new QComboBox;
            choices.append(combo);
            if (pad)
            {
                combo->setEnabled(enabled->isChecked());
                connect(enabled, &QCheckBox::toggled, combo, &QWidget::setEnabled);
            }
            for (int j = 0; j < (pad ? JOY_BUTTON_COUNT : MOUSE_BUTTON_COUNT); ++j)
            {
                combo->addItem(QString::fromWCharArray(pad ? button_labels[j] : mouse_button_labels[j]),
                               pad ? QString(port_joy_button_names[j]) : QString(port_mouse_button_names[j]));
            }
            form->addRow(pad ? QString::fromWCharArray(action_labels[i]) : QString(port_mouse_action_names[i]), combo);
        }
        if (!pad)
        {
            for (int i = 0; i < BIND_COUNT; ++i)
            {
                auto *row = new QHBoxLayout;
                for (int j : {i, i + BIND_COUNT})
                {
                    auto *key = new KeyButton;
                    key->setObjectName(QString("key%1").arg(j));
                    row->addWidget(key);
                    if (keys.isEmpty())
                    {
                        keys.resize(2 * BIND_COUNT);
                    }
                    keys[j] = key;
                }
                form->addRow(QString::fromWCharArray(action_labels[i]), row);
            }
        }
        auto refresh = [=, &draft]
        {
            enabled->setChecked(pad ? draft.joystick : draft.invertAim);
            for (int i = 0; i < keys.size(); ++i)
            {
                keys[i]->setText(*slotName(i) ? QString::fromUtf8(slotName(i)) : tr("None"));
            }
            for (int i = 0; i < choices.size(); ++i)
            {
                const QSignalBlocker blockChoice(choices[i]);
                choices[i]->setCurrentIndex(pad ? choices[i]->findData(QString(draft.joy[i])) : draft.mouse[i]);
            }
        };
        refresh();
        for (int i = 0; i < keys.size(); ++i)
        {
            keys[i]->assign = [=, &draft](const char *value)
            {
                port_assign_key(&draft, i, value);
                refresh();
            };
        }
        for (int i = 0; i < choices.size(); ++i)
        {
            connect(choices[i], &QComboBox::currentIndexChanged, &dialog,
                    [=, &draft](int value)
                    {
                        port_assign_button(&draft, pad, i, value);
                        refresh();
                    });
        }
        connect(buttons->addButton(tr("Defaults"), QDialogButtonBox::ResetRole), &QPushButton::clicked, &dialog,
                [=, &draft]
                {
                    port_settings_defaults(&draft);
                    refresh();
                });
    }
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted)
    {
        return;
    }
    if (page == 0)
    {
        std::memcpy(settings.keys, draft.keys, sizeof(settings.keys));
        std::memcpy(settings.keys2, draft.keys2, sizeof(settings.keys2));
        std::memcpy(settings.mouse, draft.mouse, sizeof(settings.mouse));
        settings.invertAim = draft.invertAim;
    }
    else if (page == 1)
    {
        std::memcpy(settings.joy, draft.joy, sizeof(settings.joy));
        const QSignalBlocker blockJoystick(ui->joystick);
        ui->joystick->setChecked(draft.joystick);
    }
    else
    {
        settings.underChargers = draft.underChargers;
        settings.noPuzzleRespawn = draft.noPuzzleRespawn;
    }
    saveSettings();
}
