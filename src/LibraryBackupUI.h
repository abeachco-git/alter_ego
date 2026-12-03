#pragma once

// Synchronous render-thread operations owned by the runtime coordinator.
// The view owns its modal state, package preview and Windows file picker;
// it never stores these callbacks or borrows mutable owner state.
struct LibraryBackupRuntime {
    bool (*draftOpen)();
    bool (*savePreferences)();
    bool (*saveActivity)();
    void (*restoreCurrentState)(bool librarySelected, bool otherSelected);
};

void BeginLibraryBackupExport();
void BeginLibraryBackupImport();
void RenderLibraryBackupUI(const LibraryBackupRuntime& runtime);
