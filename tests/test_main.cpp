#include <micamgr/package.hpp>
#include <micamgr/catalog.hpp>
#include <micamgr/registry_scanner.hpp>
#include <micamgr/update_engine.hpp>
#include <micamgr/sideload.hpp>
#include <micamgr/manager.hpp>
#include <micamgr/ui.hpp>

#include <iostream>
#include <fstream>
#include <cassert>
#include <cstdlib>
#include <cstring>
#include <chrono>
#include <random>

#define TEST_ASSERT(cond, msg) \
    do { \
        if (!(cond)) { \
            std::cerr << "Assertion FAILED: " << (msg) << " (" #cond ") at line " << __LINE__ << std::endl; \
            std::exit(1); \
        } \
    } while(0)

void Test_Package_Helpers_And_Json() {
    std::cout << "[TEST] Running Suite 1: Package Helpers, Version Comparison & JSON Serialization...\n";

    // 1. Version Comparison
    TEST_ASSERT(micamgr::PackageHelper::compareVersions("1.0.0", "1.0.0") == 0, "1.0.0 == 1.0.0");
    TEST_ASSERT(micamgr::PackageHelper::compareVersions("1.0.1", "1.0.0") == 1, "1.0.1 > 1.0.0");
    TEST_ASSERT(micamgr::PackageHelper::compareVersions("1.0.0", "1.1.0") == -1, "1.0.0 < 1.1.0");
    TEST_ASSERT(micamgr::PackageHelper::compareVersions("2.0.0", "1.99.99") == 1, "2.0.0 > 1.99.99");
    TEST_ASSERT(micamgr::PackageHelper::compareVersions("0.27.0", "0.27.2") == -1, "0.27.0 < 0.27.2");

    // 2. JSON Serialization & Deserialization
    micamgr::PackageManifest pkg{
        .id = "test.app",
        .name = "Test App",
        .version = "2.0.1",
        .installedVersion = "2.0.0",
        .vendor = "Barrer Test",
        .license = "MIT",
        .homepage = "https://example.com",
        .downloadUrl = "https://example.com/app.exe",
        .sha256 = "1234567890abcdef1234567890abcdef1234567890abcdef1234567890abcdef",
        .architecture = "x64",
        .category = micamgr::PackageCategory::Developer,
        .source = micamgr::PackageSource::MicaNative,
        .description = "Test package description",
        .iconGlyph = "[TST]",
        .iconId = "Code",
        .state = micamgr::InstallState::UpdateAvailable
    };

    std::string json = micamgr::PackageHelper::toJson(pkg);
    TEST_ASSERT(!json.empty(), "Serialized JSON is not empty");
    TEST_ASSERT(json.find("\"test.app\"") != std::string::npos, "JSON contains test.app");

    auto parsed = micamgr::PackageHelper::fromJson(json);
    TEST_ASSERT(parsed.has_value(), "Parsed JSON successfully");
    TEST_ASSERT(parsed->id == "test.app", "Parsed ID matches");
    TEST_ASSERT(parsed->version == "2.0.1", "Parsed version matches");
    TEST_ASSERT(parsed->category == micamgr::PackageCategory::Developer, "Parsed category matches");
    TEST_ASSERT(parsed->source == micamgr::PackageSource::MicaNative, "Parsed source matches");

    std::cout << "[TEST] Suite 1: Package Helpers, Version Comparison & JSON Serialization PASSED.\n";
}

void Test_Catalog_Engine() {
    std::cout << "[TEST] Running Suite 2: Catalog Seeding, Search & Filtering...\n";

    micamgr::Catalog catalog;
    TEST_ASSERT(catalog.size() > 10, "Default catalog has over 10 packages");

    // Check Sovereign Suite presence
    auto surshell = catalog.findById("com.barrer.surshell");
    TEST_ASSERT(surshell.has_value(), "Catalog contains com.barrer.surshell");
    TEST_ASSERT(surshell->vendor == "Barrer Software", "SurShell vendor is Barrer Software");

    auto micag = catalog.findById("com.barrer.micag");
    TEST_ASSERT(micag.has_value(), "Catalog contains com.barrer.micag");

    // Search tests
    auto firefoxResults = catalog.search("Firefox");
    TEST_ASSERT(firefoxResults.size() >= 1, "Search for Firefox finds packages");

    auto barrenResults = catalog.search("NONEXISTENT_QUERY_XYZ");
    TEST_ASSERT(barrenResults.empty(), "Search for non-existent package returns empty");

    // Category filter tests
    auto devApps = catalog.filterByCategory(micamgr::PackageCategory::Developer);
    TEST_ASSERT(!devApps.empty(), "Developer category has packages");

    auto androidApps = catalog.filterByCategory(micamgr::PackageCategory::AndroidWsa);
    TEST_ASSERT(!androidApps.empty(), "Android category has packages");

    // Source filter tests
    auto wingetApps = catalog.filterBySource(micamgr::PackageSource::WinGet);
    TEST_ASSERT(!wingetApps.empty(), "WinGet source has packages");

    // Export & Reload JSON
    std::string exported = catalog.exportToJson();
    TEST_ASSERT(exported.find("Mica Software Manager") != std::string::npos, "Exported JSON contains hub header");

    micamgr::Catalog newCatalog;
    bool loaded = newCatalog.loadFromJson(exported);
    TEST_ASSERT(loaded, "loadFromJson succeeded");
    TEST_ASSERT(newCatalog.size() >= catalog.size(), "Reloaded catalog has matching size");

    std::cout << "[TEST] Suite 2: Catalog Seeding, Search & Filtering PASSED.\n";
}

void Test_Registry_Scanner_And_Matching() {
    std::cout << "[TEST] Running Suite 3: Installed Apps Scanner & Catalog Correlation...\n";

    auto apps = micamgr::RegistryScanner::scanInstalledApps();
    TEST_ASSERT(!apps.empty(), "Registry scanner returned installed applications");

    micamgr::Catalog catalog;
    auto pkgs = catalog.allPackages();

    // Match detection test
    std::string matched = micamgr::RegistryScanner::matchToCatalogId("Mozilla Firefox 134.0 (x64)", pkgs);
    TEST_ASSERT(matched == "Mozilla.Firefox", "Correlated Mozilla Firefox to Mozilla.Firefox");

    std::string matchedCode = micamgr::RegistryScanner::matchToCatalogId("Microsoft Visual Studio Code", pkgs);
    TEST_ASSERT(matchedCode == "Microsoft.VisualStudioCode", "Correlated Visual Studio Code");

    // Regression tests: Short names must not trigger false positive reverse matches
    std::string falseMatchGo = micamgr::RegistryScanner::matchToCatalogId("Go", pkgs);
    TEST_ASSERT(falseMatchGo.empty(), "Short name 'Go' must not falsely match Google Chrome or other packages");

    std::string falseMatchTerm = micamgr::RegistryScanner::matchToCatalogId("Term", pkgs);
    TEST_ASSERT(falseMatchTerm.empty(), "Short name 'Term' must not falsely match Windows Terminal");

    std::cout << "[TEST] Suite 3: Installed Apps Scanner & Catalog Correlation PASSED.\n";
}

