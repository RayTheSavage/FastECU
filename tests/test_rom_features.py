#!/usr/bin/env python3
"""Offline verification for 2015-2021 WRX ROM features integration.

Validates:
1. Bundled JSON datasets (schema, WRX-only scope, no Flex Fuel, bounds,
   protected boot/checksum ranges, map-switching layout math).
2. FastECU menu, project, resource, and MainWindow/FileActions wiring.
3. Native C++17 execution of rom_features_core.h (when g++ is available).
"""
from __future__ import annotations

import json
import re
import shutil
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DATA_DIR = ROOT / "rom_features"

WRX_2MB_PREFIXES = ("LF73", "LF75", "LF76", "LF77", "LF78", "LF79", "LF9B", "LF9C")
WRX_25MB_PREFIXES = ("LF9D", "LF9F", "LF9G", "LF9J", "LF9K", "LF9L")


def hex_u(s: str) -> int:
    return int(s, 16)


def rom_size_for_cal(cal_id: str) -> int:
    p4 = cal_id[:4]
    if p4 in WRX_2MB_PREFIXES:
        return 0x200000
    if p4 in WRX_25MB_PREFIXES:
        return 0x280000
    raise AssertionError(f"Unexpected non-WRX calibration id: {cal_id}")


def assert_not_protected(rom_size: int, addr: int, length: int, label: str) -> None:
    assert length >= 0, label
    if length == 0:
        return
    assert addr >= 0x006100, f"{label}: touches boot area ({addr:#x})"
    assert addr + length <= rom_size - 0x20, f"{label}: touches checksum trailer ({addr:#x}+{length:#x})"


def check_json_datasets() -> None:
    expected_files = ("dam-light.json", "launch-control.json", "rolling-launch.json", "map-switching.json")
    for fname in expected_files:
        path = DATA_DIR / fname
        assert path.is_file(), f"Missing {path}"
        data = json.loads(path.read_text(encoding="utf-8"))
        assert "roms" in data and len(data["roms"]) > 0, fname

        seen_cals: set[str] = set()
        for entry in data["roms"]:
            assert "flex" not in entry, f"{fname} must not ship flex fuel"
            assert "withoutFlex" not in entry, f"{fname} must not ship withoutFlex"
            cals = entry["calIds"]
            assert cals, fname
            sizes = {rom_size_for_cal(c) for c in cals}
            assert len(sizes) == 1, f"{fname}: mixed ROM sizes in {cals}"
            rom_size = next(iter(sizes))
            for c in cals:
                assert c not in seen_cals, f"{fname}: duplicate cal {c}"
                seen_cals.add(c)

            prog_start, prog_end = hex_u(entry["program"][0]), hex_u(entry["program"][1])
            assert 0x006100 <= prog_start < prog_end <= rom_size - 0x20
            sha = entry["programSha256"]
            assert re.fullmatch(r"[0-9a-fA-F]{64}", sha), f"{fname}: bad sha256 {sha}"

            start, end = hex_u(entry["start"]), hex_u(entry["end"])
            assert start < end
            assert_not_protected(rom_size, start, end - start, f"{fname}:{cals[0]} region")

            for at_s, blob_s in entry["code"]:
                assert_not_protected(rom_size, hex_u(at_s), len(bytes.fromhex(blob_s)), f"{fname}:{cals[0]} code")
            for call in entry["calls"]:
                at = hex_u(call[0])
                fac = bytes.fromhex(call[1])
                ours = bytes.fromhex(call[2])
                assert len(fac) == len(ours) and len(fac) > 0
                assert_not_protected(rom_size, at, len(ours), f"{fname}:{cals[0]} call")

            if fname == "rolling-launch.json":
                assert "phone" in entry, f"{fname}:{cals[0]} missing phone launch RPM"
            if fname == "map-switching.json":
                is_cvt = "cvt" in entry or "automatic" in entry
                if not is_cvt:
                    assert "phone" in entry, f"{fname}:{cals[0]} manual missing phone launch RPM"
                maps = entry["maps"]
                assert maps in (2, 4), f"{fname}:{cals[0]} unexpected map count {maps}"
                p = hex_u(entry["data"])
                for t in entry["tables"]:
                    size = t[1] * t[2] * t[3]
                    two_axes = t[2] > 1
                    dlen = (16 if two_axes else 8) + 4
                    for _ in range(maps - 1):
                        p = (p + size + 3) & ~3
                    p += len(t[4]) * (maps - 1) * dlen
                assert p == end, f"{fname}:{cals[0]} placed end {p:#x} != {end:#x}"

        print(f"PASS: {fname} ({len(data['roms'])} groups, {len(seen_cals)} WRX calibrations)")


