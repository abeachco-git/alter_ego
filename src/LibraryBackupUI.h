#pragma once
// Unified Library > Backup / Restore. Keep collection navigation separate from
// import/export controls; the same dialog is available from Builds and Fashion.
#include "LibraryBackup.h"
#include <commdlg.h>
#include <cstdio>
#include <ctime>
#include <string>

struct LibraryBackupUIState {
    bool openExport = false;
    bool openRestore = false;
    bool exportBuilds = true;
    bool exportFashion = true;
    bool exportOther = true;
    bool exportZip = false;
    bool importBuilds = false;
    bool importFashion = false;
    bool importOther = false;
    bool replace = false;
    bool replaceAcknowledged = false;
    bool previewDirty = true;
    std::string importedPath;
    std::string error;
    std::string lastRecovery;
    AlterEgo::Backup::Package package;
    AlterEgo::Backup::Plan preview;
};
static LibraryBackupUIState g_LibraryBackupUI;

static unsigned LibraryBackupExportMask() {
    unsigned mask = 0;
    if (g_LibraryBackupUI.exportBuilds) mask |= AlterEgo::Backup::Builds;
    if (g_LibraryBackupUI.exportFashion) mask |= AlterEgo::Backup::Fashion;
    if (g_LibraryBackupUI.exportOther) mask |= AlterEgo::Backup::Other;
    return mask;
}
static unsigned LibraryBackupImportMask() {
    unsigned mask = 0;
    if (g_LibraryBackupUI.importBuilds) mask |= AlterEgo::Backup::Builds;
    if (g_LibraryBackupUI.importFashion) mask |= AlterEgo::Backup::Fashion;
    if (g_LibraryBackupUI.importOther) mask |= AlterEgo::Backup::Other;
    return mask;
}
static void LibraryBackupNotify(const std::string& message) {
    if (APIDefs) APIDefs->GUI_SendAlert(message.c_str());
}

static bool LibraryBackupFilePicker(bool save, bool zip, std::string& path) {
    try {
        // The repository and backup APIs use UTF-8 paths, not the Windows ANSI code page.
        wchar_t file[MAX_PATH] = {};
        const auto initial=std::filesystem::u8path(path).wstring();
        if(initial.size()>=MAX_PATH)throw std::runtime_error("Backup filename too long.");
        std::copy(initial.begin(),initial.end(),file);
        OPENFILENAMEW dialog = {};
        dialog.lStructSize = sizeof(dialog);
        dialog.lpstrFile = file;
        dialog.nMaxFile = MAX_PATH;
        dialog.lpstrTitle = save ? L"Export Alter Ego Data" : L"Import Alter Ego Data";
        if (save) {
            dialog.lpstrFilter = zip ?
                L"ZIP archive\0*.zip\0All files\0*.*\0" :
                L"JSON file\0*.json\0All files\0*.*\0";
            dialog.lpstrDefExt = zip ? L"zip" : L"json";
            dialog.Flags = OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST;
            if(GetSaveFileNameW(&dialog)!=TRUE)return false;
        }else{
            dialog.lpstrFilter = L"Alter Ego backups\0*.zip;*.json\0ZIP archive\0*.zip\0JSON files\0*.json\0All files\0*.*\0";
            dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
            if(GetOpenFileNameW(&dialog)!=TRUE)return false;
        }
        path=std::filesystem::path(file).u8string();
        return true;
    }catch(const std::exception& e){
        LibraryBackupNotify(std::string("Backup filename unavailable: ")+e.what());
        return false;
    }
}