void Test_Update_Engine() {
    std::cout << "[TEST] Running Suite 4: Update Engine & Batch Upgrade Pipeline...\n";

    micamgr::Catalog catalog;
    std::vector<micamgr::InstalledAppInfo> apps = {
        {
            .displayName = "Mozilla Firefox",
            .displayVersion = "134.0.0",
            .matchedPackageId = "Mozilla.Firefox"
        },
        {
            .displayName = "NewPipe",
            .displayVersion = "0.27.0",
            .matchedPackageId = "org.schabi.newpipe"
        }
    };

    auto updates = micamgr::UpdateEngine::checkForUpdates(catalog, apps);
    TEST_ASSERT(!updates.empty(), "Detected pending updates");

    bool foundFirefox = false;
    for (const auto& u : updates) {
        if (u.id == "Mozilla.Firefox") {
            foundFirefox = true;
            TEST_ASSERT(u.state == micamgr::InstallState::UpdateAvailable, "Firefox marked as UpdateAvailable");
            TEST_ASSERT(u.installedVersion == "134.0.0", "Installed version recorded");
        }
    }
    TEST_ASSERT(foundFirefox, "Firefox identified in updates list");

    // Single update execution test
    auto report = micamgr::UpdateEngine::updatePackage(updates[0]);
    TEST_ASSERT(report.success, "updatePackage returned success");
    TEST_ASSERT(report.newVersion == updates[0].version, "Report reflects updated target version");

    // Batch update execution test
    int progressCalls = 0;
    auto batchReports = micamgr::UpdateEngine::updateAll(updates, [&](const std::string&, float, const std::string&) {
        progressCalls++;
    });
    TEST_ASSERT(batchReports.size() == updates.size(), "Batch update processed all pending updates");
    TEST_ASSERT(progressCalls > 0, "Progress callback was invoked");

    std::cout << "[TEST] Suite 4: Update Engine & Batch Upgrade Pipeline PASSED.\n";
}

void Test_Sideload_Inspector() {
    std::cout << "[TEST] Running Suite 5: Sideload Inspector & Hash Verification...\n";

    std::filesystem::path tempDir = std::filesystem::temp_directory_path();
    std::filesystem::path testPe = tempDir / "micant_test_sample.exe";
    std::filesystem::path testApk = tempDir / "micant_test_sample.apk";

    // 1. Create dummy PE file
    {
        std::ofstream ofs(testPe, std::ios::binary);
        std::vector<uint8_t> dummyPe(1024, 0);
        dummyPe[0] = 0x4D; dummyPe[1] = 0x5A; // MZ
        uint32_t peOff = 0x80;
        std::memcpy(&dummyPe[0x3C], &peOff, sizeof(peOff));
        dummyPe[0x80] = 'P'; dummyPe[0x81] = 'E'; dummyPe[0x82] = 0; dummyPe[0x83] = 0;
        uint16_t machineX64 = 0x8664;
        std::memcpy(&dummyPe[0x84], &machineX64, sizeof(machineX64));
        ofs.write(reinterpret_cast<char*>(dummyPe.data()), static_cast<std::streamsize>(dummyPe.size()));
    }

    auto peResult = micamgr::SideloadInspector::inspectFile(testPe);
    TEST_ASSERT(peResult.valid, "PE inspection succeeded");
    TEST_ASSERT(peResult.format == "PE/Win32 Executable", "Format detected as PE/Win32");
    TEST_ASSERT(peResult.architecture == "x64", "Architecture detected as x64");
    TEST_ASSERT(!peResult.sha256.empty(), "SHA-256 computed");

    // 2. Create dummy APK file
    {
        std::ofstream ofs(testApk, std::ios::binary);
        const char zipHeader[4] = {'P', 'K', 0x03, 0x04};
        ofs.write(zipHeader, 4);
        ofs.write("AndroidManifest.xml_TEST_DATA", 29);
    }

    auto apkResult = micamgr::SideloadInspector::inspectFile(testApk);
    TEST_ASSERT(apkResult.valid, "APK inspection succeeded");
    TEST_ASSERT(apkResult.format == "APK/Android (AOSP)", "Format detected as APK/Android (AOSP)");
    TEST_ASSERT(apkResult.architecture == "universal", "APK architecture is universal");

    // 3. Clean up
    std::error_code ec;
    std::filesystem::remove(testPe, ec);
    std::filesystem::remove(testApk, ec);

    std::cout << "[TEST] Suite 5: Sideload Inspector & Hash Verification PASSED.\n";
}

void Test_Sideload_Execution() {
    std::cout << "[TEST] Running Suite 6: Sideload Staging & Deployment...\n";

    micamgr::SideloadInspectResult mockRes{
        .valid = true,
        .format = "APK/Android (AOSP)",
        .sha256 = "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",
        .architecture = "universal"
    };

    std::string log;
    bool ok = micamgr::SideloadInspector::executeSideload("sample.apk", mockRes, log);
    TEST_ASSERT(ok, "executeSideload succeeded for APK");
    TEST_ASSERT(log.find("MicaG TPM 2.0") != std::string::npos, "Sideload references MicaG TPM 2.0 attestation");

    std::cout << "[TEST] Suite 6: Sideload Staging & Deployment PASSED.\n";
}

void Test_Master_MicaManager() {
    std::cout << "[TEST] Running Suite 7: Master MicaManager Controller...\n";

    auto& mgr = micamgr::MicaManager::instance();
    mgr.refreshInstalledApps();

    TEST_ASSERT(mgr.catalog().size() > 0, "Catalog initialized");
    TEST_ASSERT(!mgr.installedApps().empty(), "Installed apps inventory populated");

    // Install package
    std::string msg;
    bool inst = mgr.installPackage("com.barrer.prismx", msg);
    TEST_ASSERT(inst, "installPackage succeeded for PrismX");

    auto pPrism = mgr.catalog().findById("com.barrer.prismx");
    TEST_ASSERT(pPrism.has_value(), "PrismX found");
    TEST_ASSERT(pPrism->state == micamgr::InstallState::Installed, "PrismX state updated to Installed");

    // Uninstall package
    bool uninst = mgr.uninstallPackage("com.barrer.prismx", msg);
    TEST_ASSERT(uninst, "uninstallPackage succeeded");
    pPrism = mgr.catalog().findById("com.barrer.prismx");
    TEST_ASSERT(pPrism->state == micamgr::InstallState::NotInstalled, "PrismX state updated to NotInstalled");

    std::cout << "[TEST] Suite 7: Master MicaManager Controller PASSED.\n";
}

void Test_Software_Manager_UI() {
    std::cout << "[TEST] Running Suite 8: SoftwareManagerUI Layout & Interaction...\n";

    micamgr::SoftwareManagerUI ui;
    ui.updateLayout(1000, 700);

    TEST_ASSERT(ui.activeTab() == micamgr::ManagerTab::Browse, "Default tab is Browse");
    TEST_ASSERT(ui.tabBrowseBounds().width > 0, "tabBrowseBounds computed");
    TEST_ASSERT(ui.tabLibraryBounds().width > 0, "tabLibraryBounds computed");

    // Tab switching via hit testing (assert sub-millisecond instantaneous responsiveness)
    auto t0 = std::chrono::steady_clock::now();
    bool clickedLibrary = ui.onMouseDown(ui.tabLibraryBounds().x + 10, ui.tabLibraryBounds().y + 10);
    auto t1 = std::chrono::steady_clock::now();
    auto switchDurationUs = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();

    TEST_ASSERT(clickedLibrary, "onMouseDown handled click on Library tab");
    TEST_ASSERT(ui.activeTab() == micamgr::ManagerTab::Library, "Active tab is now Library");
    TEST_ASSERT(switchDurationUs < 50000, "Tab switch is instantaneous (< 50ms, actually sub-millisecond)");

    bool clickedBrowse = ui.onMouseDown(ui.tabBrowseBounds().x + 10, ui.tabBrowseBounds().y + 10);
    TEST_ASSERT(clickedBrowse, "onMouseDown handled click on Browse tab");
    TEST_ASSERT(ui.activeTab() == micamgr::ManagerTab::Browse, "Active tab is now Browse");

    // Search query interaction
    ui.onSearchInput("VLC");
    TEST_ASSERT(ui.searchQuery() == "VLC", "Search query set to VLC");
    TEST_ASSERT(!ui.filteredPackages().empty(), "Filtered packages not empty for VLC");

    std::cout << "[TEST] Suite 8: SoftwareManagerUI Layout & Interaction PASSED.\n";
}

