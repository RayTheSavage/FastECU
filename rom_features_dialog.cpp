#include "rom_features_dialog.h"
#include "rom_features_integration.h"
#include "window_fit.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFont>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QList>
#include <QMessageBox>
#include <QPair>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QStringList>
#include <cmath>
#include <stdexcept>

namespace {

void clearLayout(QLayout *layout) {
    if (!layout) return;
    while (QLayoutItem *item = layout->takeAt(0)) {
        if (QWidget *w = item->widget()) {
            w->deleteLater();
        } else if (QLayout *child = item->layout()) {
            clearLayout(child);
        }
        delete item;
    }
}

QLabel *makeWrappedLabel(const QString &text, QWidget *parent = nullptr, bool bold = false) {
    auto *label = new QLabel(text, parent);
    label->setWordWrap(true);
    if (bold) {
        QFont f = label->font();
        f.setBold(true);
        label->setFont(f);
    }
    return label;
}

QFrame *makeWarningBox(const QString &text, QWidget *parent = nullptr) {
    auto *box = new QFrame(parent);
    box->setFrameShape(QFrame::StyledPanel);
    box->setStyleSheet(QStringLiteral(
        "QFrame { background-color: rgba(217, 119, 6, 36); border: 1px solid rgba(217, 119, 6, 130); border-radius: 5px; }"
        "QLabel { background: transparent; border: none; }"));
    auto *lay = new QVBoxLayout(box);
    lay->setContentsMargins(10, 8, 10, 8);
    lay->addWidget(makeWrappedLabel(text, box));
    return box;
}

QWidget *makeInTheCarBox(const QList<QPair<QString, QString>> &rows, QWidget *parent = nullptr) {
    auto *w = new QWidget(parent);
    auto *form = new QFormLayout(w);
    form->setContentsMargins(0, 4, 0, 4);
    form->setLabelAlignment(Qt::AlignLeft | Qt::AlignTop);
    form->setHorizontalSpacing(14);
    form->setVerticalSpacing(4);
    for (const auto &row : rows) {
        auto *key = makeWrappedLabel(row.first, w, true);
        key->setMinimumWidth(110);
        form->addRow(key, makeWrappedLabel(row.second, w));
    }
    return w;
}

QSpinBox *makeRpmSpinBox(double currentRpm, double maxRpm, QWidget *parent = nullptr) {
    auto *spin = new QSpinBox(parent);
    const int minVal = static_cast<int>(rom_features::kLowestLaunchRpm);
    const int maxVal = std::max(minVal, static_cast<int>(std::llround(maxRpm)));
    spin->setRange(minVal, maxVal);
    spin->setSingleStep(50);
    spin->setSuffix(QStringLiteral(" rpm"));
    const int clamped = std::max(minVal, std::min(maxVal, static_cast<int>(std::llround(currentRpm))));
    spin->setValue(clamped);
    return spin;
}

QString phoneRpmNote(bool perMap, const QString &triedText) {
    return QObject::tr("A phone app that supports it can set another launch RPM%1, from %2 to %3 rpm, without reflashing the ROM. %4")
        .arg(perMap ? QObject::tr(" for each map") : QString())
        .arg(static_cast<int>(rom_features::kLowestPhoneRpm))
        .arg(static_cast<int>(rom_features::kHighestPhoneRpm))
        .arg(triedText);
}

QWidget *makeTabContainer(QWidget *tab, QVBoxLayout **outLayout) {
    if (tab->layout()) {
        clearLayout(tab->layout());
        delete tab->layout();
    }
    auto *outer = new QVBoxLayout(tab);
    outer->setContentsMargins(0, 0, 0, 0);
    auto *scroll = new QScrollArea(tab);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto *content = new QWidget(scroll);
    auto *lay = new QVBoxLayout(content);
    lay->setContentsMargins(12, 10, 12, 10);
    lay->setSpacing(8);
    scroll->setWidget(content);
    outer->addWidget(scroll);
    *outLayout = lay;
    return content;
}

} // namespace

RomFeaturesDialog::RomFeaturesDialog(FileActions::EcuCalDefStructure *cal,
                                     ApplyCallback applyBytes,
                                     OpenTableCallback openTable,
                                     QWidget *parent)
    : QDialog(parent),
      cal_(cal),
      applyBytes_(std::move(applyBytes)),
      openTable_(std::move(openTable))
{
    setWindowTitle(tr("ROM Features (2015-2021 WRX)"));
    resize(660, 560);

    auto *root = new QVBoxLayout(this);
    headerLabel_ = makeWrappedLabel(QString(), this, true);
    statusLabel_ = makeWrappedLabel(QString(), this);
    root->addWidget(headerLabel_);
    root->addWidget(statusLabel_);

    tabs_ = new QTabWidget(this);
    mapTab_ = new QWidget(tabs_);
    rollingTab_ = new QWidget(tabs_);
    launchTab_ = new QWidget(tabs_);
    damTab_ = new QWidget(tabs_);
    tabs_->addTab(mapTab_, tr("Map Switching"));
    tabs_->addTab(rollingTab_, tr("Rolling Launch"));
    tabs_->addTab(launchTab_, tr("Launch Control"));
    tabs_->addTab(damTab_, tr("DAM Warning Light"));
    root->addWidget(tabs_, 1);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);

    rebuildUi();
    WindowFit::attach(this);
}