def check_wiring() -> None:
    menu = ET.parse(ROOT / "config/menu.cfg")
    items = menu.findall('.//menu[@name="Tune"]/menuitem[@id="rom_features"]')
    assert len(items) == 1, "Expected one Tune -> rom_features menu item"
    assert items[0].get("checkable") == "false"
    assert items[0].get("toolbar") == "false"

    menu_cpp = (ROOT / "menu_actions.cpp").read_text(encoding="utf-8", errors="replace")
    assert 'if (action == "rom_features")\n        show_rom_features_dialog();' in menu_cpp
    assert "void MainWindow::show_rom_features_dialog()" in menu_cpp

    pro = (ROOT / "FastECU.pro").read_text(encoding="utf-8")
    for token in (
        "rom_features_core.h",
        "rom_features_integration.h",
        "rom_features_integration.cpp",
        "rom_features_dialog.h",
        "rom_features_dialog.cpp",
        "rom_features.qrc",
    ):
        assert token in pro, f"FastECU.pro missing {token}"

    qrc = (ROOT / "rom_features.qrc").read_text(encoding="utf-8")
    for fname in ("dam-light.json", "launch-control.json", "rolling-launch.json", "map-switching.json"):
        assert f"rom_features/{fname}" in qrc, f"rom_features.qrc missing {fname}"

    main_cpp = (ROOT / "mainwindow.cpp").read_text(encoding="utf-8", errors="replace")
    assert "rom_features_qt::syncDocumentTables(fileActions, cal)" in main_cpp
    assert "close_document_feature_maps(index)" in main_cpp
    assert "featureStatus.anyDamaged()" in main_cpp
    assert "featureStatus.anyActive()" in main_cpp
    # Ensure write safety check sits after protocolIndex so lifecycle_test.py slice is unchanged.
    s_start = main_cpp.index("int MainWindow::start_ecu_operations(")
    s_proto = main_cpp.index("    const int protocolIndex", s_start)
    s_guard = main_cpp.index("featureStatus.anyDamaged()", s_start)
    assert s_guard > s_proto, "ROM feature guard must stay after protocolIndex"

    print("PASS: FastECU menu, project, QRC, and MainWindow wiring")