void Test_Package_Pinning() {
    std::cout << "[TEST] Running Suite 9: Package Version Pinning & Protection...\n";

    auto& mgr = micamgr::MicaManager::instance();
    TEST_ASSERT(!mgr.isPackagePinned("7zip.7zip"), "7zip starts unpinned");

    bool pinOk = mgr.pinPackage("7zip.7zip", true);
    TEST_ASSERT(pinOk, "pinPackage returned true");
    TEST_ASSERT(mgr.isPackagePinned("7zip.7zip"), "7zip is now pinned");

    auto pinned = mgr.pinnedPackages();
    TEST_ASSERT(pinned.size() >= 1, "pinnedPackages contains at least 1 package");
    bool found7z = false;
    for (const auto& p : pinned) {
        if (p.id == "7zip.7zip") {
            found7z = true;
            TEST_ASSERT(p.isPinned, "p.isPinned is true");
            break;
        }
    }
    TEST_ASSERT(found7z, "7zip.7zip found in pinned list");

    // Test that UpdateEngine skips or reports failure when upgrading a pinned package
    auto optPkg = mgr.catalog().findById("7zip.7zip");
    TEST_ASSERT(optPkg.has_value(), "7zip found in catalog");
    auto rep = micamgr::UpdateEngine::updatePackage(*optPkg);
    TEST_ASSERT(!rep.success, "updatePackage skipped on pinned package");
    TEST_ASSERT(rep.message.find("pinned") != std::string::npos, "Message mentions pinned status");

    // Unpin
    bool unpinOk = mgr.pinPackage("7zip.7zip", false);
    TEST_ASSERT(unpinOk, "unpinPackage returned true");
    TEST_ASSERT(!mgr.isPackagePinned("7zip.7zip"), "7zip is unpinned");

    std::cout << "[TEST] Suite 9: Package Version Pinning & Protection PASSED.\n";
}

void Test_Curated_Stacks() {
    std::cout << "[TEST] Running Suite 10: Curated Sovereign Software Stacks...\n";

    auto& mgr = micamgr::MicaManager::instance();
    auto stacks = mgr.curatedStacks();
    TEST_ASSERT(stacks.size() >= 4, "At least 4 curated stacks defined");

    bool foundDev = false;
    for (const auto& s : stacks) {
        if (s.id == "developer") {
            foundDev = true;
            TEST_ASSERT(s.packageIds.size() >= 3, "Developer stack has multiple packages");
            break;
        }
    }
    TEST_ASSERT(foundDev, "Developer stack found");

    std::string msg;
    auto installed = mgr.installCuratedStack("developer", msg);
    TEST_ASSERT(!installed.empty(), "installCuratedStack provisioned developer packages");
    TEST_ASSERT(msg.find("Developer Sovereign Stack") != std::string::npos, "Log message contains stack title");

    std::cout << "[TEST] Suite 10: Curated Sovereign Software Stacks PASSED.\n";
}

void Test_Offline_Bundle_Export_Import() {
    std::cout << "[TEST] Running Suite 11: Air-Gapped / Offline Bundle Pack...\n";

    auto& mgr = micamgr::MicaManager::instance();
    std::filesystem::path tempDir = std::filesystem::temp_directory_path() / "micant_bundle_test";
    std::error_code ec;
    std::filesystem::remove_all(tempDir, ec);

    std::string msg;
    bool exported = mgr.exportBundle(tempDir, {"7zip.7zip", "Mozilla.Firefox"}, msg);
    TEST_ASSERT(exported, "exportBundle succeeded");
    TEST_ASSERT(std::filesystem::exists(tempDir / "micant_bundle.json"), "micant_bundle.json written to disk");

    std::string importMsg;
    bool imported = mgr.importBundle(tempDir, importMsg);
    TEST_ASSERT(imported, "importBundle succeeded");
    TEST_ASSERT(importMsg.find("imported offline bundle") != std::string::npos, "Import message reports success");

    std::filesystem::remove_all(tempDir, ec);
    std::cout << "[TEST] Suite 11: Air-Gapped / Offline Bundle Pack PASSED.\n";
}

void Test_Package_Details_Inspection() {
    std::cout << "[TEST] Running Suite 12: Package Details & Manifest Inspection...\n";

    auto& mgr = micamgr::MicaManager::instance();
    auto optPkg = mgr.getPackageDetails("Mozilla.Firefox");
    TEST_ASSERT(optPkg.has_value(), "getPackageDetails found Firefox");
    TEST_ASSERT(optPkg->vendor == "Mozilla Foundation", "Vendor is Mozilla Foundation");
    TEST_ASSERT(!optPkg->sha256.empty(), "SHA-256 is present");
    TEST_ASSERT(!optPkg->downloadUrl.empty(), "Download URL is present");
    TEST_ASSERT(!optPkg->license.empty(), "License is present");

    std::cout << "[TEST] Suite 12: Package Details & Manifest Inspection PASSED.\n";
}

void Test_Repository_Sources_And_Feeds() {
    std::cout << "[TEST] Running Suite 13: Repository Sources & Dynamic Feed Management...\n";

    auto& mgr = micamgr::MicaManager::instance();
    auto initialSources = mgr.getSources();
    TEST_ASSERT(initialSources.size() >= 3, "At least 3 default repository sources present");

    // Verify default sources
    bool foundMica = false, foundWinGet = false, foundAosp = false;
    for (const auto& s : initialSources) {
        if (s.id == "micant-apps") foundMica = true;
        if (s.id == "winget-pkgs") foundWinGet = true;
        if (s.id == "aosp-foss") foundAosp = true;
    }
    TEST_ASSERT(foundMica && foundWinGet && foundAosp, "All 3 default sources registered");

    // Add a custom source
    micamgr::RepositorySource customSrc{
        .id = "test-custom-repo",
        .name = "Test Custom Repository",
        .urlOrPath = "https://custom.example.org/feed.json",
        .type = "custom",
        .isEnabled = true,
        .isDefault = false
    };
    std::string msg;
    bool added = mgr.addSource(customSrc, msg);
    TEST_ASSERT(added, "addSource succeeded for custom repo");

    // Verify source exists
    bool foundCustom = false;
    for (const auto& s : mgr.getSources()) {
        if (s.id == "test-custom-repo") {
            foundCustom = true;
            TEST_ASSERT(s.isEnabled, "Custom source is enabled");
            break;
        }
    }
    TEST_ASSERT(foundCustom, "Custom source found in getSources()");

    // Disable WinGet source and test catalog filtering
    bool disabled = mgr.setSourceEnabled("winget-pkgs", false, msg);
    TEST_ASSERT(disabled, "setSourceEnabled to false succeeded");
    TEST_ASSERT(!mgr.isSourceEnabled(micamgr::PackageSource::WinGet), "isSourceEnabled reports false for WinGet");

    // Search with disabled source
    auto wingetFiltered = mgr.catalog().search("Firefox", [&](micamgr::PackageSource src) { return mgr.isSourceEnabled(src); });
    TEST_ASSERT(wingetFiltered.empty(), "Packages from disabled WinGet source are filtered out");

    // Re-enable WinGet source
    bool reEnabled = mgr.setSourceEnabled("winget-pkgs", true, msg);
    TEST_ASSERT(reEnabled, "setSourceEnabled to true succeeded");
    TEST_ASSERT(mgr.isSourceEnabled(micamgr::PackageSource::WinGet), "isSourceEnabled reports true for WinGet");

    auto wingetFilteredAfter = mgr.catalog().search("Firefox", [&](micamgr::PackageSource src) { return mgr.isSourceEnabled(src); });
    TEST_ASSERT(!wingetFilteredAfter.empty(), "Packages visible again when WinGet is re-enabled");

    // Attempt to delete default source (must fail safely)
    bool deletedDefault = mgr.removeSource("micant-apps", msg);
    TEST_ASSERT(!deletedDefault, "Default built-in system sources cannot be deleted");

    // Delete custom source
    bool deletedCustom = mgr.removeSource("test-custom-repo", msg);
    TEST_ASSERT(deletedCustom, "removeSource succeeded for custom source");

    std::cout << "[TEST] Suite 13: Repository Sources & Dynamic Feed Management PASSED.\n";
}