bool RomFeaturesDialog::runAction(const std::function<std::vector<std::uint8_t>()> &action) {
    try {
        const auto next = action();
        if (applyBytes_) applyBytes_(rom_features_qt::fromBytes(next));
        rebuildUi();
        return true;
    } catch (const std::exception &e) {
        QMessageBox::warning(this, tr("Nothing was changed"), QString::fromUtf8(e.what()));
        return false;
    }
}

bool RomFeaturesDialog::confirmTurnOff(const QString &title, const QString &message) {
    const QString full = message + QStringLiteral("\n\n") + tr("Undo (Ctrl+Z) brings it back until you close the ROM.");
    return QMessageBox::question(this, title, full, QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) == QMessageBox::Yes;
}

void RomFeaturesDialog::rebuildUi() {
    if (!cal_ || cal_->FullRomData.isEmpty()) {
        headerLabel_->setText(tr("No ROM is open."));
        statusLabel_->clear();
        tabs_->setEnabled(false);
        return;
    }

    const auto rom = rom_features_qt::toBytes(cal_->FullRomData);
    const auto st = rom_features::inspectRom(rom_features_qt::catalog(), rom);

    if (!st.anySupported()) {
        const QString sizeNote = rom_features::isWrxRomSize(rom.size())
            ? tr("Detected calibration: %1").arg(st.calId.empty() ? tr("(unknown)") : QString::fromStdString(st.calId))
            : tr("ROM size: %1 bytes").arg(static_cast<qulonglong>(rom.size()));
        headerLabel_->setText(tr("%1 — ROM features are not available for this ROM.").arg(cal_->FileName));
        statusLabel_->setText(tr("%1.\n\nBundled ROM features support 2015-2021 Subaru WRX Hitachi SH72543R (2 MB) and SH72544R (2.5 MB) calibrations.").arg(sizeNote));
        tabs_->setVisible(false);
        return;
    }

    tabs_->setVisible(true);
    tabs_->setEnabled(true);

    const QString sizeDesc = (rom.size() == rom_features::kWrx25MbSize)
        ? tr("2.5 MB (2019-2021 WRX)")
        : tr("2.0 MB (2015-2018 WRX)");
    const QString transDesc = (st.mapSwitching && st.mapSwitching->automatic) ? tr("CVT") : tr("Manual");
    headerLabel_->setText(tr("%1  |  %2  |  %3  |  %4")
                              .arg(cal_->FileName, QString::fromStdString(st.calId), sizeDesc, transDesc));

    QStringList activeNames;
    if (st.activeAdded == rom_features::AddedCodeKind::MapSwitching) {
        QString s = tr("Map Switching (%1 maps)").arg(st.mapSwitching->maps);
        if (st.phoneRpm) s += tr(" + Phone Launch RPM");
        activeNames << s;
    } else if (st.activeAdded == rom_features::AddedCodeKind::RollingLaunch) {
        QString s = tr("Rolling Launch");
        if (st.phoneRpm) s += tr(" + Phone Launch RPM");
        activeNames << s;
    } else if (st.activeAdded == rom_features::AddedCodeKind::LaunchControl) {
        activeNames << tr("Launch Control");
    }
    if (st.damLightState == rom_features::FeatureState::On) {
        activeNames << tr("DAM Warning Light");
    }

    if (st.anyDamaged()) {
        statusLabel_->setText(tr("Warning: %1").arg(QString::fromStdString(rom_features::damagedMessage(st))));
    } else if (activeNames.isEmpty()) {
        statusLabel_->setText(tr("Active features: None (stock program). Changes are applied to the open ROM and can be undone with Ctrl+Z; checksums update automatically on save."));
    } else {
        statusLabel_->setText(tr("Active features: %1. Setting tables are available in the calibration tree.").arg(activeNames.join(QStringLiteral(", "))));
    }

    rebuildMapSwitchingTab(mapTab_, st, rom);
    rebuildRollingLaunchTab(rollingTab_, st, rom);
    rebuildLaunchControlTab(launchTab_, st, rom);
    rebuildDamLightTab(damTab_, st, rom);
}