CPP_HARNESS = r'''
#include "rom_features_core.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <sstream>

static std::string readFile(const std::string &path) {
    std::ifstream f(path, std::ios::binary);
    assert(f.good());
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

static std::vector<std::uint8_t> makeSyntheticStock(std::size_t romSize,
                                                    const std::string &calId,
                                                    const rom_features::DamLightProfile *dl,
                                                    const rom_features::LaunchCodeProfile *lc,
                                                    const rom_features::LaunchCodeProfile *rl,
                                                    const rom_features::MapSwitchingProfile *ms) {
    std::vector<std::uint8_t> rom(romSize, 0xFFu);
    std::memcpy(rom.data() + 0x20040, calId.data(), calId.size());

    auto writeCalls = [&](const rom_features::CodeParts &p) {
        for (const auto &c : p.calls) std::memcpy(rom.data() + c.at, c.factory.data(), c.factory.size());
    };
    if (dl) std::memcpy(rom.data() + dl->call.at, dl->call.factory.data(), dl->call.factory.size());
    if (lc) {
        writeCalls(lc->plain);
        rom_features::detail::put16be(rom.data() + lc->revLimitAddr, static_cast<std::uint16_t>(6700.0 / rom_features::kRpmPerCount));
    }
    if (rl) {
        writeCalls(rl->plain);
        if (rl->withPhone) writeCalls(*rl->withPhone);
    }
    if (ms) {
        writeCalls(ms->plain);
        if (ms->withPhone) writeCalls(*ms->withPhone);
        if (ms->withPhoneBefore) writeCalls(*ms->withPhoneBefore);
        for (std::size_t li = 0; li < ms->lookups.size(); ++li) {
            const auto &l = ms->lookups[li];
            for (int k = 0; k < 8; ++k) rom[l.at + k] = static_cast<std::uint8_t>(0x30 + ((li + k) & 0x3F));
        }
        for (std::size_t ti = 0; ti < ms->tables.size(); ++ti) {
            const auto &t = ms->tables[ti];
            for (std::uint32_t k = 0; k < t.size; ++k) {
                rom[t.address + k] = static_cast<std::uint8_t>((ti * 17u + k) & 0xFFu);
            }
            const std::uint32_t ptrOff = rom_features::MapSwitchingProfile::dataPtrOffset(t);
            for (std::size_t di = 0; di < t.descriptors.size(); ++di) {
                const std::uint32_t d = t.descriptors[di];
                rom_features::detail::put32be(rom.data() + d + ptrOff, di == 0 ? t.address : (t.address + 0x100u));
            }
        }
    }
    return rom;
}

int main(int argc, char **argv) {
    assert(argc == 2);
    const std::string dir = argv[1];

    // 1. Verify SHA-256 against NIST vectors.
    const std::uint8_t emptyByte = 0;
    assert(rom_features::detail::sha256Hex(&emptyByte, 0) ==
           "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    const std::uint8_t abc[3] = {'a', 'b', 'c'};
    assert(rom_features::detail::sha256Hex(abc, 3) ==
           "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");

    // 2. Load real bundled JSON catalog.
    rom_features::RomFeatureCatalog cat;
    cat.loadDamLightsJson(readFile(dir + "/dam-light.json"));
    cat.loadLaunchControlJson(readFile(dir + "/launch-control.json"));
    cat.loadRollingLaunchJson(readFile(dir + "/rolling-launch.json"));
    cat.loadMapSwitchingJson(readFile(dir + "/map-switching.json"));
    assert(cat.damLights.size() == 15);
    assert(cat.launchControls.size() == 10);
    assert(cat.rollingLaunches.size() == 10);
    assert(cat.mapSwitchings.size() == 17);

    // 3. Exercise 2020 WRX 2.5 MB manual (LF9G002T) end-to-end with patched synthetic SHA.
    {
        auto testCat = cat;
        auto *dl = const_cast<rom_features::DamLightProfile *>(testCat.damLightFor("LF9G002T"));
        auto *lc = const_cast<rom_features::LaunchCodeProfile *>(testCat.launchControlFor("LF9G002T"));
        auto *rl = const_cast<rom_features::LaunchCodeProfile *>(testCat.rollingLaunchFor("LF9G002T"));
        auto *ms = const_cast<rom_features::MapSwitchingProfile *>(testCat.mapSwitchingFor("LF9G002T"));
        assert(dl && lc && rl && ms);
        auto stock = makeSyntheticStock(rom_features::kWrx25MbSize, "LF9G002T", dl, lc, rl, ms);
        const std::string sha = rom_features::detail::sha256Hex(
            stock.data() + ms->programStart, ms->programEnd - ms->programStart);
        dl->programSha256 = lc->programSha256 = rl->programSha256 = ms->programSha256 = sha;

        assert(rom_features::detectWrxCalId(stock) == "LF9G002T");

        // DAM Light on -> off restores exact factory bytes
        auto withDam = rom_features::setDamLight(testCat, stock, true);
        assert(rom_features::inspectRom(testCat, withDam).damLightState == rom_features::FeatureState::On);
        assert(rom_features::setDamLight(testCat, withDam, false) == stock);

        // Stack Launch Control on top of DAM Light, upgrade to Rolling Launch + Phone RPM, then Map Switching + Phone RPM
        auto withLc = rom_features::setLaunchFeature(testCat, withDam, rom_features::AddedCodeKind::LaunchControl,
                                                     rom_features::LaunchSettings{4200.0, 4800.0}, false);
        auto stLc = rom_features::inspectRom(testCat, withLc);
        assert(stLc.activeAdded == rom_features::AddedCodeKind::LaunchControl);
        assert(stLc.damLightState == rom_features::FeatureState::On);
        assert(std::abs(lc->readLaunch(withLc).rpm - 4200.0) < 1.0);
        assert(lc->readLaunch(withLc).flatFootRpm.has_value());

        auto withRl = rom_features::setLaunchFeature(testCat, withLc, rom_features::AddedCodeKind::RollingLaunch,
                                                     rom_features::LaunchSettings{4300.0, 5000.0}, true);
        auto stRl = rom_features::inspectRom(testCat, withRl);
        assert(stRl.activeAdded == rom_features::AddedCodeKind::RollingLaunch);
        assert(stRl.phoneRpm);
        assert(stRl.damLightState == rom_features::FeatureState::On);

        // Mutual exclusion: Launch Control refused while Rolling Launch is on
        assert(rom_features::whyNotAdded(stRl, rom_features::AddedCodeKind::LaunchControl, withRl).has_value());

        // Upgrade Rolling Launch -> Map Switching (4 maps + rolling + last map + phone RPM)
        auto withMs = rom_features::setMapSwitching(testCat, withRl, true, 4500.0, true, true, true);
        auto stMs = rom_features::inspectRom(testCat, withMs);
        assert(stMs.activeAdded == rom_features::AddedCodeKind::MapSwitching);
        assert(stMs.phoneRpm && !stMs.onePhoneRpm && stMs.mapRollingOn && stMs.startOnLastMap);
        assert(stMs.damLightState == rom_features::FeatureState::On);

        // Modify Map 2 byte, toggle Phone RPM off & back on -> Map 2 byte preserved
        const auto placed = ms->placed();
        const std::uint32_t map2Addr = placed[0].copies[0];
        withMs[map2Addr] ^= 0x5Au;
        const std::uint8_t editedByte = withMs[map2Addr];
        auto msNoPhone = rom_features::setPhoneRpm(testCat, withMs, false);
        assert(!rom_features::inspectRom(testCat, msNoPhone).phoneRpm);
        assert(msNoPhone[map2Addr] == editedByte);
        auto msPhoneAgain = rom_features::setPhoneRpm(testCat, msNoPhone, true);
        assert(rom_features::inspectRom(testCat, msPhoneAgain).phoneRpm);
        assert(msPhoneAgain[map2Addr] == editedByte);

        // Copy Map 2 -> Map 3 and verify
        auto copied = rom_features::copyMap(testCat, msPhoneAgain, 2, 3);
        assert(copied[placed[0].copies[1]] == editedByte);

        // Turn off Map Switching and DAM Light -> exact stock bytes restored!
        auto noMs = rom_features::setMapSwitching(testCat, copied, false);
        auto backToStock = rom_features::setDamLight(testCat, noMs, false);
        assert(backToStock == stock);

        // Corrupting a program byte rejects patching
        auto bad = stock;
        bad[ms->programStart + 10] ^= 0x01u;
        assert(rom_features::whyNotAdded(rom_features::inspectRom(testCat, bad),
                                         rom_features::AddedCodeKind::MapSwitching, bad).has_value());

        // Setting tables: verify 16-byte stride interval math
        rom_features::BoostScalingHint psiHint{true, true, true, "psi gauge", "x", "x"};
        const auto tables = ms->settingTables(psiHint);
        bool sawLaunchRpm = false, sawPedal = false, sawCoolant = false;
        for (const auto &t : tables) {
            if (t.name == "Launch RPM") { sawLaunchRpm = true; assert(t.columns == 4 && t.interval == 8); }
            if (t.name == "Launch and Flat-Foot Pedal") { sawPedal = true; assert(t.columns == 4 && t.interval == 16); }
            if (t.name == "Launch Lowest Coolant Temperature") { sawCoolant = true; assert(t.units == "F" && t.fromByte == "((x/409.6)*1.8)-40"); }
        }
        assert(sawLaunchRpm && sawPedal && sawCoolant);
    }

    // 4. Exercise 2015 WRX 2.0 MB 2-map (LF75200S) round-trip.
    {
        auto testCat = cat;
        auto *dl = const_cast<rom_features::DamLightProfile *>(testCat.damLightFor("LF75200S"));
        auto *lc = const_cast<rom_features::LaunchCodeProfile *>(testCat.launchControlFor("LF75200S"));
        auto *ms = const_cast<rom_features::MapSwitchingProfile *>(testCat.mapSwitchingFor("LF75200S"));
        assert(dl && lc && ms && ms->maps == 2);
        auto stock = makeSyntheticStock(rom_features::kWrx2MbSize, "LF75200S", dl, lc, nullptr, ms);
        const std::string sha = rom_features::detail::sha256Hex(
            stock.data() + ms->programStart, ms->programEnd - ms->programStart);
        dl->programSha256 = ms->programSha256 = sha;

        auto withMs = rom_features::setMapSwitching(testCat, stock, true, 4000.0, false, true, true);
        auto st = rom_features::inspectRom(testCat, withMs);
        assert(st.activeAdded == rom_features::AddedCodeKind::MapSwitching && st.phoneRpm && st.startOnLastMap);
        assert(rom_features::setMapSwitching(testCat, withMs, false) == stock);
    }

    std::cout << "PASS: rom_features_core.h native C++17 unit tests\n";
    return 0;
}
'''


def check_native_cpp() -> None:
    compiler = shutil.which("g++") or shutil.which("clang++")
    if not compiler:
        print("NOT_RUN: g++/clang++ unavailable on this host; native C++17 harness skipped")
        return
    with tempfile.TemporaryDirectory() as tmp:
        d = Path(tmp)
        src = d / "test_rom_features_core.cpp"
        exe = d / ("test_rom_features_core.exe" if sys.platform == "win32" else "test_rom_features_core")
        src.write_text(CPP_HARNESS, encoding="utf-8")
        subprocess.run(
            [compiler, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT), str(src), "-o", str(exe)],
            check=True,
        )
        subprocess.run([str(exe), str(DATA_DIR)], check=True)


if __name__ == "__main__":
    check_json_datasets()
    check_wiring()
    check_native_cpp()