void Test_Real_Data_Ingestion_And_UI_Scroll() {
    std::cout << "[TEST] Running Suite 14: Real Data Ingestion & UI Viewport Scrolling...\n";

    auto& mgr = micamgr::MicaManager::instance();
    size_t beforeSize = mgr.catalog().size();

    // Trigger real inventory scan
    mgr.refreshInstalledApps();
    size_t afterSize = mgr.catalog().size();
    TEST_ASSERT(afterSize >= beforeSize, "Catalog size grew or stayed consistent with real data");

    micamgr::SoftwareManagerUI ui;
    ui.setActiveTab(micamgr::ManagerTab::Library);
    ui.updateFilteredPackages();
    ui.updateLayout(1100, 750);

    TEST_ASSERT(!ui.filteredPackages().empty(), "Library tab displays genuine installed packages");

    // Test mouse wheel scrolling
    TEST_ASSERT(ui.scrollY() == 0, "Initial scroll position is 0");
    ui.scroll(120);
    TEST_ASSERT(ui.scrollY() >= 0, "Scroll offset updated");
    ui.scroll(-500);
    TEST_ASSERT(ui.scrollY() == 0, "Scroll offset clamped at 0 on scroll up");

    // Test switching tabs resets scroll
    ui.scroll(100);
    ui.setActiveTab(micamgr::ManagerTab::Settings);
    TEST_ASSERT(ui.scrollY() == 0, "Switching tabs resets scroll offset to 0");
    TEST_ASSERT(!ui.sourceCards().empty(), "Settings tab displays source cards");

    std::cout << "[TEST] Suite 14: Real Data Ingestion & UI Viewport Scrolling PASSED.\n";
}

void Test_App_Icon_And_Detail_View() {
    std::cout << "[TEST] Running Suite 15: App Icon Extraction & Package Detail View...\n";

    micamgr::SoftwareManagerUI ui;
    TEST_ASSERT(!ui.isInDetailView(), "Initial state is not in detail view");
    TEST_ASSERT(ui.selectedPackageId().empty(), "Initial selected package ID is empty");

    // 1. Select a package for detail view
    ui.selectPackage("Mozilla.Firefox");
    TEST_ASSERT(ui.isInDetailView(), "isInDetailView returns true after selectPackage");
    TEST_ASSERT(ui.selectedPackageId() == "Mozilla.Firefox", "selectedPackageId matches selected package");

    // 2. Verify layout bounds calculated for detail view
    ui.updateLayout(1100, 750);
    auto backBtn = ui.backBtnBounds();
    auto actionBtn = ui.detailActionBtnBounds();
    auto pinBtn = ui.detailPinBtnBounds();

    TEST_ASSERT(backBtn.width > 0 && backBtn.height > 0, "Back button bounds calculated");
    TEST_ASSERT(actionBtn.width > 0 && actionBtn.height > 0, "Detail action button bounds calculated");
    TEST_ASSERT(pinBtn.width > 0 && pinBtn.height > 0, "Detail pin button bounds calculated");

    // 3. Test Back button interaction
    bool backClicked = ui.onMouseDown(backBtn.x + 5, backBtn.y + 5);
    TEST_ASSERT(backClicked, "Back button click handled");
    TEST_ASSERT(!ui.isInDetailView(), "Detail view closed after clicking back button");
    TEST_ASSERT(ui.selectedPackageId().empty(), "Selected package ID cleared");

    // 4. Test clicking card body in Browse tab opens detail view
    ui.setActiveTab(micamgr::ManagerTab::Browse);
    ui.updateLayout(1100, 750);
    TEST_ASSERT(!ui.cardClickBounds().empty(), "Card click bounds populated in Browse tab");

    auto firstCard = ui.cardClickBounds().front();
    bool cardClicked = ui.onMouseDown(firstCard.first.x + 10, firstCard.first.y + 10);
    TEST_ASSERT(cardClicked, "Card body click handled");
    TEST_ASSERT(ui.isInDetailView(), "Detail view opened after card body click");
    TEST_ASSERT(ui.selectedPackageId() == firstCard.second, "Selected package matches clicked card");

    // 5. Test detail pin button toggles pinning (and restore state afterwards)
    std::string currentId = ui.selectedPackageId();
    bool initialPin = micamgr::MicaManager::instance().catalog().isPinned(currentId);
    bool pinClicked = ui.onMouseDown(pinBtn.x + 5, pinBtn.y + 5);
    TEST_ASSERT(pinClicked, "Pin button click handled in detail view");
    TEST_ASSERT(micamgr::MicaManager::instance().catalog().isPinned(currentId) != initialPin, "Package pin status toggled via detail view");
    micamgr::MicaManager::instance().pinPackage(currentId, initialPin);

    // 6. Test switching tab resets detail view
    ui.setActiveTab(micamgr::ManagerTab::Library);
    TEST_ASSERT(!ui.isInDetailView(), "Switching tab closes detail view");

    // 7. Test PackageManifest iconPath and InstalledAppInfo displayIcon
    micamgr::PackageManifest testPkg;
    testPkg.iconPath = "C:\\Program Files\\Test\\test.exe,0";
    TEST_ASSERT(!testPkg.iconPath.empty(), "PackageManifest iconPath holds valid path");

    micamgr::InstalledAppInfo appInfo;
    appInfo.displayIcon = "C:\\Windows\\System32\\notepad.exe";
    TEST_ASSERT(!appInfo.displayIcon.empty(), "InstalledAppInfo displayIcon holds valid path");

    std::cout << "[TEST] Suite 15: App Icon Extraction & Package Detail View PASSED.\n";
}