void RomFeaturesDialog::rebuildMapSwitchingTab(QWidget *tab,
                                               const rom_features::RomFeatureStatus &st,
                                               const std::vector<std::uint8_t> &rom) {
    QVBoxLayout *lay = nullptr;
    QWidget *content = makeTabContainer(tab, &lay);

    if (!st.mapSwitching) {
        lay->addWidget(makeWrappedLabel(tr("Map switching has not been worked out for calibration %1.")
                                            .arg(QString::fromStdString(st.calId)), content));
        lay->addStretch(1);
        return;
    }

    const auto &m = *st.mapSwitching;
    const QString intro = m.automatic
        ? tr("Puts %1 maps in the ECU so you can switch between them from the driver's seat. This is the CVT version. %2")
              .arg(m.maps).arg(QString::fromStdString(m.noLaunchMessage()))
        : tr("Puts %1 maps in the ECU so you can switch between them from the driver's seat. Includes boost-building launch control, flat-foot shift, optional rolling launch, and optional phone launch RPM.")
              .arg(m.maps);
    lay->addWidget(makeWrappedLabel(intro, content));

    QList<QPair<QString, QString>> how;
    how.append({tr("Change map"), tr("Stopped, engine running, foot off the gas: hold cruise Cancel. The tachometer jumps to the new map number (1,000 rpm = Map 1, 2,000 = Map 2%1).")
                                      .arg(m.maps > 2 ? tr(", etc.") : QString())});
    how.append({tr("Check map"), tr("Tap cruise Cancel while stopped. Always starts on Map 1 unless 'Start on the last map used' is enabled.")});
    if (!m.automatic) {
        how.append({tr("Launch"), tr("Stopped, clutch in, pedal flat. Holds launch RPM and pulls timing to build boost.")});
        how.append({tr("Rolling launch"), tr("When enabled: in gear between 25 and 110 mph, hold Cancel and floor it to build boost, then release Cancel. Ends automatically after 5 s.")});
        how.append({tr("Flat-foot shift"), tr("While driving, keep the pedal down and press the clutch to shift.")});
    }
    lay->addWidget(makeInTheCarBox(how, content));
    lay->addWidget(makeWarningBox(QString::fromStdString(m.triedWarning(st.calId) + " " + m.ifItFails(st.calId)), content));

    const bool isOn = (st.activeAdded == rom_features::AddedCodeKind::MapSwitching);
    if (!isOn) {
        if (auto no = rom_features::whyNotAdded(st, rom_features::AddedCodeKind::MapSwitching, rom)) {
            lay->addWidget(makeWrappedLabel(QString::fromStdString(*no), content, true));
            lay->addStretch(1);
            return;
        }

        const QString otherMaps = (m.maps == 2) ? tr("Map 2") : tr("Maps 2 to %1").arg(m.maps);
        lay->addWidget(makeWrappedLabel(tr("Turning this on copies Map 1's boost, torque, timing and fuel tables to %1 so all maps start identical.").arg(otherMaps), content));
        if (st.activeAdded == rom_features::AddedCodeKind::LaunchControl ||
            st.activeAdded == rom_features::AddedCodeKind::RollingLaunch) {
            const QString prevName = (st.activeAdded == rom_features::AddedCodeKind::RollingLaunch)
                ? tr("rolling launch") : tr("launch control");
            lay->addWidget(makeWrappedLabel(tr("This will replace %1 and carry its settings over.").arg(prevName), content));
        }

        QSpinBox *rpmSpin = nullptr;
        QCheckBox *rollingCheck = nullptr;
        QCheckBox *phoneCheck = nullptr;
        if (!m.automatic && st.launchControl) {
            const double curRpm = (st.activeAdded == rom_features::AddedCodeKind::RollingLaunch && st.rollingLaunch)
                ? st.rollingLaunch->readLaunch(rom).rpm
                : (st.activeAdded == rom_features::AddedCodeKind::LaunchControl ? st.launchControl->readLaunch(rom).rpm : 4000.0);
            const double maxRpm = st.launchControl->highestRpm(rom);
            auto *rpmRow = new QHBoxLayout();
            rpmRow->addWidget(new QLabel(tr("Launch RPM (all maps):"), content));
            rpmSpin = makeRpmSpinBox(curRpm, maxRpm, content);
            rpmRow->addWidget(rpmSpin);
            rpmRow->addWidget(new QLabel(tr("(%1 to %2 rpm)").arg(static_cast<int>(rom_features::kLowestLaunchRpm)).arg(static_cast<int>(maxRpm)), content));
            rpmRow->addStretch(1);
            lay->addLayout(rpmRow);

            rollingCheck = new QCheckBox(tr("Enable rolling launch"), content);
            rollingCheck->setChecked(st.activeAdded == rom_features::AddedCodeKind::RollingLaunch);
            lay->addWidget(rollingCheck);
        }

        auto *lastMapCheck = new QCheckBox(tr("Start on the last map used"), content);
        lay->addWidget(lastMapCheck);
        lay->addWidget(makeWrappedLabel(tr("If ticked, the tachometer shows the active map on every start. Verify it after changing fuel."), content));

        if (m.canHavePhone()) {
            phoneCheck = new QCheckBox(tr("Let a phone set the launch RPM"), content);
            phoneCheck->setChecked(st.phoneRpm);
            lay->addWidget(phoneCheck);
            lay->addWidget(makeWrappedLabel(phoneRpmNote(true, QString::fromStdString(m.phoneTriedWarning(st.calId))), content));
        }

        auto *btnRow = new QHBoxLayout();
        auto *turnOnBtn = new QPushButton(tr("Turn On Map Switching"), content);
        turnOnBtn->setDefault(true);
        connect(turnOnBtn, &QPushButton::clicked, this, [this, rpmSpin, rollingCheck, lastMapCheck, phoneCheck]() {
            const std::optional<double> rpm = rpmSpin ? std::optional<double>(rpmSpin->value()) : std::nullopt;
            const std::optional<bool> roll = rollingCheck ? std::optional<bool>(rollingCheck->isChecked()) : std::nullopt;
            const bool lastMap = lastMapCheck->isChecked();
            const std::optional<bool> phone = phoneCheck ? std::optional<bool>(phoneCheck->isChecked()) : std::nullopt;
            runAction([this, rpm, roll, lastMap, phone]() {
                return rom_features::setMapSwitching(rom_features_qt::catalog(), rom_features_qt::toBytes(cal_->FullRomData),
                                                     true, rpm, roll, lastMap, phone);
            });
        });
        btnRow->addWidget(turnOnBtn);
        btnRow->addStretch(1);
        lay->addLayout(btnRow);
        lay->addStretch(1);
        return;
    }

    // Map switching is currently ON.
    lay->addWidget(makeWrappedLabel(tr("Map switching is ON. Map 1 uses the standard tables; Map 2%1 tables and the Map Switching settings are shown in the calibration tree.")
                                        .arg(m.maps > 2 ? tr(" to %1").arg(m.maps) : QString()), content, true));
    lay->addWidget(makeWrappedLabel(tr("Each map has its own boost, torque, timing and fuel tables. Rev limit, MAF scaling, injectors, cam timing, and knock learning are shared across maps."), content));

    if (m.canRoll()) {
        auto *rollCheck = new QCheckBox(tr("Rolling launch enabled"), content);
        rollCheck->setChecked(st.mapRollingOn);
        connect(rollCheck, &QCheckBox::clicked, this, [this](bool checked) {
            runAction([this, checked]() {
                return rom_features::setMapRolling(rom_features_qt::catalog(), rom_features_qt::toBytes(cal_->FullRomData), checked);
            });
        });
        lay->addWidget(rollCheck);
    }

    auto *lastMapCheck = new QCheckBox(tr("Start on the last map used"), content);
    lastMapCheck->setChecked(st.startOnLastMap);
    connect(lastMapCheck, &QCheckBox::clicked, this, [this](bool checked) {
        runAction([this, checked]() {
            return rom_features::setStartOnLastMap(rom_features_qt::catalog(), rom_features_qt::toBytes(cal_->FullRomData), checked);
        });
    });
    lay->addWidget(lastMapCheck);

    if (m.canHavePhone()) {
        auto *phoneCheck = new QCheckBox(tr("Let a phone set the launch RPM"), content);
        phoneCheck->setChecked(st.phoneRpm);
        connect(phoneCheck, &QCheckBox::clicked, this, [this](bool checked) {
            runAction([this, checked]() {
                return rom_features::setPhoneRpm(rom_features_qt::catalog(), rom_features_qt::toBytes(cal_->FullRomData), checked);
            });
        });
        lay->addWidget(phoneCheck);

        if (st.onePhoneRpm) {
            lay->addWidget(makeWrappedLabel(tr("This ROM uses an older phone-RPM layout with one shared launch RPM for all maps. You can upgrade it so each map has its own."), content));
            auto *upgradeBtn = new QPushButton(tr("Upgrade to per-map phone launch RPM"), content);
            connect(upgradeBtn, &QPushButton::clicked, this, [this]() {
                runAction([this]() {
                    return rom_features::setPhoneRpm(rom_features_qt::catalog(), rom_features_qt::toBytes(cal_->FullRomData), true);
                });
            });
            lay->addWidget(upgradeBtn, 0, Qt::AlignLeft);
        } else {
            lay->addWidget(makeWrappedLabel(phoneRpmNote(true, QString::fromStdString(m.phoneTriedWarning(st.calId))), content));
        }
    }

    // Copy map row
    auto *copyRow = new QHBoxLayout();
    copyRow->addWidget(new QLabel(tr("Copy all tables from"), content));
    auto *fromCombo = new QComboBox(content);
    auto *toCombo = new QComboBox(content);
    for (int i = 1; i <= m.maps; ++i) {
        fromCombo->addItem(tr("Map %1").arg(i), i);
        toCombo->addItem(tr("Map %1").arg(i), i);
    }
    toCombo->setCurrentIndex(1);
    auto *copyBtn = new QPushButton(tr("Copy"), content);
    auto updateCopyEnabled = [fromCombo, toCombo, copyBtn]() {
        copyBtn->setEnabled(fromCombo->currentIndex() != toCombo->currentIndex());
    };
    connect(fromCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, updateCopyEnabled);
    connect(toCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, updateCopyEnabled);
    connect(copyBtn, &QPushButton::clicked, this, [this, fromCombo, toCombo]() {
        const int fromMap = fromCombo->currentData().toInt();
        const int toMap = toCombo->currentData().toInt();
        if (runAction([this, fromMap, toMap]() {
                return rom_features::copyMap(rom_features_qt::catalog(), rom_features_qt::toBytes(cal_->FullRomData), fromMap, toMap);
            })) {
            QMessageBox::information(this, tr("Copy map"), tr("Map %1 now matches Map %2.").arg(toMap).arg(fromMap));
        }
    });
    copyRow->addWidget(fromCombo);
    copyRow->addWidget(new QLabel(tr("to"), content));
    copyRow->addWidget(toCombo);
    copyRow->addWidget(copyBtn);
    copyRow->addStretch(1);
    lay->addLayout(copyRow);

    auto *offRow = new QHBoxLayout();
    auto *turnOffBtn = new QPushButton(tr("Turn Off Map Switching..."), content);
    connect(turnOffBtn, &QPushButton::clicked, this, [this, maps = m.maps, automatic = m.automatic]() {
        const QString what = (maps == 2 ? tr("Map 2") : tr("Maps 2 to %1").arg(maps))
            + (automatic ? tr(" will be removed from this ROM. Map 1 stays as it is.")
                         : tr(" and the launch settings will be removed from this ROM. Map 1 stays as it is."));
        if (!confirmTurnOff(tr("Turn off map switching?"), what)) return;
        runAction([this]() {
            return rom_features::setMapSwitching(rom_features_qt::catalog(), rom_features_qt::toBytes(cal_->FullRomData), false);
        });
    });
    offRow->addWidget(turnOffBtn);
    offRow->addStretch(1);
    lay->addLayout(offRow);
    lay->addStretch(1);
}

