#ifndef REWRAITHED_MAIN_WINDOW_H
#define REWRAITHED_MAIN_WINDOW_H

#include <QMainWindow>
#include <QString>

#include <array>

extern "C"
{
#include "settings.h"
}

class QCheckBox;

namespace Ui
{
class MainWindow;
}

class MainWindow final : public QMainWindow
{
    Q_OBJECT
  public:
    explicit MainWindow(QString executableDirectory, QString settingsPath, QWidget *parent = nullptr);
    ~MainWindow() override;

  private slots:
    bool saveSettings();
    void play();

  private:
    struct BooleanBinding
    {
        QCheckBox *control;
        int PortSettings::*field;
    };

    void initializeControls();
    bool loadSettings();
    void populateAreas();
    void connectControls();
    void editOptions(int page);
    void editMods();
    void importAreas(bool lost);
    void account();
    bool validateContent();
    std::array<BooleanBinding, 9> booleanBindings() const;

    Ui::MainWindow *ui;
    QString executableDirectory;
    QString settingsPath;
    PortSettings settings{};
};

#endif