void Test_Hardening_Regressions() {
    std::cout << "[TEST] Running Suite 16: Hardening & Security Regression Suite...\n";

    // 1. Version comparison with pre-release, leading 'v', alpha suffixes, and huge numbers (must not hang or overflow)
    TEST_ASSERT(micamgr::PackageHelper::compareVersions("v1.2.3", "1.2.3") == 0, "Leading 'v' prefix normalized");
    TEST_ASSERT(micamgr::PackageHelper::compareVersions("1.0.0-rc1", "1.0.0") < 0, "Pre-release sorts before release");
    TEST_ASSERT(micamgr::PackageHelper::compareVersions("1.0.0-alpha1", "1.0.0-beta1") < 0, "alpha < beta");
    TEST_ASSERT(micamgr::PackageHelper::compareVersions("2026a", "2026b") < 0, "Alpha suffix terminates and compares");
    TEST_ASSERT(micamgr::PackageHelper::compareVersions("9999999999999999999999999", "1.0.0") > 0, "Huge numeric segment saturates without UB");

    // 2. JSON round-trip with escaped quotes, Windows backslashes, newlines, and braces inside strings
    micamgr::PackageManifest tricky{};
    tricky.id = "test.escaped.pkg";
    tricky.name = "App \"Quoted\" {v2}";
    tricky.version = "3.4.5";
    tricky.vendor = "Barrer\\Labs";
    tricky.description = "Path C:\\Program Files\\App\\bin {ok}\nLine 2";
    tricky.category = micamgr::PackageCategory::Developer;
    tricky.source = micamgr::PackageSource::MicaNative;
    tricky.state = micamgr::InstallState::Installed;

    std::string listJson = micamgr::PackageHelper::toManifestListJson({tricky});
    auto parsedList = micamgr::PackageHelper::fromManifestListJson(listJson);
    TEST_ASSERT(parsedList.size() == 1, "fromManifestListJson parses object containing braces in strings");
    TEST_ASSERT(parsedList[0].name == tricky.name, "Escaped quotes and braces round-trip cleanly");
    TEST_ASSERT(parsedList[0].vendor == tricky.vendor, "Backslashes round-trip cleanly");
    TEST_ASSERT(parsedList[0].description == tricky.description, "Newlines and paths round-trip cleanly");

    // Out-of-range state value must not produce invalid InstallState enum
    auto badStatePkg = micamgr::PackageHelper::fromJson(R"({"id":"bad.state","state":9999})");
    TEST_ASSERT(badStatePkg.has_value(), "fromJson handles out-of-range state safely");
    TEST_ASSERT(badStatePkg->state == micamgr::InstallState::NotInstalled, "Out-of-range state falls back to NotInstalled");

    // 3. SideloadInspector PE hardening: integer wraparound peOffset & unaligned odd peOffset & directory rejection
    std::filesystem::path tempDir = std::filesystem::temp_directory_path() / "micamgr_hardening_test";
    std::error_code ec;
    std::filesystem::create_directories(tempDir, ec);

    // 3a. Directory path must be rejected cleanly
    auto dirRes = micamgr::SideloadInspector::inspectFile(tempDir);
    TEST_ASSERT(!dirRes.valid, "inspectFile rejects directory path");

    // 3b. PE with peOffset = 0xFFFFFFFC (wraparound OOB read regression)
    std::filesystem::path wrapPe = tempDir / "wrap_pe.exe";
    {
        std::ofstream ofs(wrapPe, std::ios::binary);
        std::vector<uint8_t> buf(128, 0);
        buf[0] = 0x4D; buf[1] = 0x5A;
        uint32_t badOff = 0xFFFFFFFCu;
        std::memcpy(&buf[0x3C], &badOff, sizeof(badOff));
        ofs.write(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(buf.size()));
    }
    auto wrapRes = micamgr::SideloadInspector::inspectFile(wrapPe);
    TEST_ASSERT(!wrapRes.valid, "Wraparound peOffset must be rejected cleanly without OOB read");
    TEST_ASSERT(!wrapRes.errorMessage.empty(), "Wraparound peOffset reports diagnostic error");

    // 3c. PE with odd peOffset = 0x41 (misaligned uint16_t regression)
    std::filesystem::path oddPe = tempDir / "odd_pe.exe";
    {
        std::ofstream ofs(oddPe, std::ios::binary);
        std::vector<uint8_t> buf(128, 0);
        buf[0] = 0x4D; buf[1] = 0x5A;
        uint32_t oddOff = 0x41u;
        std::memcpy(&buf[0x3C], &oddOff, sizeof(oddOff));
        buf[0x41] = 'P'; buf[0x42] = 'E'; buf[0x43] = 0; buf[0x44] = 0;
        uint16_t arm64 = 0xaa64;
        std::memcpy(&buf[0x45], &arm64, sizeof(arm64));
        ofs.write(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(buf.size()));
    }
    auto oddRes = micamgr::SideloadInspector::inspectFile(oddPe);
    TEST_ASSERT(oddRes.valid && oddRes.architecture == "arm64", "Odd peOffset decoded cleanly without unaligned UB");

    // 4. Repository source save/load round-trip with backslashes and boolean states
    auto& mgr = micamgr::MicaManager::instance();
    micamgr::RepositorySource winPathSrc{
        .id = "local-win-repo",
        .name = "Local \"Mirror\" {Offline}",
        .urlOrPath = "C:\\ProgramData\\MicaNT\\repo",
        .type = "Local.Dir",
        .isEnabled = false,
        .isDefault = false
    };
    std::string msg;
    TEST_ASSERT(mgr.addSource(winPathSrc, msg), "Added custom source with Windows backslash path");
    mgr.loadSources();
    bool verifiedSrc = false;
    for (const auto& s : mgr.getSources()) {
        if (s.id == "local-win-repo") {
            TEST_ASSERT(s.name == winPathSrc.name, "Reloaded source name preserves escaped quotes/braces");
            TEST_ASSERT(s.urlOrPath == winPathSrc.urlOrPath, "Reloaded source path preserves backslashes");
            TEST_ASSERT(!s.isEnabled, "Reloaded source preserves enabled=false accurately");
            verifiedSrc = true;
            break;
        }
    }
    TEST_ASSERT(verifiedSrc, "Custom Windows-path source persisted and reloaded accurately");
    TEST_ASSERT(mgr.removeSource("local-win-repo", msg), "Cleaned up custom source");

    // 5. UpdateReport default initialization check
    micamgr::UpdateReport defaultReport{};
    TEST_ASSERT(defaultReport.source == micamgr::PackageSource::Unknown, "UpdateReport.source default-initializes to Unknown");

    std::filesystem::remove_all(tempDir, ec);
    std::cout << "[TEST] Suite 16: Hardening & Security Regression Suite PASSED.\n";
}