void RomFeaturesDialog::rebuildRollingLaunchTab(QWidget *tab,
                                                const rom_features::RomFeatureStatus &st,
                                                const std::vector<std::uint8_t> &rom) {
    QVBoxLayout *lay = nullptr;
    QWidget *content = makeTabContainer(tab, &lay);

    if (!st.rollingLaunch) {
        lay->addWidget(makeWrappedLabel(tr("Rolling launch is not available for calibration %1 (manual gearbox only).")
                                            .arg(QString::fromStdString(st.calId)), content));
        lay->addStretch(1);
        return;
    }

    const auto &rl = *st.rollingLaunch;
    lay->addWidget(makeWrappedLabel(tr("Builds boost while moving, then releases full power. Includes boost-building launch control, flat-foot shift, and optional phone launch RPM. Manual gearbox only."), content));
    lay->addWidget(makeInTheCarBox({
        {tr("Rolling launch"), tr("In gear between 25 and 110 mph, hold cruise Cancel and floor it. Holds RPM and builds boost until you release Cancel.")},
        {tr("Auto-exit"), tr("Ends when you brake, press the clutch, lift off, or after 5 seconds (full power returns immediately). Release Cancel before using again.")},
        {tr("Launch"), tr("Stopped, clutch in, pedal flat. Holds launch RPM and pulls timing to build boost.")},
        {tr("Flat-foot shift"), tr("If enabled: while driving, keep the pedal flat and press the clutch to shift.")},
    }, content));
    lay->addWidget(makeWarningBox(QString::fromStdString(rl.triedWarning(st.calId) +
        " It cuts all four cylinders at once while in gear, so it jerks; that is hard on the clutch, gearbox and axles. " +
        rl.ifItFails(st.calId)), content));

    const bool isOn = (st.activeAdded == rom_features::AddedCodeKind::RollingLaunch);
    if (!isOn) {
        if (auto no = rom_features::whyNotAdded(st, rom_features::AddedCodeKind::RollingLaunch, rom)) {
            lay->addWidget(makeWrappedLabel(QString::fromStdString(*no), content, true));
            lay->addStretch(1);
            return;
        }
    }

    const auto current = isOn ? rl.readLaunch(rom)
        : (st.activeAdded == rom_features::AddedCodeKind::LaunchControl && st.launchControl
               ? st.launchControl->readLaunch(rom)
               : rom_features::LaunchSettings{4000.0, std::nullopt});
    const double maxRpm = rl.highestRpm(rom);

    auto *rpmRow = new QHBoxLayout();
    rpmRow->addWidget(new QLabel(tr("Launch RPM:"), content));
    auto *rpmSpin = makeRpmSpinBox(current.rpm, maxRpm, content);
    rpmRow->addWidget(rpmSpin);
    rpmRow->addWidget(new QLabel(tr("(%1 to %2 rpm)").arg(static_cast<int>(rom_features::kLowestLaunchRpm)).arg(static_cast<int>(maxRpm)), content));
    rpmRow->addStretch(1);
    lay->addLayout(rpmRow);

    auto *ffsRow = new QHBoxLayout();
    auto *ffsCheck = new QCheckBox(tr("Flat-foot shift RPM:"), content);
    ffsCheck->setChecked(current.flatFootRpm.has_value());
    auto *ffsSpin = makeRpmSpinBox(current.flatFootRpm.value_or(4500.0), maxRpm, content);
    ffsSpin->setEnabled(ffsCheck->isChecked());
    connect(ffsCheck, &QCheckBox::toggled, ffsSpin, &QWidget::setEnabled);
    ffsRow->addWidget(ffsCheck);
    ffsRow->addWidget(ffsSpin);
    ffsRow->addStretch(1);
    lay->addLayout(ffsRow);

    QCheckBox *phoneCheck = nullptr;
    if (rl.canHavePhone()) {
        phoneCheck = new QCheckBox(tr("Let a phone set the launch RPM"), content);
        phoneCheck->setChecked(st.phoneRpm);
        lay->addWidget(phoneCheck);
        lay->addWidget(makeWrappedLabel(phoneRpmNote(false, QString::fromStdString(rl.phoneTriedWarning(st.calId))), content));
    }

    if (!isOn) {
        QString note = tr("Boost targets, speed windows and time limits appear in the Rolling Launch folder once turned on.");
        if (st.activeAdded == rom_features::AddedCodeKind::LaunchControl) {
            note = tr("This replaces standalone launch control and keeps its settings. ") + note;
        }
        lay->addWidget(makeWrappedLabel(note, content));
    } else {
        lay->addWidget(makeWrappedLabel(tr("Rolling launch is ON. Additional settings are in the Rolling Launch folder in the calibration tree."), content, true));
    }

    auto *btnRow = new QHBoxLayout();
    auto *applyBtn = new QPushButton(isOn ? tr("Apply Settings") : tr("Turn On Rolling Launch"), content);
    applyBtn->setDefault(true);
    connect(applyBtn, &QPushButton::clicked, this, [this, rpmSpin, ffsCheck, ffsSpin, phoneCheck]() {
        rom_features::LaunchSettings s;
        s.rpm = rpmSpin->value();
        if (ffsCheck->isChecked()) s.flatFootRpm = ffsSpin->value();
        const std::optional<bool> phone = phoneCheck ? std::optional<bool>(phoneCheck->isChecked()) : std::nullopt;
        runAction([this, s, phone]() {
            return rom_features::setLaunchFeature(rom_features_qt::catalog(), rom_features_qt::toBytes(cal_->FullRomData),
                                                  rom_features::AddedCodeKind::RollingLaunch, s, phone);
        });
    });
    btnRow->addWidget(applyBtn);

    if (isOn) {
        auto *offBtn = new QPushButton(tr("Turn Off Rolling Launch..."), content);
        connect(offBtn, &QPushButton::clicked, this, [this]() {
            if (!confirmTurnOff(tr("Turn off rolling launch?"),
                                tr("Rolling launch, launch control and their settings will be removed from this ROM. Everything else stays as it is."))) {
                return;
            }
            runAction([this]() {
                return rom_features::setLaunchFeature(rom_features_qt::catalog(), rom_features_qt::toBytes(cal_->FullRomData),
                                                      rom_features::AddedCodeKind::RollingLaunch, std::nullopt, false);
            });
        });
        btnRow->addWidget(offBtn);
    }
    btnRow->addStretch(1);
    lay->addLayout(btnRow);
    lay->addStretch(1);
}

