#ifndef FASTECU_ROM_FEATURES_DIALOG_H
#define FASTECU_ROM_FEATURES_DIALOG_H

#include "file_actions.h"
#include "rom_features_core.h"

#include <QByteArray>
#include <QDialog>
#include <QLabel>
#include <QTabWidget>
#include <QVBoxLayout>
#include <QWidget>
#include <functional>

class RomFeaturesDialog : public QDialog
{
    Q_OBJECT

public:
    using ApplyCallback = std::function<void(const QByteArray &)>;
    using OpenTableCallback = std::function<void(int)>;

    RomFeaturesDialog(FileActions::EcuCalDefStructure *cal,
                      ApplyCallback applyBytes,
                      OpenTableCallback openTable,
                      QWidget *parent = nullptr);

private:
    void rebuildUi();
    void rebuildMapSwitchingTab(QWidget *tab, const rom_features::RomFeatureStatus &st, const std::vector<std::uint8_t> &rom);
    void rebuildRollingLaunchTab(QWidget *tab, const rom_features::RomFeatureStatus &st, const std::vector<std::uint8_t> &rom);
    void rebuildLaunchControlTab(QWidget *tab, const rom_features::RomFeatureStatus &st, const std::vector<std::uint8_t> &rom);
    void rebuildDamLightTab(QWidget *tab, const rom_features::RomFeatureStatus &st, const std::vector<std::uint8_t> &rom);

    bool runAction(const std::function<std::vector<std::uint8_t>()> &action);
    bool confirmTurnOff(const QString &title, const QString &message);

    FileActions::EcuCalDefStructure *cal_ = nullptr;
    ApplyCallback applyBytes_;
    OpenTableCallback openTable_;

    QLabel *headerLabel_ = nullptr;
    QLabel *statusLabel_ = nullptr;
    QTabWidget *tabs_ = nullptr;
    QWidget *mapTab_ = nullptr;
    QWidget *rollingTab_ = nullptr;
    QWidget *launchTab_ = nullptr;
    QWidget *damTab_ = nullptr;
};

#endif // FASTECU_ROM_FEATURES_DIALOG_H