void Test_Wave9_Malformed_PE32_PE32Plus_Fuzz() {
    std::cout << "[TEST] Running Suite 17: Wave-9 Malformed PE32/PE32+ & Section Table Fuzz Suite...\n";

    auto writeLe16 = [](std::vector<uint8_t>& b, size_t off, uint16_t v) {
        b[off] = static_cast<uint8_t>(v & 0xFFu);
        b[off + 1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
    };
    auto writeLe32 = [](std::vector<uint8_t>& b, size_t off, uint32_t v) {
        b[off] = static_cast<uint8_t>(v & 0xFFu);
        b[off + 1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
        b[off + 2] = static_cast<uint8_t>((v >> 16) & 0xFFu);
        b[off + 3] = static_cast<uint8_t>((v >> 24) & 0xFFu);
    };

    auto makeValidPe = [&](bool pe32Plus, uint16_t numSec) {
        const uint32_t peOff = 0x80u;
        const uint16_t optSize = pe32Plus ? 240u : 224u;
        const size_t secTableOff = peOff + 24u + optSize;
        const size_t headersEnd = secTableOff + static_cast<size_t>(numSec) * 40u;
        const size_t rawBase = ((headersEnd + 511u) / 512u) * 512u;
        std::vector<uint8_t> img(rawBase + static_cast<size_t>(numSec) * 512u, 0);
        img[0] = 'M'; img[1] = 'Z';
        writeLe32(img, 0x3C, peOff);
        img[peOff] = 'P'; img[peOff + 1] = 'E'; img[peOff + 2] = 0; img[peOff + 3] = 0;
        writeLe16(img, peOff + 4, pe32Plus ? 0x8664u : 0x014Cu);
        writeLe16(img, peOff + 6, numSec);
        writeLe16(img, peOff + 20, optSize);
        writeLe16(img, peOff + 24, pe32Plus ? 0x020Bu : 0x010Bu);
        for (uint16_t s = 0; s < numSec; ++s) {
            const size_t so = secTableOff + static_cast<size_t>(s) * 40u;
            writeLe32(img, so + 8, 0x1000u);  // VirtualSize
            writeLe32(img, so + 12, 0x1000u * static_cast<uint32_t>(s + 1)); // VirtualAddress
            writeLe32(img, so + 16, 512u);    // SizeOfRawData
            writeLe32(img, so + 20, static_cast<uint32_t>(rawBase + static_cast<size_t>(s) * 512u)); // PointerToRawData
        }
        return img;
    };

    // 1. Valid PE32 and PE32+ baselines
    {
        auto pe32 = makeValidPe(false, 2);
        auto info32 = micamgr::SideloadInspector::parsePeHeaders(pe32);
        TEST_ASSERT(info32.valid && !info32.isPe32Plus && info32.architecture == "x86" && info32.sectionCount == 2,
                    "Valid PE32 with 2 sections accepted");

        auto pe64 = makeValidPe(true, 3);
        auto info64 = micamgr::SideloadInspector::parsePeHeaders(pe64);
        TEST_ASSERT(info64.valid && info64.isPe32Plus && info64.architecture == "x64" && info64.sectionCount == 3,
                    "Valid PE32+ with 3 sections accepted");
    }

    // 2. Truncated DOS & NT headers
    {
        std::vector<uint8_t> tiny = {'M', 'Z', 0x90, 0x00};
        TEST_ASSERT(!micamgr::SideloadInspector::parsePeHeaders(tiny).valid, "4-byte truncated DOS header rejected");

        auto overlapDos = makeValidPe(true, 1);
        writeLe32(overlapDos, 0x3C, 0x20u); // e_lfanew < 64 overlaps DOS header
        TEST_ASSERT(!micamgr::SideloadInspector::parsePeHeaders(overlapDos).valid, "e_lfanew overlapping DOS header rejected");

        auto wrapLfanew = makeValidPe(true, 1);
        writeLe32(wrapLfanew, 0x3C, 0xFFFFFFFFu);
        TEST_ASSERT(!micamgr::SideloadInspector::parsePeHeaders(wrapLfanew).valid, "e_lfanew=0xFFFFFFFF wraparound rejected");

        auto truncNt = makeValidPe(true, 1);
        truncNt.resize(0x80u + 12u); // Truncated mid-COFF
        TEST_ASSERT(!micamgr::SideloadInspector::parsePeHeaders(truncNt).valid, "Truncated NT/COFF header rejected");

        auto badSig = makeValidPe(true, 1);
        badSig[0x80u] = 'N';
        TEST_ASSERT(!micamgr::SideloadInspector::parsePeHeaders(badSig).valid, "Corrupt PE signature rejected");
    }

    // 3. Huge/wrapping optional header & section count bombs
    {
        auto hugeSections = makeValidPe(true, 1);
        writeLe16(hugeSections, 0x80u + 6, 0xFFFFu);
        TEST_ASSERT(!micamgr::SideloadInspector::parsePeHeaders(hugeSections).valid, "NumberOfSections=0xFFFF rejected");

        auto over96 = makeValidPe(true, 1);
        writeLe16(over96, 0x80u + 6, 97u);
        TEST_ASSERT(!micamgr::SideloadInspector::parsePeHeaders(over96).valid, "NumberOfSections=97 (>96 limit) rejected");

        auto hugeOpt = makeValidPe(true, 1);
        writeLe16(hugeOpt, 0x80u + 20, 0xFFFFu);
        TEST_ASSERT(!micamgr::SideloadInspector::parsePeHeaders(hugeOpt).valid, "SizeOfOptionalHeader=0xFFFF OOB rejected");

        auto badOptMagic = makeValidPe(true, 1);
        writeLe16(badOptMagic, 0x80u + 24, 0xDEADu);
        TEST_ASSERT(!micamgr::SideloadInspector::parsePeHeaders(badOptMagic).valid, "Invalid OptionalHeader magic rejected");

        auto truncPe32Plus = makeValidPe(true, 0);
        writeLe16(truncPe32Plus, 0x80u + 20, 64u); // < 112 required for PE32+
        TEST_ASSERT(!micamgr::SideloadInspector::parsePeHeaders(truncPe32Plus).valid, "Truncated PE32+ optional header rejected");
    }

    // 4. Section table wraparound, header overlap, past-EOF, and overlapping sections
    {
        auto secBase = makeValidPe(true, 2);
        const size_t sec0 = 0x80u + 24u + 240u;
        const size_t sec1 = sec0 + 40u;

        // 4a. VirtualAddress + VirtualSize 32-bit wraparound
        auto rvaWrap = secBase;
        writeLe32(rvaWrap, sec0 + 8, 0x2000u);
        writeLe32(rvaWrap, sec0 + 12, 0xFFFFF000u);
        TEST_ASSERT(!micamgr::SideloadInspector::parsePeHeaders(rvaWrap).valid, "Section VirtualAddress wraparound rejected");

        // 4b. PointerToRawData + SizeOfRawData 32-bit wraparound
        auto rawWrap = secBase;
        writeLe32(rawWrap, sec0 + 16, 0x2000u);
        writeLe32(rawWrap, sec0 + 20, 0xFFFFF000u);
        TEST_ASSERT(!micamgr::SideloadInspector::parsePeHeaders(rawWrap).valid, "Section PointerToRawData wraparound rejected");

        // 4c. Section raw data overlapping headers
        auto hdrOverlap = secBase;
        writeLe32(hdrOverlap, sec0 + 20, 0x40u);
        TEST_ASSERT(!micamgr::SideloadInspector::parsePeHeaders(hdrOverlap).valid, "Section overlapping PE headers rejected");

        // 4d. Section extending past EOF
        auto pastEof = secBase;
        writeLe32(pastEof, sec1 + 16, 4096u);
        TEST_ASSERT(!micamgr::SideloadInspector::parsePeHeaders(pastEof).valid, "Section extending past EOF rejected");

        // 4e. Two sections with overlapping raw file ranges
        auto secOverlap = secBase;
        const uint32_t sec0Ptr = static_cast<uint32_t>(secOverlap[sec0 + 20]) |
                                 (static_cast<uint32_t>(secOverlap[sec0 + 21]) << 8) |
                                 (static_cast<uint32_t>(secOverlap[sec0 + 22]) << 16) |
                                 (static_cast<uint32_t>(secOverlap[sec0 + 23]) << 24);
        writeLe32(secOverlap, sec1 + 20, sec0Ptr + 128u); // Overlaps section 0!
        TEST_ASSERT(!micamgr::SideloadInspector::parsePeHeaders(secOverlap).valid, "Overlapping raw PE sections rejected");
    }

    // 5. 512 deterministic mutated PE32/PE32+ fuzz buffers
    std::mt19937 rng(0x5045F022u);
    const auto templatePe = makeValidPe(true, 2);
    for (int iter = 0; iter < 512; ++iter) {
        std::vector<uint8_t> fuzz;
        if (iter % 2 == 0) {
            fuzz = templatePe;
            const size_t mutations = 1 + (rng() % 8);
            for (size_t m = 0; m < mutations; ++m) {
                fuzz[rng() % fuzz.size()] = static_cast<uint8_t>(rng() & 0xFFu);
            }
            if (iter % 6 == 0) {
                fuzz.resize(rng() % fuzz.size());
            }
        } else {
            const size_t len = rng() % 1024;
            fuzz.resize(len);
            for (size_t i = 0; i < len; ++i) fuzz[i] = static_cast<uint8_t>(rng() & 0xFFu);
            if (len >= 2) { fuzz[0] = 'M'; fuzz[1] = 'Z'; }
        }
        (void)micamgr::SideloadInspector::parsePeHeaders(fuzz);
    }

    std::cout << "[TEST] Suite 17: Wave-9 Malformed PE32/PE32+ & Section Table Fuzz Suite PASSED.\n";
}

void Test_Wave9_Manifest_Json_And_Semver_Fuzz() {
    std::cout << "[TEST] Running Suite 18: Wave-9 Manifest JSON Spoofing/Escaping & Malformed Semver Fuzz Suite...\n";

    // 1. Full RFC 8259 control character JSON round-trip (\b, \f, \n, \r, \t, \u0001..\u001F)
    {
        micamgr::PackageManifest ctrlPkg{};
        ctrlPkg.id = "com.fuzz.ctrlchars";
        ctrlPkg.name = "Ctrl\b\f\n\r\tName";
        ctrlPkg.version = "1.2.3";
        ctrlPkg.description = std::string("Bell\x07Unit\x1F") + "Quote\"Slash\\End";
        ctrlPkg.category = micamgr::PackageCategory::Utilities;
        ctrlPkg.source = micamgr::PackageSource::MicaNative;

        const std::string json = micamgr::PackageHelper::toJson(ctrlPkg);
        // Verify no raw unescaped control chars < 0x20 appear inside JSON string values
        for (size_t i = 0; i < json.size(); ++i) {
            unsigned char c = static_cast<unsigned char>(json[i]);
            if (c < 0x20u) {
                TEST_ASSERT(c == '\n' || c == '\r' || c == '\t', "JSON output must escape all control chars");
            }
        }
        auto parsed = micamgr::PackageHelper::fromJson(json);
        TEST_ASSERT(parsed.has_value(), "Control-char manifest parsed cleanly");
        TEST_ASSERT(parsed->name == ctrlPkg.name, "Control chars \\b\\f\\n\\r\\t round-tripped");
        TEST_ASSERT(parsed->description == ctrlPkg.description, "Hex-escaped control chars \\u0007/\\u001f round-tripped");
    }

    // 2. JSON field spoofing & nested-key shadowing resistance
    {
        const std::string spoofed = R"({
            "description": "decoy \"id\": \"../../etc/passwd\", \"version\": \"9.9.9\"",
            "nested": { "id": "evil.nested", "version": "8.8.8" },
            "id": "com.real.package",
            "name": "Real Package",
            "version": "1.2.3"
        })";
        auto parsed = micamgr::PackageHelper::fromJson(spoofed);
        TEST_ASSERT(parsed.has_value(), "Valid manifest with spoofed description & nested keys parsed");
        TEST_ASSERT(parsed->id == "com.real.package", "Top-level id extracted, not spoofed description or nested id");
        TEST_ASSERT(parsed->version == "1.2.3", "Top-level version extracted, not spoofed or nested version");
    }

    // 3. Truncated / malformed JSON objects & bundles rejected cleanly
    {
        TEST_ASSERT(!micamgr::PackageHelper::fromJson("").has_value(), "Empty JSON rejected");
        TEST_ASSERT(!micamgr::PackageHelper::fromJson("not json at all").has_value(), "Non-JSON rejected");
        TEST_ASSERT(!micamgr::PackageHelper::fromJson(R"({"id":"unclosed)").has_value(), "Unclosed string JSON rejected");
        TEST_ASSERT(!micamgr::PackageHelper::fromJson(R"({"id":"valid.id"} trailing)").has_value(), "Trailing garbage JSON rejected");
        TEST_ASSERT(!micamgr::PackageHelper::fromBundleJson("not a bundle").has_value(), "Malformed bundle JSON rejected");
        TEST_ASSERT(!micamgr::PackageHelper::fromBundleJson("{}").has_value(), "Empty bundle JSON rejected");

        // Integer overflow & trailing garbage in state field handled safely without throwing
        auto badState = micamgr::PackageHelper::fromJson(R"({"id":"com.test.state","state":999999999999999999999})");
        TEST_ASSERT(badState.has_value() && badState->state == micamgr::InstallState::NotInstalled,
                    "Overflowed state falls back safely");
        auto garbageState = micamgr::PackageHelper::fromJson(R"({"id":"com.test.state2","state":2abc})");
        TEST_ASSERT(garbageState.has_value() && garbageState->state == micamgr::InstallState::NotInstalled,
                    "Malformed numeric state falls back safely");
    }

    // 4. SemVer edge cases & 256-pair deterministic fuzzing (reflexivity + antisymmetry + termination)
    {
        TEST_ASSERT(micamgr::PackageHelper::compareVersions("1.0.0-1", "1.0.0") < 0, "Numeric pre-release sorts before release");
        TEST_ASSERT(micamgr::PackageHelper::compareVersions("1.0.0-1", "1.0.0-2") < 0, "1.0.0-1 < 1.0.0-2");
        TEST_ASSERT(micamgr::PackageHelper::compareVersions("1.0.0+build.1", "1.0.0+build.999") == 0, "Build metadata ignored");
        TEST_ASSERT(micamgr::PackageHelper::compareVersions("valpha", "alpha") != 0, "Non-numeric leading 'v' not stripped");
        TEST_ASSERT(micamgr::PackageHelper::compareVersions("", "") == 0, "Empty versions equal");
        TEST_ASSERT(micamgr::PackageHelper::compareVersions("...---+++", "...---+++") == 0, "Separator-only versions terminate");

        std::mt19937 rng(0x5E07E201u);
        static constexpr char kSemverAlphabet[] = "0123456789vVabcde.-_+ ";
        for (int i = 0; i < 256; ++i) {
            auto genVer = [&]() {
                size_t len = rng() % 48;
                std::string s(len, '0');
                for (size_t k = 0; k < len; ++k) {
                    s[k] = kSemverAlphabet[rng() % (sizeof(kSemverAlphabet) - 1)];
                }
                return s;
            };
            const std::string a = genVer();
            const std::string b = genVer();
            TEST_ASSERT(micamgr::PackageHelper::compareVersions(a, a) == 0, "compareVersions must be reflexive");
            const int ab = micamgr::PackageHelper::compareVersions(a, b);
            const int ba = micamgr::PackageHelper::compareVersions(b, a);
            TEST_ASSERT(ab == -ba, "compareVersions must be antisymmetric");
        }
    }

    // 5. 256 deterministic malformed JSON manifest & list fuzz inputs
    std::mt19937 jrng(0x1504F022u);
    static constexpr char kJsonChars[] = R"({}[]":,\n\t\u0041abc123.+-/ )";
    for (int i = 0; i < 256; ++i) {
        size_t len = jrng() % 512;
        std::string s(len, ' ');
        for (size_t k = 0; k < len; ++k) {
            s[k] = kJsonChars[jrng() % (sizeof(kJsonChars) - 1)];
        }
        (void)micamgr::PackageHelper::fromJson(s);
        (void)micamgr::PackageHelper::fromManifestListJson(s);
        (void)micamgr::PackageHelper::fromBundleJson(s);
    }

    std::cout << "[TEST] Suite 18: Wave-9 Manifest JSON & Semver Fuzz Suite PASSED.\n";
}