void RomFeaturesDialog::rebuildLaunchControlTab(QWidget *tab,
                                                const rom_features::RomFeatureStatus &st,
                                                const std::vector<std::uint8_t> &rom) {
    QVBoxLayout *lay = nullptr;
    QWidget *content = makeTabContainer(tab, &lay);

    if (!st.launchControl) {
        lay->addWidget(makeWrappedLabel(tr("Standalone launch control is not available for calibration %1 (manual gearbox only).")
                                            .arg(QString::fromStdString(st.calId)), content));
        lay->addStretch(1);
        return;
    }

    const auto &lc = *st.launchControl;
    lay->addWidget(makeWrappedLabel(tr("Holds the engine at your chosen RPM while stopped for a launch, with optional flat-foot shift. Manual gearbox only."), content));
    lay->addWidget(makeInTheCarBox({
        {tr("Launch"), tr("Stopped, clutch in, pedal flat. Release the clutch to launch.")},
        {tr("Flat-foot shift"), tr("If enabled: while driving, keep the pedal flat and press the clutch to change gear.")},
    }, content));
    lay->addWidget(makeWarningBox(QString::fromStdString(lc.triedWarning(st.calId) + " It adds very little code. " + lc.ifItFails(st.calId)), content));

    const bool isOn = (st.activeAdded == rom_features::AddedCodeKind::LaunchControl);
    if (!isOn) {
        if (auto no = rom_features::whyNotAdded(st, rom_features::AddedCodeKind::LaunchControl, rom)) {
            lay->addWidget(makeWrappedLabel(QString::fromStdString(*no), content, true));
            lay->addStretch(1);
            return;
        }
    }

    const auto current = isOn ? lc.readLaunch(rom) : rom_features::LaunchSettings{4000.0, std::nullopt};
    const double maxRpm = lc.highestRpm(rom);

    auto *rpmRow = new QHBoxLayout();
    rpmRow->addWidget(new QLabel(tr("Launch RPM:"), content));
    auto *rpmSpin = makeRpmSpinBox(current.rpm, maxRpm, content);
    rpmRow->addWidget(rpmSpin);
    rpmRow->addWidget(new QLabel(tr("(%1 to %2 rpm)").arg(static_cast<int>(rom_features::kLowestLaunchRpm)).arg(static_cast<int>(maxRpm)), content));
    rpmRow->addStretch(1);
    lay->addLayout(rpmRow);

    auto *ffsRow = new QHBoxLayout();
    auto *ffsCheck = new QCheckBox(tr("Flat-foot shift RPM:"), content);
    ffsCheck->setChecked(current.flatFootRpm.has_value());
    auto *ffsSpin = makeRpmSpinBox(current.flatFootRpm.value_or(4500.0), maxRpm, content);
    ffsSpin->setEnabled(ffsCheck->isChecked());
    connect(ffsCheck, &QCheckBox::toggled, ffsSpin, &QWidget::setEnabled);
    ffsRow->addWidget(ffsCheck);
    ffsRow->addWidget(ffsSpin);
    ffsRow->addStretch(1);
    lay->addLayout(ffsRow);

    if (!isOn) {
        lay->addWidget(makeWrappedLabel(tr("Fuel-cut launch limiter only (does not pull timing to build extra boost). Rolling launch and map switching include boost-building launch control."), content));
    } else {
        lay->addWidget(makeWrappedLabel(tr("Launch control is ON. Additional settings are in the Launch Control folder in the calibration tree."), content, true));
    }

    auto *btnRow = new QHBoxLayout();
    auto *applyBtn = new QPushButton(isOn ? tr("Apply Settings") : tr("Turn On Launch Control"), content);
    applyBtn->setDefault(true);
    connect(applyBtn, &QPushButton::clicked, this, [this, rpmSpin, ffsCheck, ffsSpin]() {
        rom_features::LaunchSettings s;
        s.rpm = rpmSpin->value();
        if (ffsCheck->isChecked()) s.flatFootRpm = ffsSpin->value();
        runAction([this, s]() {
            return rom_features::setLaunchFeature(rom_features_qt::catalog(), rom_features_qt::toBytes(cal_->FullRomData),
                                                  rom_features::AddedCodeKind::LaunchControl, s, false);
        });
    });
    btnRow->addWidget(applyBtn);

    if (isOn) {
        auto *offBtn = new QPushButton(tr("Turn Off Launch Control..."), content);
        connect(offBtn, &QPushButton::clicked, this, [this]() {
            if (!confirmTurnOff(tr("Turn off launch control?"),
                                tr("The launch control code and settings will be removed from this ROM. Everything else stays as it is."))) {
                return;
            }
            runAction([this]() {
                return rom_features::setLaunchFeature(rom_features_qt::catalog(), rom_features_qt::toBytes(cal_->FullRomData),
                                                      rom_features::AddedCodeKind::LaunchControl, std::nullopt, false);
            });
        });
        btnRow->addWidget(offBtn);
    }
    btnRow->addStretch(1);
    lay->addLayout(btnRow);
    lay->addStretch(1);
}

