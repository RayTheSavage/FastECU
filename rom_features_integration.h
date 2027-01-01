#ifndef FASTECU_ROM_FEATURES_INTEGRATION_H
#define FASTECU_ROM_FEATURES_INTEGRATION_H

#include "file_actions.h"
#include "rom_features_core.h"

#include <QByteArray>
#include <QString>
#include <optional>
#include <vector>

namespace rom_features_qt {

// Returns the lazily-loaded singleton catalog backed by :/rom_features/*.json.
const rom_features::RomFeatureCatalog &catalog();

// Helpers to convert between QByteArray and std::vector<uint8_t>.
std::vector<std::uint8_t> toBytes(const QByteArray &data);
QByteArray fromBytes(const std::vector<std::uint8_t> &bytes);

// Inspects the ROM bytes of an open FastECU document.
rom_features::RomFeatureStatus inspectDocument(const FileActions::EcuCalDefStructure &cal);

// Synchronizes injected feature setting tables and Map 2..N cloned tables in
// `cal` to match `cal.FullRomData`. Returns true if the table list changed
// (caller should rebuild the calibration tree and close stale feature map windows).
bool syncDocumentTables(FileActions *fileActions, FileActions::EcuCalDefStructure *cal);

// Reads the DAM Initial Value from `cal` if present in its loaded definition.
// Returns std::nullopt if the table is not defined or cannot be decoded.
std::optional<double> readDamInitialValue(const FileActions::EcuCalDefStructure &cal, int *tableIndexOut = nullptr);

} // namespace rom_features_qt

#endif // FASTECU_ROM_FEATURES_INTEGRATION_H