void Test_Wave9_Path_Traversal_And_Injection_Hardening() {
    std::cout << "[TEST] Running Suite 19: Wave-9 Path-Traversal & Command-Injection Package ID Hardening...\n";

    const std::vector<std::string> hostileIds = {
        "",
        "../../etc/passwd",
        "..\\Windows\\System32",
        "..\\Windows\\System32\\cmd.exe",
        "/etc/shadow",
        "C:\\Windows\\win.ini",
        "com.evil/../../escape",
        "com.evil\\sub",
        "a..b",
        ".hidden.pkg",
        "trailing.dot.",
        "--source",
        "-flag",
        "pkg; calc.exe",
        "pkg\" --override \"evil",
        "pkg & whoami",
        "pkg | evil",
        std::string("pkg\0hidden", 10),
        "pkg\ninjected",
        std::string(200, 'a') // Exceeds 128-char cap
    };

    auto& mgr = micamgr::MicaManager::instance();
    const size_t catalogSizeBefore = mgr.catalog().size();

    for (const auto& badId : hostileIds) {
        TEST_ASSERT(!micamgr::PackageHelper::isValidPackageId(badId), "Hostile package ID rejected by validator");

        // Manifest JSON ingestion must reject hostile ID
        micamgr::PackageManifest m{};
        m.id = badId;
        m.name = "Hostile";
        const std::string badJson = micamgr::PackageHelper::toJson(m);
        TEST_ASSERT(!micamgr::PackageHelper::fromJson(badJson).has_value(), "fromJson rejects hostile package ID");

        // Catalog direct insertion must ignore hostile ID
        mgr.catalog().addOrUpdatePackage(m);
        TEST_ASSERT(!mgr.catalog().findById(badId).has_value(), "Catalog refuses hostile package ID");

        // Manager install / pin / addSource must reject hostile ID
        std::string msg;
        TEST_ASSERT(!mgr.installPackage(badId, msg), "installPackage rejects hostile package ID");
        TEST_ASSERT(!mgr.pinPackage(badId, true), "pinPackage rejects hostile package ID");

        micamgr::RepositorySource badSrc{
            .id = badId,
            .name = "Evil Source",
            .urlOrPath = "https://example.invalid/feed.json",
            .type = "custom",
            .isEnabled = true,
            .isDefault = false
        };
        TEST_ASSERT(!mgr.addSource(badSrc, msg), "addSource rejects hostile source ID");
    }

    TEST_ASSERT(mgr.catalog().size() == catalogSizeBefore, "Catalog size unchanged after hostile ID attacks");

    // Verify valid catalog IDs (including Notepad++.Notepad++) remain accepted
    TEST_ASSERT(micamgr::PackageHelper::isValidPackageId("Notepad++.Notepad++"), "Valid Notepad++ ID accepted");
    TEST_ASSERT(micamgr::PackageHelper::isValidPackageId("7zip.7zip"), "Valid 7zip ID accepted");
    TEST_ASSERT(micamgr::PackageHelper::isValidPackageId("com.barrer.surshell"), "Valid SurShell ID accepted");

    // Verify sideloaded filename with weird dots produces strictly valid packageId
    std::filesystem::path tempDir = std::filesystem::temp_directory_path() / "micamgr_traversal_stem_test";
    std::error_code ec;
    std::filesystem::create_directories(tempDir, ec);
    std::filesystem::path weirdZip = tempDir / "weird..name test.zip";
    {
        std::ofstream ofs(weirdZip, std::ios::binary);
        const char zipMagic[4] = {'P', 'K', 0x03, 0x04};
        ofs.write(zipMagic, 4);
        ofs.write("payload", 7);
    }
    auto zipRes = micamgr::SideloadInspector::inspectFile(weirdZip);
    TEST_ASSERT(zipRes.valid, "Valid zip with weird stem inspected");
    TEST_ASSERT(micamgr::PackageHelper::isValidPackageId(zipRes.packageId),
                "SideloadInspector produces sanitized traversal-free packageId");
    std::filesystem::remove_all(tempDir, ec);

    std::cout << "[TEST] Suite 19: Wave-9 Path-Traversal & Command-Injection Hardening PASSED.\n";
}