static void LibraryBackupRestoreCurrentState(unsigned selected) {
    // Updating the in-memory state is essential: otherwise normal addon unload
    // can overwrite restored settings, pinned achievements, or login dates.
    if (selected & (AlterEgo::Backup::Builds|AlterEgo::Backup::Fashion)) {
        AlterEgo::GW2API::LoadBuildLibrary();
        if(AlterEgo::RecordSelection::ById(AlterEgo::GW2API::GetSavedBuilds(),g_LibSelectedId)<0)g_LibSelectedId.clear();
        g_EditDraftId.clear();
        g_LibDetailsFetched = false;
    }
    if (selected & (AlterEgo::Backup::Builds|AlterEgo::Backup::Fashion)) {
        g_FashionLibrary.Load(AlterEgo::GW2API::GetDataDirectory());
        if(AlterEgo::RecordSelection::ById(g_FashionLibrary.looks,g_FashionSelectedId)<0)g_FashionSelectedId.clear();
        g_FashionDialog = false;
    }
    if (selected & AlterEgo::Backup::Other) {
        LoadSettings();
        AlterEgo::AutoRefreshPolicy::SetEnabled(g_AutoRefreshEnabled);
        LoadAchTrackerState();
        LoadLegacyLoginHistory();
        MigrateLegacyLoginHistory();
        ImportPortableLoginHistory();
        SyncLoginHistory();
        LoadCharSortConfig();
        RebuildCharDisplayOrder();
        LoadSession();
        ReloadClearUiSettings();
        s_portraitPathCache.clear();
        s_portraitMissing.clear();
        // Custom font files will be fully reloaded when the addon restarts.
    }
}

static bool LibraryBackupApplyImport() {
    auto& ui = g_LibraryBackupUI;
    const unsigned selected = LibraryBackupImportMask();
    if(LibraryDraftOpen()){ui.error="Finish the current Library editor before importing.";return false;}
    const std::string dir = AlterEgo::GW2API::GetDataDirectory();
    ui.error.clear();
    // Do NOT write any current file before Backup::Apply has created a
    // recovery snapshot. Saved builds/fashion are already persisted on edit.
    AlterEgo::Backup::Plan plan;
    if (!AlterEgo::Backup::Prepare(dir, ui.package, selected, ui.replace, plan, ui.error))
        return false;
    std::string recovery;
    if (!AlterEgo::Backup::Apply(dir, plan, recovery, ui.error)) return false;
    ui.lastRecovery = recovery;
    LibraryBackupRestoreCurrentState(selected);
    char summary[280] = {};
    snprintf(summary, sizeof(summary),
        "%s: %zu loadouts, %zu equipment sets, %zu fashion, %zu other files (%zu skipped).",
        ui.replace ? "Restore complete" : "Merge complete",
        plan.buildAdded, plan.equipmentSetAdded, plan.fashionAdded, plan.otherWritten,
        plan.buildSkipped + plan.equipmentSetSkipped + plan.fashionSkipped + plan.otherSkipped);
    LibraryBackupNotify(summary);
    if (selected & AlterEgo::Backup::Other)
        LibraryBackupNotify("Preferences restored. Restart Alter Ego to reload custom fonts.");
    return true;
}

// Global Library menu actions: the dialogs are rendered each frame from the
// main window, not nested inside a particular collection page.
static void BeginLibraryBackupExport() {
    g_LibraryBackupUI.error.clear();
    g_LibraryBackupUI.openExport = true;
}

static void BeginLibraryBackupImport() {
    auto& ui = g_LibraryBackupUI;
    std::string path;
    if (!LibraryBackupFilePicker(false, false, path)) return;
    ui.error.clear();
    if (!AlterEgo::Backup::ReadPackage(path, ui.package, ui.error)) {
        LibraryBackupNotify("Import failed: " + ui.error);
        return;
    }
    ui.importedPath = path;
    ui.lastRecovery.clear();
    const unsigned available = ui.package.available;
    ui.importBuilds = (available & AlterEgo::Backup::Builds) != 0;
    ui.importFashion = (available & AlterEgo::Backup::Fashion) != 0;
    ui.importOther = (available & AlterEgo::Backup::Other) != 0;
    ui.replace = false;
    ui.replaceAcknowledged = false;
    ui.previewDirty = true;
    ui.openRestore = true;
}