void RomFeaturesDialog::rebuildDamLightTab(QWidget *tab,
                                           const rom_features::RomFeatureStatus &st,
                                           const std::vector<std::uint8_t> &rom) {
    QVBoxLayout *lay = nullptr;
    QWidget *content = makeTabContainer(tab, &lay);

    if (!st.damLight) {
        lay->addWidget(makeWrappedLabel(tr("DAM warning light has not been worked out for calibration %1.")
                                            .arg(QString::fromStdString(st.calId)), content));
        lay->addStretch(1);
        return;
    }

    const auto &dl = *st.damLight;
    lay->addWidget(makeWrappedLabel(tr("Flashes the check engine light while DAM is under 1.00, so you know the engine has knocked without watching a log. Can be combined with Map Switching, Rolling Launch, or Launch Control."), content));
    lay->addWidget(makeInTheCarBox({
        {tr("Flashing"), tr("DAM is under 1.00. Lift off and check a log for knock. Stops flashing once DAM returns to 1.00.")},
        {tr("On startup"), tr("Flashes three times once the engine starts to confirm it is working.")},
        {tr("Misfire"), tr("The ECU also flashes the CEL for a severe misfire. Lift off and check for DTCs; low DAM does not store a code.")},
    }, content));
    lay->addWidget(makeWarningBox(QString::fromStdString(dl.triedWarning(st.calId)), content));

    const bool isOn = (st.damLightState == rom_features::FeatureState::On);
    if (!isOn) {
        if (auto no = rom_features::whyNotDamLight(st, rom)) {
            lay->addWidget(makeWrappedLabel(QString::fromStdString(*no), content, true));
            lay->addStretch(1);
            return;
        }
    }

    int damTableIdx = -1;
    const auto damStart = rom_features_qt::readDamInitialValue(*cal_, &damTableIdx);
    if (damStart.has_value()) {
        if (*damStart >= 0.999) {
            lay->addWidget(makeWrappedLabel(tr("DAM Initial Value is 1.00, so the light only flashes when DAM drops. Keep DAM Initial Value at 1.00."), content));
        } else {
            lay->addWidget(makeWarningBox(tr("This ROM starts DAM at %1, so the light will flash on every drive until DAM climbs to 1.00. Set 'DAM Initial Value' to 1.00.")
                                              .arg(*damStart, 0, 'f', 2), content));
        }
    } else {
        lay->addWidget(makeWrappedLabel(tr("'DAM Initial Value' should be set to 1.00 so the light does not flash on every drive until DAM climbs to 1.00 (table not found in the active definition)."), content));
    }

    auto *btnRow = new QHBoxLayout();
    if (damStart.has_value() && *damStart < 0.999 && damTableIdx >= 0 && openTable_) {
        auto *openBtn = new QPushButton(tr("Open DAM Initial Value Table"), content);
        connect(openBtn, &QPushButton::clicked, this, [this, damTableIdx]() {
            openTable_(damTableIdx);
            accept();
        });
        btnRow->addWidget(openBtn);
    }

    if (!isOn) {
        auto *onBtn = new QPushButton(tr("Turn On DAM Warning Light"), content);
        onBtn->setDefault(true);
        connect(onBtn, &QPushButton::clicked, this, [this]() {
            runAction([this]() {
                return rom_features::setDamLight(rom_features_qt::catalog(), rom_features_qt::toBytes(cal_->FullRomData), true);
            });
        });
        btnRow->addWidget(onBtn);
    } else {
        lay->addWidget(makeWrappedLabel(tr("DAM warning light is ON. It has no separate setting tables."), content, true));
        auto *offBtn = new QPushButton(tr("Turn Off DAM Warning Light..."), content);
        connect(offBtn, &QPushButton::clicked, this, [this]() {
            if (!confirmTurnOff(tr("Turn off DAM warning light?"),
                                tr("The check engine light will be restored to factory behaviour. Everything else stays as it is."))) {
                return;
            }
            runAction([this]() {
                return rom_features::setDamLight(rom_features_qt::catalog(), rom_features_qt::toBytes(cal_->FullRomData), false);
            });
        });
        btnRow->addWidget(offBtn);
    }
    btnRow->addStretch(1);
    lay->addLayout(btnRow);
    lay->addStretch(1);
}
