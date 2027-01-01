#include "rom_features_integration.h"

#include <QFile>
#include <QHash>
#include <cmath>
#include <cstring>

namespace rom_features_qt {

namespace {

std::string readResourceText(const QString &resourcePath) {
    QFile f(resourcePath);
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QByteArray raw = f.readAll();
    return std::string(raw.constData(), static_cast<std::size_t>(raw.size()));
}

int storageByteWidth(const QString &storageType) {
    if (storageType == "uint8" || storageType == "int8") return 1;
    if (storageType == "uint16" || storageType == "int16") return 2;
    if (storageType == "uint24" || storageType == "int24") return 3;
    if (storageType == "uint32" || storageType == "int32" || storageType == "float") return 4;
    return 0;
}

void truncateParallelLists(FileActions::EcuCalDefStructure *cal, int count) {
    auto trim = [count](QStringList &list) {
        while (list.size() > count) list.removeLast();
    };
    trim(cal->IdList);
    trim(cal->TypeList);
    trim(cal->NameList);
    trim(cal->AddressList);
    trim(cal->CategoryList);
    trim(cal->CategoryExpandedList);
    trim(cal->XSizeList);
    trim(cal->YSizeList);
    trim(cal->StartPosList);
    trim(cal->IntervalList);
    trim(cal->MinValueList);
    trim(cal->MaxValueList);
    trim(cal->UnitsList);
    trim(cal->FormatList);
    trim(cal->FineIncList);
    trim(cal->CoarseIncList);
    trim(cal->VisibleList);
    trim(cal->SelectionsNameList);
    trim(cal->SelectionsValueList);
    trim(cal->DescriptionList);
    trim(cal->StateList);
    trim(cal->MapScalingNameList);
    trim(cal->MapData);
    trim(cal->MapCellColorMin);
    trim(cal->MapCellColorMax);

    trim(cal->XScaleTypeList);
    trim(cal->XScaleNameList);
    trim(cal->XScaleAddressList);
    trim(cal->XScaleStartPosList);
    trim(cal->XScaleIntervalList);
    trim(cal->XScaleMinValueList);
    trim(cal->XScaleMaxValueList);
    trim(cal->XScaleUnitsList);
    trim(cal->XScaleFormatList);
    trim(cal->XScaleFineIncList);
    trim(cal->XScaleCoarseIncList);
    trim(cal->XScaleStorageTypeList);
    trim(cal->XScaleEndianList);
    trim(cal->XScaleLogParamList);
    trim(cal->XScaleFromByteList);
    trim(cal->XScaleToByteList);
    trim(cal->XScaleStaticDataList);
    trim(cal->XScaleScalingNameList);
    trim(cal->XScaleData);

    trim(cal->YScaleTypeList);
    trim(cal->YScaleNameList);
    trim(cal->YScaleAddressList);
    trim(cal->YScaleStartPosList);
    trim(cal->YScaleIntervalList);
    trim(cal->YScaleMinValueList);
    trim(cal->YScaleMaxValueList);
    trim(cal->YScaleUnitsList);
    trim(cal->YScaleFormatList);
    trim(cal->YScaleFineIncList);
    trim(cal->YScaleCoarseIncList);
    trim(cal->YScaleStorageTypeList);
    trim(cal->YScaleEndianList);
    trim(cal->YScaleLogParamList);
    trim(cal->YScaleFromByteList);
    trim(cal->YScaleToByteList);
    trim(cal->YScaleScalingNameList);
    trim(cal->YScaleData);

    trim(cal->StorageTypeList);
    trim(cal->EndianList);
    trim(cal->LogParamList);
    trim(cal->FromByteList);
    trim(cal->ToByteList);
    trim(cal->MapDefined);
}

rom_features::BoostScalingHint extractBoostHint(const FileActions::EcuCalDefStructure &cal, int baseCount) {
    rom_features::BoostScalingHint hint;
    for (int i = 0; i < baseCount && i < cal.NameList.size(); ++i) {
        if (cal.NameList.at(i) != "Target Boost") continue;
        if (cal.StorageTypeList.value(i) != "uint16") continue;
        const QString fromExpr = cal.FromByteList.value(i).trimmed();
        const QString toExpr = cal.ToByteList.value(i).trimmed();
        if (fromExpr.isEmpty() || toExpr.isEmpty()) continue;
        const QString units = cal.UnitsList.value(i).trimmed();
        hint.valid = true;
        hint.units = units.toStdString();
        hint.imperialPsi = units.startsWith("psi", Qt::CaseInsensitive);
        hint.gauge = units.contains("gauge", Qt::CaseInsensitive) || units.contains("rel", Qt::CaseInsensitive);
        hint.fromByte = fromExpr.toStdString();
        hint.toByte = toExpr.toStdString();
        break;
    }
    return hint;
}

void appendSettingTable(FileActions *fileActions,
                        FileActions::EcuCalDefStructure *cal,
                        const rom_features::SettingTableDef &def,
                        const QString &ecuId) {
    fileActions->add_ecuflash_def_list_item(cal);
    const int idx = cal->NameList.size() - 1;
    const QString addrHex = QString::number(def.address, 16);
    const QString intervalHex = QString::number(def.interval, 16);

    cal->IdList[idx] = ecuId.isEmpty() ? QStringLiteral(" ") : ecuId;
    cal->TypeList[idx] = QString::fromStdString(def.type);
    cal->NameList[idx] = QString::fromStdString(def.name);
    cal->AddressList[idx] = addrHex;
    cal->CategoryList[idx] = QString::fromStdString(def.category);
    cal->XSizeList[idx] = QString::number(def.columns);
    cal->YSizeList[idx] = QString::number(def.rows);
    cal->StartPosList[idx] = QStringLiteral("1");
    cal->IntervalList[idx] = intervalHex;
    cal->MinValueList[idx] = QString::number(def.minValue, 'g', 6);
    cal->MaxValueList[idx] = QString::number(def.maxValue, 'g', 6);
    cal->UnitsList[idx] = def.units.empty() ? QStringLiteral(" ") : QString::fromStdString(def.units);
    cal->FormatList[idx] = QString::fromStdString(def.format);
    cal->FineIncList[idx] = QString::number(def.fineInc, 'g', 6);
    cal->CoarseIncList[idx] = QString::number(def.coarseInc, 'g', 6);
    cal->DescriptionList[idx] = QString::fromStdString(def.description);
    cal->StorageTypeList[idx] = QString::fromStdString(def.storageType);
    cal->EndianList[idx] = QString::fromStdString(def.endian);
    cal->FromByteList[idx] = QString::fromStdString(def.fromByte);
    cal->ToByteList[idx] = QString::fromStdString(def.toByte);

    if (def.columns > 1 && !def.staticAxisLabels.empty()) {
        QStringList labels;
        for (const auto &s : def.staticAxisLabels) labels << QString::fromStdString(s);
        cal->XScaleTypeList[idx] = QStringLiteral("Static X Axis");
        cal->XScaleNameList[idx] = QStringLiteral("Map number");
        cal->XScaleStartPosList[idx] = QStringLiteral("1");
        cal->XScaleIntervalList[idx] = QStringLiteral("1");
        cal->XScaleStaticDataList[idx] = labels.join(',') + QLatin1Char(',');
    }

    // Mirror into inspectorTables so modified-map bolding and ROM Inspector work seamlessly.
    definition_resolver::Table rich;
    rich.name = def.name;
    rich.category = def.category;
    rich.type = def.type;
    rich.description = def.description;
    rich.columns = def.columns;
    rich.rows = def.rows;
    rich.data.present = true;
    rich.data.type = def.type;
    rich.data.name = def.name;
    rich.data.address = addrHex.toStdString();
    rich.data.start = "1";
    rich.data.interval = intervalHex.toStdString();
    rich.data.count = def.columns * def.rows;
    const int width = definition_resolver::width(def.storageType);
    definition_resolver::Span dataSpan;
    if (width > 0 && definition_resolver::span(def.address, width, 1, def.interval,
                                               def.columns * def.rows, cal->FullRomData.size(), dataSpan)) {
        rich.data.layout = dataSpan;
    }
    definition_resolver::Scale sc;
    sc.label = "Default";
    sc.unit = def.units;
    sc.storage = def.storageType;
    sc.endian = def.endian;
    sc.from = def.fromByte;
    sc.to = def.toByte;
    sc.format = def.format;
    sc.minimum = QString::number(def.minValue, 'g', 6).toStdString();
    sc.maximum = QString::number(def.maxValue, 'g', 6).toStdString();
    sc.fine = QString::number(def.fineInc, 'g', 6).toStdString();
    sc.coarse = QString::number(def.coarseInc, 'g', 6).toStdString();
    rich.data.scales.push_back(std::move(sc));
    if (def.columns > 1 && !def.staticAxisLabels.empty()) {
        rich.x.present = true;
        rich.x.type = "Static X Axis";
        rich.x.name = "Map number";
        rich.x.count = def.columns;
        rich.x.fixed = def.staticAxisLabels;
    }
    cal->inspectorTables.push_back(std::move(rich));
}

void appendClonedMapTable(FileActions *fileActions,
                          FileActions::EcuCalDefStructure *cal,
                          int baseIndex,
                          int mapNumber,
                          std::uint32_t newAddress,
                          const QHash<QString, std::size_t> &baseInspectorByName) {
    fileActions->add_ecuflash_def_list_item(cal);
    const int dst = cal->NameList.size() - 1;
    const QString baseName = cal->NameList.at(baseIndex);
    const QString newName = QString("%1 [Map %2]").arg(baseName).arg(mapNumber);
    const QString baseCat = cal->CategoryList.at(baseIndex).trimmed();
    const QString newCat = baseCat.isEmpty()
        ? QString("Map %1").arg(mapNumber)
        : QString("Map %1 - %2").arg(mapNumber).arg(baseCat);
    const QString newAddrHex = QString::number(newAddress, 16);
    const QString baseDesc = cal->DescriptionList.at(baseIndex).trimmed();
    const QString newDesc = QString("Map %1's own copy. Its axes are shared with map 1.%2%3")
                                .arg(mapNumber)
                                .arg(baseDesc.isEmpty() ? QString() : QStringLiteral(" "))
                                .arg(baseDesc);

    auto copyField = [baseIndex, dst](QStringList &list) {
        if (baseIndex < list.size() && dst < list.size()) list[dst] = list.at(baseIndex);
    };
    copyField(cal->IdList);
    copyField(cal->TypeList);
    cal->NameList[dst] = newName;
    cal->AddressList[dst] = newAddrHex;
    cal->CategoryList[dst] = newCat;
    cal->CategoryExpandedList[dst] = QStringLiteral(" ");
    copyField(cal->XSizeList);
    copyField(cal->YSizeList);
    copyField(cal->StartPosList);
    copyField(cal->IntervalList);
    copyField(cal->MinValueList);
    copyField(cal->MaxValueList);
    copyField(cal->UnitsList);
    copyField(cal->FormatList);
    copyField(cal->FineIncList);
    copyField(cal->CoarseIncList);
    cal->VisibleList[dst] = QStringLiteral(" ");
    copyField(cal->SelectionsNameList);
    copyField(cal->SelectionsValueList);
    cal->DescriptionList[dst] = newDesc;
    copyField(cal->StateList);
    copyField(cal->MapScalingNameList);
    copyField(cal->MapCellColorMin);
    copyField(cal->MapCellColorMax);

    copyField(cal->XScaleTypeList);
    copyField(cal->XScaleNameList);
    copyField(cal->XScaleAddressList);
    copyField(cal->XScaleStartPosList);
    copyField(cal->XScaleIntervalList);
    copyField(cal->XScaleMinValueList);
    copyField(cal->XScaleMaxValueList);
    copyField(cal->XScaleUnitsList);
    copyField(cal->XScaleFormatList);
    copyField(cal->XScaleFineIncList);
    copyField(cal->XScaleCoarseIncList);
    copyField(cal->XScaleStorageTypeList);
    copyField(cal->XScaleEndianList);
    copyField(cal->XScaleLogParamList);
    copyField(cal->XScaleFromByteList);
    copyField(cal->XScaleToByteList);
    copyField(cal->XScaleStaticDataList);
    copyField(cal->XScaleScalingNameList);

    copyField(cal->YScaleTypeList);
    copyField(cal->YScaleNameList);
    copyField(cal->YScaleAddressList);
    copyField(cal->YScaleStartPosList);
    copyField(cal->YScaleIntervalList);
    copyField(cal->YScaleMinValueList);
    copyField(cal->YScaleMaxValueList);
    copyField(cal->YScaleUnitsList);
    copyField(cal->YScaleFormatList);
    copyField(cal->YScaleFineIncList);
    copyField(cal->YScaleCoarseIncList);
    copyField(cal->YScaleStorageTypeList);
    copyField(cal->YScaleEndianList);
    copyField(cal->YScaleLogParamList);
    copyField(cal->YScaleFromByteList);
    copyField(cal->YScaleToByteList);
    copyField(cal->YScaleScalingNameList);

    copyField(cal->StorageTypeList);
    copyField(cal->EndianList);
    copyField(cal->LogParamList);
    copyField(cal->FromByteList);
    copyField(cal->ToByteList);
    copyField(cal->MapDefined);

    auto it = baseInspectorByName.find(baseName);
    if (it != baseInspectorByName.end() && it.value() < cal->inspectorTables.size()) {
        definition_resolver::Table cloned = cal->inspectorTables[it.value()];
        cloned.name = newName.toStdString();
        cloned.category = newCat.toStdString();
        cloned.description = newDesc.toStdString();
        cloned.data.address = newAddrHex.toStdString();
        const int w = cloned.data.layout.width > 0 ? int(cloned.data.layout.width)
                                                   : definition_resolver::width(cloned.data.scales.empty() ? std::string() : cloned.data.scales.front().storage);
        if (w > 0) {
            const auto startVal = definition_resolver::integer(cloned.data.start, 16);
            const auto intervalVal = definition_resolver::integer(cloned.data.interval, 16);
            definition_resolver::Span newSpan;
            if (startVal >= 1 && intervalVal >= 1 &&
                definition_resolver::span(newAddress, w, startVal, intervalVal,
                                          cloned.columns * cloned.rows, cal->FullRomData.size(), newSpan)) {
                cloned.data.layout = newSpan;
            }
        }
        cal->inspectorTables.push_back(std::move(cloned));
    }
}

QString featureSignature(const rom_features::RomFeatureStatus &st) {
    if (st.calId.empty()) return QString();
    switch (st.activeAdded) {
        case rom_features::AddedCodeKind::LaunchControl:
            return QStringLiteral("LC:") + QString::fromStdString(st.calId);
        case rom_features::AddedCodeKind::RollingLaunch:
            return QStringLiteral("RL:") + QString::fromStdString(st.calId);
        case rom_features::AddedCodeKind::MapSwitching:
            return QStringLiteral("MS:") + QString::fromStdString(st.calId);
        case rom_features::AddedCodeKind::None:
        default:
            return QString();
    }
}

} // namespace

const rom_features::RomFeatureCatalog &catalog() {
    static const rom_features::RomFeatureCatalog instance = []() {
        rom_features::RomFeatureCatalog cat;
        const std::string dam = readResourceText(QStringLiteral(":/rom_features/dam-light.json"));
        const std::string lc = readResourceText(QStringLiteral(":/rom_features/launch-control.json"));
        const std::string rl = readResourceText(QStringLiteral(":/rom_features/rolling-launch.json"));
        const std::string ms = readResourceText(QStringLiteral(":/rom_features/map-switching.json"));
        if (!dam.empty()) cat.loadDamLightsJson(dam);
        if (!lc.empty()) cat.loadLaunchControlJson(lc);
        if (!rl.empty()) cat.loadRollingLaunchJson(rl);
        if (!ms.empty()) cat.loadMapSwitchingJson(ms);
        return cat;
    }();
    return instance;
}

std::vector<std::uint8_t> toBytes(const QByteArray &data) {
    return std::vector<std::uint8_t>(
        reinterpret_cast<const std::uint8_t *>(data.constData()),
        reinterpret_cast<const std::uint8_t *>(data.constData()) + data.size());
}

QByteArray fromBytes(const std::vector<std::uint8_t> &bytes) {
    return QByteArray(reinterpret_cast<const char *>(bytes.data()), static_cast<int>(bytes.size()));
}

rom_features::RomFeatureStatus inspectDocument(const FileActions::EcuCalDefStructure &cal) {
    if (cal.FullRomData.isEmpty()) return {};
    return rom_features::inspectRom(catalog(), toBytes(cal.FullRomData));
}

bool syncDocumentTables(FileActions *fileActions, FileActions::EcuCalDefStructure *cal) {
    if (!fileActions || !cal) return false;
    if (cal->baseMapCount < 0) {
        cal->baseMapCount = cal->NameList.size();
        cal->baseInspectorTableCount = cal->inspectorTables.size();
    }

    const auto st = inspectDocument(*cal);
    const QString sig = featureSignature(st);
    if (sig == cal->romFeaturesSignature) return false;

    truncateParallelLists(cal, cal->baseMapCount);
    if (cal->inspectorTables.size() > cal->baseInspectorTableCount) {
        cal->inspectorTables.resize(cal->baseInspectorTableCount);
    }

    const QString ecuId = cal->RomInfo.value(FileActions::EcuId).trimmed().isEmpty()
        ? QString::fromStdString(st.calId)
        : cal->RomInfo.value(FileActions::EcuId).trimmed();
    const auto boostHint = extractBoostHint(*cal, cal->baseMapCount);

    if (st.activeAdded == rom_features::AddedCodeKind::LaunchControl && st.launchControl) {
        for (const auto &t : st.launchControl->settingTables(boostHint)) {
            appendSettingTable(fileActions, cal, t, ecuId);
        }
    } else if (st.activeAdded == rom_features::AddedCodeKind::RollingLaunch && st.rollingLaunch) {
        for (const auto &t : st.rollingLaunch->settingTables(boostHint)) {
            appendSettingTable(fileActions, cal, t, ecuId);
        }
    } else if (st.activeAdded == rom_features::AddedCodeKind::MapSwitching && st.mapSwitching) {
        for (const auto &t : st.mapSwitching->settingTables(boostHint)) {
            appendSettingTable(fileActions, cal, t, ecuId);
        }

        // Index base XML tables by factory address (skipping Monitor copies) so
        // Map 2..N tables appear in the tree with their exact original scalings and axes.
        QHash<std::uint32_t, int> baseByAddress;
        for (int i = 0; i < cal->baseMapCount && i < cal->NameList.size(); ++i) {
            if (cal->NameList.at(i).endsWith(QStringLiteral("Monitor)"))) continue;
            bool ok = false;
            const std::uint32_t addr = cal->AddressList.value(i).toUInt(&ok, 16);
            if (!ok || baseByAddress.contains(addr)) continue;
            baseByAddress.insert(addr, i);
        }
        QHash<QString, std::size_t> baseInspectorByName;
        for (std::size_t i = 0; i < cal->baseInspectorTableCount && i < cal->inspectorTables.size(); ++i) {
            baseInspectorByName.insert(QString::fromStdString(cal->inspectorTables[i].name), i);
        }

        const auto placed = st.mapSwitching->placed();
        for (int map = 2; map <= st.mapSwitching->maps; ++map) {
            for (const auto &pt : placed) {
                auto it = baseByAddress.find(pt.table->address);
                if (it == baseByAddress.end()) continue;
                const int baseIdx = it.value();
                const int width = storageByteWidth(cal->StorageTypeList.value(baseIdx));
                const int x = cal->XSizeList.value(baseIdx).toInt();
                const int y = cal->YSizeList.value(baseIdx).toInt();
                if (width <= 0 || x <= 0 || y <= 0) continue;
                if (static_cast<std::uint32_t>(width * x * y) != pt.table->size) continue;
                appendClonedMapTable(fileActions, cal, baseIdx, map, pt.copies[static_cast<std::size_t>(map - 2)], baseInspectorByName);
            }
        }
    }

    cal->romFeaturesSignature = sig;
    ++cal->definitionRevision;
    return true;
}

std::optional<double> readDamInitialValue(const FileActions::EcuCalDefStructure &cal, int *tableIndexOut) {
    if (tableIndexOut) *tableIndexOut = -1;
    const int limit = cal.baseMapCount >= 0 ? cal.baseMapCount : cal.NameList.size();
    for (int i = 0; i < limit && i < cal.NameList.size(); ++i) {
        if (cal.NameList.at(i) != QStringLiteral("DAM Initial Value")) continue;
        if (tableIndexOut) *tableIndexOut = i;
        bool ok = false;
        const std::uint32_t addr = cal.AddressList.value(i).toUInt(&ok, 16);
        if (!ok) return std::nullopt;
        const QString storage = cal.StorageTypeList.value(i);
        if (storage == QStringLiteral("uint8") && addr + 1u <= static_cast<std::uint32_t>(cal.FullRomData.size())) {
            return static_cast<unsigned char>(cal.FullRomData.at(static_cast<int>(addr))) / 16.0;
        }
        if (storage == QStringLiteral("float") && addr + 4u <= static_cast<std::uint32_t>(cal.FullRomData.size())) {
            const std::uint32_t bits =
                (static_cast<std::uint32_t>(static_cast<unsigned char>(cal.FullRomData.at(static_cast<int>(addr)))) << 24) |
                (static_cast<std::uint32_t>(static_cast<unsigned char>(cal.FullRomData.at(static_cast<int>(addr + 1)))) << 16) |
                (static_cast<std::uint32_t>(static_cast<unsigned char>(cal.FullRomData.at(static_cast<int>(addr + 2)))) << 8) |
                static_cast<std::uint32_t>(static_cast<unsigned char>(cal.FullRomData.at(static_cast<int>(addr + 3))));
            float f = 0.0f;
            std::memcpy(&f, &bits, sizeof(f));
            return static_cast<double>(f);
        }
        return std::nullopt;
    }
    return std::nullopt;
}

} // namespace rom_features_qt