static void RenderLibraryBackupUI() {
    auto& ui = g_LibraryBackupUI;
    if (ui.openExport) {
        ImGui::OpenPopup("Export Alter Ego Data##ae_backup");
        ui.openExport = false;
    }
    if (ui.openRestore) {
        ImGui::OpenPopup("Import Alter Ego Data##ae_backup");
        ui.openRestore = false;
    }

    ImGui::SetNextWindowSize(ImVec2(470, 0), ImGuiCond_Appearing);
    if (ImGui::BeginPopupModal("Export Alter Ego Data##ae_backup", nullptr,
        ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("Include in export");
        ImGui::Separator();
        ImGui::Checkbox("Loadout Library (loadouts, equipment sets and components)", &ui.exportBuilds);
        ImGui::Checkbox("Fashion Library (skins, dyes and characters)", &ui.exportFashion);
        ImGui::Checkbox("Other data (preferences, pins and custom assets)", &ui.exportOther);
        const unsigned mask = LibraryBackupExportMask();
        const bool single = (mask == AlterEgo::Backup::Builds ||
                             mask == AlterEgo::Backup::Fashion);
        ImGui::Spacing();
        ImGui::TextUnformatted("Export format");
        if (single) {
            if (ImGui::RadioButton("Portable JSON", !ui.exportZip)) ui.exportZip = false;
            ImGui::SameLine();
            if (ImGui::RadioButton("ZIP archive", ui.exportZip)) ui.exportZip = true;
        } else {
            ImGui::TextDisabled("ZIP archive (multiple files)");
        }
        ImGui::TextDisabled("API caches, account links and keys are excluded; custom portraits and fonts are included.");
        ImGui::Spacing();
        const auto exportAction=AlterEgo::UI::SaveCancel("backup_export",mask!=0,"Export","Choose at least one export collection.",false,ui.error.c_str());
        if(exportAction==AlterEgo::UI::EditAction::Save) {
            const bool zip = !single || ui.exportZip;
            std::string filename="alter_ego_library.json";
            if (zip) {
                char dated[64] = {};
                const std::time_t now = std::time(nullptr);
                std::tm local = *std::localtime(&now);
                std::snprintf(dated, sizeof(dated),
                    "AlterEgo_Backup_%04d%02d%02d.zip",
                    local.tm_year + 1900, local.tm_mon + 1, local.tm_mday);
                filename=dated;
            }
            if (LibraryBackupFilePicker(true, zip, filename)) {
                // Only local preferences need flushing; saved builds and
                // fashion were persisted on every edit. Never overwrite a
                // possibly damaged library file merely to export it.
                ui.error.clear();
                const bool preferencesSaved=!(mask&AlterEgo::Backup::Other)||
                    (SaveSettings()&&SaveSession()&&SaveAchTrackerState()&&SaveCharSortConfig());
                if(!preferencesSaved){
                    ui.error="Could not save current preferences; export cancelled.";
                } else if ((mask & AlterEgo::Backup::Other) && !SaveCharacterActivity(true)) {
                    ui.error = "Could not save current login history; original history retained.";
                } else if (AlterEgo::Backup::Export(
                        AlterEgo::GW2API::GetDataDirectory(), mask, filename, zip, ui.error)) {
                    LibraryBackupNotify(zip ? "Alter Ego ZIP backup exported." :
                                               "Library JSON exported.");
                    ImGui::CloseCurrentPopup();
                }
            }
        }
        if(exportAction==AlterEgo::UI::EditAction::Cancel||AlterEgo::UI::EditorEscape())ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    ImGui::SetNextWindowSize(ImVec2(510, 0), ImGuiCond_Appearing);
    if (ImGui::BeginPopupModal("Import Alter Ego Data##ae_backup", nullptr,
        ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("Import Library");
        ImGui::TextWrapped("File: %s", ui.importedPath.c_str());
        ImGui::Separator();
        ImGui::TextUnformatted("Select collections to restore");
        if (ui.package.available & AlterEgo::Backup::Builds) {
            if (ImGui::Checkbox("Loadout Library##backup_restore", &ui.importBuilds)) {
                ui.previewDirty = true; ui.replaceAcknowledged = false;
            }
            ImGui::SameLine();
            ImGui::TextDisabled("(%zu loadouts, %zu equipment sets)",ui.package.buildCount,ui.package.equipmentSetCount);
        }
        if (ui.package.available & AlterEgo::Backup::Fashion) {
            if (ImGui::Checkbox("Fashion Library##backup_restore", &ui.importFashion)) {
                ui.previewDirty = true; ui.replaceAcknowledged = false;
            }
            ImGui::SameLine();
            ImGui::TextDisabled("(%zu looks)", ui.package.fashionCount);
        }
        if (ui.package.available & AlterEgo::Backup::Other) {
            if (ImGui::Checkbox("Other data / preferences##backup_restore", &ui.importOther)) {
                ui.previewDirty = true; ui.replaceAcknowledged = false;
            }
            ImGui::SameLine();
            ImGui::TextDisabled("(settings, pins, custom assets)");
        }
        ImGui::Spacing();
        ImGui::TextUnformatted("Import behavior");
        if (ImGui::RadioButton("Merge - keep existing entries", !ui.replace)) {
            ui.replace = false; ui.previewDirty = true; ui.replaceAcknowledged = false;
        }
        if (ImGui::RadioButton("Replace selected collections", ui.replace)) {
            ui.replace = true; ui.previewDirty = true; ui.replaceAcknowledged = false;
        }

        const unsigned selected = LibraryBackupImportMask();
        if (selected && ui.previewDirty) {
            ui.error.clear();
            AlterEgo::Backup::Prepare(AlterEgo::GW2API::GetDataDirectory(),
                ui.package, selected, ui.replace, ui.preview, ui.error);
            ui.previewDirty = false;
        }
        if (selected && ui.error.empty()) {
            ImGui::Separator();
            ImGui::Text("Loadouts: %zu import, %zu skip", ui.preview.buildAdded, ui.preview.buildSkipped);
            ImGui::Text("Equipment sets: %zu import, %zu skip",ui.preview.equipmentSetAdded,ui.preview.equipmentSetSkipped);
            ImGui::Text("Fashion: %zu import, %zu skip", ui.preview.fashionAdded, ui.preview.fashionSkipped);
            ImGui::Text("Other files: %zu import, %zu skip", ui.preview.otherWritten, ui.preview.otherSkipped);
            if (ui.preview.fashionSimilar)
                ImGui::TextDisabled("%zu fashion entries resemble existing looks but have different IDs.",
                    ui.preview.fashionSimilar);
        }
        if (!ui.replace)
            ImGui::TextWrapped("Merge keeps existing entries with matching IDs. For other data, existing local files are kept.");
        else {
            ImGui::TextWrapped("Replace overwrites only selected collections and files present in this backup. Linked Fashion dependencies are preserved or included. Login history always keeps newer observations.");
            ImGui::Checkbox("I understand the selected data will be replaced", &ui.replaceAcknowledged);
        }
        ImGui::TextDisabled("Recovery snapshots are saved in Alter Ego's backups/recovery folder.");
        ImGui::Spacing();
        const bool draftOpen=LibraryDraftOpen();
        if(draftOpen)ImGui::TextWrapped("Save or cancel the current Library editor before importing.");
        const bool canRestore=selected&&ui.error.empty()&&!draftOpen&&(!ui.replace||ui.replaceAcknowledged);
        const auto restoreAction=AlterEgo::UI::ActionFooter("backup_import",canRestore,ui.replace?"Replace Selected":"Merge","Cancel",
            ui.replace?AlterEgo::UI::ButtonRole::Destructive:AlterEgo::UI::ButtonRole::Standard,
            draftOpen?"Finish the current editor first.":"Select valid data and acknowledge replacement when applicable.",false,ui.error.c_str());
        if (restoreAction==AlterEgo::UI::EditAction::Save) {
            if (LibraryBackupApplyImport()) {
                ImGui::CloseCurrentPopup();
            }
            ui.previewDirty = true;
        }
        if (restoreAction==AlterEgo::UI::EditAction::Cancel||AlterEgo::UI::EditorEscape()) {
            ImGui::CloseCurrentPopup();
            ui.error.clear();
        }

        if (!ui.lastRecovery.empty() && !ui.error.empty())
            ImGui::TextWrapped("Recovery backup: %s", ui.lastRecovery.c_str());
        ImGui::EndPopup();
    }
}