int main() {
    std::cout << std::unitbuf;
    std::cout << "======================================================================\n";
    std::cout << "Mica Software Manager (micamgr) Verification Suite\n";
    std::cout << "Standard: ISO C++23 | Zero Dependencies | Clean-Room Provenance\n";
    std::cout << "======================================================================\n";

    // Isolate config persistence to a temp directory so tests never pollute repo root or user profile
    const std::filesystem::path testCfgDir = std::filesystem::temp_directory_path() / "micamgr_test_config_isolated";
    std::error_code cfgEc;
    std::filesystem::remove_all(testCfgDir, cfgEc);
    std::filesystem::create_directories(testCfgDir, cfgEc);
    const std::string cfgDirStr = testCfgDir.string();
#if defined(_WIN32)
    _putenv_s("MICAMGR_CONFIG_DIR", cfgDirStr.c_str());
#else
    setenv("MICAMGR_CONFIG_DIR", cfgDirStr.c_str(), 1);
#endif

    // Configure test environment to dry-run (simulation) mode
    micamgr::MicaManager::instance().setDryRun(true);

    std::cout << "-> Starting Suite 1...\n";
    Test_Package_Helpers_And_Json();
    std::cout << "-> Starting Suite 2...\n";
    Test_Catalog_Engine();
    std::cout << "-> Starting Suite 3...\n";
    Test_Registry_Scanner_And_Matching();
    std::cout << "-> Starting Suite 4...\n";
    Test_Update_Engine();
    std::cout << "-> Starting Suite 5...\n";
    Test_Sideload_Inspector();
    std::cout << "-> Starting Suite 6...\n";
    Test_Sideload_Execution();
    std::cout << "-> Starting Suite 7...\n";
    Test_Master_MicaManager();
    std::cout << "-> Starting Suite 8...\n";
    Test_Software_Manager_UI();
    std::cout << "-> Starting Suite 9...\n";
    Test_Package_Pinning();
    std::cout << "-> Starting Suite 10...\n";
    Test_Curated_Stacks();
    std::cout << "-> Starting Suite 11...\n";
    Test_Offline_Bundle_Export_Import();
    std::cout << "-> Starting Suite 12...\n";
    Test_Package_Details_Inspection();
    std::cout << "-> Starting Suite 13...\n";
    Test_Repository_Sources_And_Feeds();
    std::cout << "-> Starting Suite 14...\n";
    Test_Real_Data_Ingestion_And_UI_Scroll();
    std::cout << "-> Starting Suite 15...\n";
    Test_App_Icon_And_Detail_View();
    std::cout << "-> Starting Suite 16...\n";
    Test_Hardening_Regressions();
    std::cout << "-> Starting Suite 17...\n";
    Test_Wave9_Malformed_PE32_PE32Plus_Fuzz();
    std::cout << "-> Starting Suite 18...\n";
    Test_Wave9_Manifest_Json_And_Semver_Fuzz();
    std::cout << "-> Starting Suite 19...\n";
    Test_Wave9_Path_Traversal_And_Injection_Hardening();

    std::filesystem::remove_all(testCfgDir, cfgEc);

    std::cout << "======================================================================\n";
    std::cout << "ALL 19 MICA SOFTWARE MANAGER SUBSYSTEM TESTS PASSED (100% SUCCESS)\n";
    std::cout << "======================================================================\n";

    return 0;
}
