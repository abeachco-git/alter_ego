#include "ChatBridge.h"
#include "AddonShared.h"
#include "AddonTheme.h"
#include "BuildInterchange.h"
#include "CallbackLifetime.h"
#include "ChatLink.h"
#include "WhisperSelfValidation.h"
#include "GW2API.h"
#include "LibraryView.h"
#include "StartupCoordinator.h"
#include "UIControls.h"
#include "UiCallbackInbox.h"
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <vector>
#include <chrono>
#include <cstddef>
#include <cstring>
#include <optional>

using AlterEgo::UI::ThemeGuard;
using namespace AlterEgo::LibraryView;
// =========================================================================
// Events: Chat integration — detect build links in game chat
// Struct definitions from jsantorek/GW2-Chat (used by "Events: Chat" addon)
// =========================================================================
#define EV_CHAT_MESSAGE "EV_CHAT:Message"

typedef char* ChatStringUTF8;

typedef struct {
    uint32_t Data1;
    uint16_t Data2;
    uint16_t Data3;
    uint8_t  Data4[8];
} ChatGUID;

typedef struct {
    uint32_t Low;
    uint32_t High;
} ChatTimestamp;

enum ChatMessageType {
    ChatMsg_Error = 0,
    ChatMsg_Guild,
    ChatMsg_GuildMotD,
    ChatMsg_Local,
    ChatMsg_Map,
    ChatMsg_Party,
    ChatMsg_Squad,
    ChatMsg_SquadMessage,
    ChatMsg_SquadBroadcast,
    ChatMsg_TeamPvP,
    ChatMsg_TeamWvW,
    ChatMsg_Whisper,
    ChatMsg_Emote,
    ChatMsg_EmoteCustom
};

enum ChatMetadataFlags {
    ChatFlag_None = 0,
    ChatFlag_Whisper_IsFromMe = 1 << 4,
};

typedef struct {
    ChatGUID       Account;
    ChatStringUTF8 CharacterName;
    ChatStringUTF8 AccountName;
    ChatStringUTF8 Content;
} ChatGenericMessage;

typedef struct {
    ChatTimestamp       DateTime;
    ChatMessageType     Type;
    ChatMetadataFlags   Flags;
    union {
        ChatGenericMessage Whisper;
        ChatGenericMessage Local;
        ChatGenericMessage Map;
        ChatGenericMessage Party;
        ChatGenericMessage Squad;
        ChatStringUTF8     SquadMessage;
        ChatGenericMessage TeamPvP;
        ChatGenericMessage ErrorGeneric;
    };
} EvChatMessage;


static const AlterEgo::Startup::Coordinator* g_Startup=nullptr;
// Build toast notification state
struct BuildToast {
    bool active = false;
    std::string sender;         // Character name of who sent it
    std::string chat_link;      // The [&...] build template link
    std::string ae2_code;       // Full AE2: code if detected (empty = plain chat link)
    std::string profession;     // Decoded profession name
    std::string spec_name;      // Elite spec if available
    std::string channel;        // "Party", "Squad", "Whisper", etc.
    bool has_gear = false;      // True if AE2 with gear data
};
static BuildToast g_BuildToast;
// Toast and settings are render-owned. Callbacks only publish copied input.
static std::atomic<bool> g_ChatDetectionEnabled{true};
struct ChatBuildInput {ChatMessageType type;std::string content,sender;};
static AlterEgo::Callbacks::UiInbox<ChatBuildInput,128> g_ChatBuildInbox;
static AlterEgo::Callbacks::UiInbox<std::string,16> g_PieBuildInbox;
static float g_ToastPosX = -1.0f;        // -1 = auto-center
static float g_ToastPosY = 100.0f;
static bool g_ToastPosInitialized = false;
static bool g_ToastNeedsFocus = false;
static std::atomic<bool> g_ChatAddonConnected{false}; // true once we receive any EV_CHAT:Message
bool ChatAddonConnected(){return g_ChatAddonConnected.load();}

// =========================================================================
// Pie UI inter-addon bridge — presence handshake + explicit build import
// Mirror side of ../pie_ui/src/chat/AlterEgoBridge. When Pie UI is present it
// renders chat build codes as clickable links, so AE suppresses its own
// auto-toast on detection; an explicit click in Pie raises IMPORT_BUILD, which
// AE surfaces as the same toast for confirmation.
// =========================================================================
#define EV_PIE_UI_READY            "EV_PIE_UI_READY"
#define EV_PIE_UI_PING             "EV_PIE_UI_PING"
#define EV_ALTER_EGO_READY         "EV_ALTER_EGO_READY"
#define EV_ALTER_EGO_PING          "EV_ALTER_EGO_PING"
#define EV_ALTER_EGO_IMPORT_BUILD  "EV_ALTER_EGO_IMPORT_BUILD"
// Pie UI generic action: hand it a NUL-terminated "[&...]" chatcode and it
// performs the link's native action on the game thread. For a wardrobe-template
// link that opens the native Wardrobe Template preview window (read-only).
#define EV_PIEUI_OPEN_CHATLINK     "EV_PIEUI_OPEN_CHATLINK"

static std::atomic<bool> g_PieUIPresent{false};

// Ask Pie UI to preview a chatcode natively. No-op if Pie isn't loaded or the
// code is empty. Nexus dispatches synchronously, so c_str() is valid for the
// raise; Pie copies the string immediately.
bool CanPreviewInGame() {
    return APIDefs && APIDefs->Events_Raise && g_PieUIPresent.load();
}
void PieUI_PreviewChatLink(const std::string& chatCode) {
    if (!CanPreviewInGame() || chatCode.empty()) return;
    APIDefs->Events_Raise(EV_PIEUI_OPEN_CHATLINK, (void*)chatCode.c_str());
}



// =========================================================================
// Chat Build Detection — event handler + toast notification
// =========================================================================

static const char* ChatChannelName(ChatMessageType type) {
    switch (type) {
        case ChatMsg_Party:         return "Party";
        case ChatMsg_Squad:         return "Squad";
        case ChatMsg_Whisper:       return "Whisper";
        case ChatMsg_Local:         return "Local";
        case ChatMsg_Map:           return "Map";
        case ChatMsg_Guild:         return "Guild";
        case ChatMsg_TeamPvP:       return "PvP";
        case ChatMsg_TeamWvW:       return "WvW";
        default:                    return "Chat";
    }
}

static void OnEvChatMessage(void* eventArgs) {
    AlterEgo::Callbacks::Gate::Lease callbackLease(AlterEgo::Callbacks::Runtime());
    if (!callbackLease||!g_Startup->CoreActive()) return;
    if (!eventArgs) return;
    g_ChatAddonConnected = true;
    if (!g_ChatDetectionEnabled.load()) return;

    EvChatMessage* msg = (EvChatMessage*)eventArgs;

    // Only process message types that have ChatGenericMessage with Content
    if (msg->Type != ChatMsg_Party && msg->Type != ChatMsg_Squad &&
        msg->Type != ChatMsg_Whisper && msg->Type != ChatMsg_Local &&
        msg->Type != ChatMsg_Map && msg->Type != ChatMsg_Guild &&
        msg->Type != ChatMsg_TeamPvP && msg->Type != ChatMsg_TeamWvW)
        return;

    // Skip our own outgoing whispers
    if (msg->Type == ChatMsg_Whisper && (msg->Flags & ChatFlag_Whisper_IsFromMe))
        return;

    // All GenericMessage types share the same union offset
    ChatGenericMessage* gm = &msg->Whisper;
    if (!gm->Content) return;

    // The host owns eventArgs and all pointers inside it; do not retain them.
    // Chat is short; bound copying before allocating or parsing.
    try {
        auto copy=[](const char* p,size_t limit)->std::string{
            if(!p)return {};
            size_t n=0;while(n<limit && p[n])++n;
            if(n==limit)return {};
            return std::string(p,n);
        };
        auto content=copy(gm->Content,16384);
        if(content.find("AE2:")==std::string::npos&&content.find("[&")==std::string::npos)return;
        auto sender=gm->CharacterName?copy(gm->CharacterName,256):std::string("Unknown");
        g_ChatBuildInbox.Push({msg->Type,std::move(content),std::move(sender)});
    }catch(...){ /* Never unwind into the event dispatcher. */ }
}

static void HandleChatBuildInput(const ChatBuildInput& input,const std::string& currentCharacter,bool enabled) {
    if(!enabled)return;
    const auto& content=input.content;
    const auto& sender=input.sender;
    // Skip our own messages (no toast for builds we posted ourselves)
    if (!currentCharacter.empty() && sender == currentCharacter)
        return;

    // --- Priority 1: Detect AE2: compact build codes (includes gear) ---
    {
        size_t ae2pos = content.find("AE2:");
        if (ae2pos != std::string::npos) {
            // Extract the AE2 code (runs until whitespace or end of string)
            size_t ae2end = content.find_first_of(" \t\n\r", ae2pos);
            std::string ae2code = (ae2end != std::string::npos)
                ? content.substr(ae2pos, ae2end - ae2pos)
                : content.substr(ae2pos);

            // Quick-decode to extract profession info for the toast
            auto ae2data = AlterEgo::ChatLink::Base64Decode(ae2code.substr(4));
            if (ae2data.size() >= 4 && (ae2data[0] == 2 || ae2data[0] == 3)) {
                uint8_t ae2flags = ae2data[1];
                bool ae2hasGear = (ae2flags >> 3) & 1;
                uint8_t linkLen = ae2data[2];
                if (3 + linkLen <= ae2data.size()) {
                    std::vector<uint8_t> linkBytes(ae2data.begin() + 3, ae2data.begin() + 3 + linkLen);
                    std::string b64 = AlterEgo::ChatLink::Base64Encode(linkBytes.data(), linkBytes.size());
                    std::string chatLink = "[&" + b64 + "]";

                    AlterEgo::DecodedBuildLink decoded;
                    if (AlterEgo::ChatLink::DecodeBuild(chatLink, decoded)) {
                        std::string profession = ProfessionFromCode(decoded.profession);
                        if (profession != "Unknown") {
                            std::string specName;
                            for (int i = 2; i >= 0; i--) {
                                if (decoded.specs[i].spec_id != 0) {
                                    const auto si = AlterEgo::GW2API::GetSpecInfo(decoded.specs[i].spec_id);
                                    if (si && si->elite) specName = si->name;
                                    break;
                                }
                            }

                            // Suppress the auto-toast when Pie UI is present — it renders
                            // chat build codes as clickable links and imports explicitly.
                            if (!g_PieUIPresent.load()) {
                                g_BuildToast.active = true;
                                g_BuildToast.sender = sender;
                                g_BuildToast.chat_link = chatLink;
                                g_BuildToast.ae2_code = ae2code;
                                g_BuildToast.profession = profession;
                                g_BuildToast.spec_name = specName;
                                g_BuildToast.channel = ChatChannelName(input.type);
                                g_BuildToast.has_gear = ae2hasGear;
                                g_ToastNeedsFocus = true;
                            }

                            // Pre-fetch palette data so import is instant
                            if (!AlterEgo::GW2API::HasPaletteData(profession)) {
                                AlterEgo::GW2API::FetchProfessionPaletteAsync(profession);
                            }

                            if (APIDefs) {
                                std::string log = "AE2 build detected in " + std::string(ChatChannelName(input.type))
                                    + " from " + sender + ": " + profession;
                                if (!specName.empty()) log += " (" + specName + ")";
                                if (ae2hasGear) log += " [with gear]";
                                APIDefs->Log(LOGL_DEBUG, "AlterEgo", log.c_str());
                            }
                            return; // AE2 found, done
                        }
                    }
                }
            }
        }
    }

    // --- Priority 2: Detect native GW2 build chat links [&...] ---
    {
        size_t pos = 0;
        while ((pos = content.find("[&", pos)) != std::string::npos) {
            size_t end = content.find(']', pos);
            if (end == std::string::npos) break;

            std::string link = content.substr(pos, end - pos + 1);
            // GW2 internal chat format escapes ] as \] — strip the backslash
            size_t bs = link.size() - 2; // position before ]
            if (bs > 0 && link[bs] == '\\') link.erase(bs, 1);
            pos = end + 1;

            auto linkType = AlterEgo::ChatLink::DetectType(link);
            if (linkType != AlterEgo::LINK_BUILD) continue;

            AlterEgo::DecodedBuildLink decoded;
            if (!AlterEgo::ChatLink::DecodeBuild(link, decoded)) continue;

            std::string profession = ProfessionFromCode(decoded.profession);
            if (profession == "Unknown") continue;

            std::string specName;
            for (int i = 2; i >= 0; i--) {
                if (decoded.specs[i].spec_id != 0) {
                    const auto si = AlterEgo::GW2API::GetSpecInfo(decoded.specs[i].spec_id);
                    if (si && si->elite) specName = si->name;
                    break;
                }
            }

            // Suppress the auto-toast when Pie UI is present (see AE2 branch above).
            if (!g_PieUIPresent.load()) {
                g_BuildToast.active = true;
                g_BuildToast.sender = sender;
                g_BuildToast.chat_link = link;
                g_BuildToast.ae2_code.clear();
                g_BuildToast.profession = profession;
                g_BuildToast.spec_name = specName;
                g_BuildToast.channel = ChatChannelName(input.type);
                g_BuildToast.has_gear = false;
                g_ToastNeedsFocus = true;
            }

            // Pre-fetch palette data so import is instant
            if (!AlterEgo::GW2API::HasPaletteData(profession)) {
                AlterEgo::GW2API::FetchProfessionPaletteAsync(profession);
            }

            if (APIDefs) {
                std::string log = "Build link detected in " + std::string(ChatChannelName(input.type))
                                + " from " + sender + ": " + profession;
                if (!specName.empty()) log += " (" + specName + ")";
                APIDefs->Log(LOGL_DEBUG, "AlterEgo", log.c_str());
            }

            break;
        }
    }
}

static void RenderBuildToast() {
    if (!g_BuildToast.active) return;

    ThemeGuard themeGuard;

    namespace UI=AlterEgo::UI;
    const float actionWidth=std::max(UI::ActionButtonWidth("Import to Library"),UI::ActionButtonWidth("Dismiss"));
    const float toastWidth=std::max(1.f,std::min(ImGui::GetIO().DisplaySize.x-24.f,
        std::max(380.f,2.f*actionWidth+36.f)));

    // Position: use saved position, or auto-center horizontally
    ImVec2 displaySize = ImGui::GetIO().DisplaySize;
    float posX = (g_ToastPosX < 0) ? (displaySize.x - toastWidth) * 0.5f : g_ToastPosX;
    float posY = g_ToastPosY;

    if (!g_ToastPosInitialized) {
        ImGui::SetNextWindowPos(ImVec2(posX, posY), ImGuiCond_Always);
        g_ToastPosInitialized = true;
    } else {
        ImGui::SetNextWindowPos(ImVec2(posX, posY), ImGuiCond_Appearing);
    }
    ImGui::SetNextWindowSize(ImVec2(toastWidth, 0), ImGuiCond_Always);
    if (g_ToastNeedsFocus) {
        ImGui::SetNextWindowFocus();
        g_ToastNeedsFocus = false;
    }

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize
        | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_AlwaysAutoResize
        | ImGuiWindowFlags_NoSavedSettings;

    // Gold highlight border for attention
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.90f, 0.75f, 0.25f, 0.90f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 2.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14, 12));

    bool open = true;
    if (AlterEgo::UI::BeginWindow("Build Detected##AE_Toast", &open, flags, AlterEgo::UI::BackgroundRole::Protected)) {
        // Track position for drag-to-reposition
        ImVec2 wp = ImGui::GetWindowPos();
        if (wp.x != posX || wp.y != posY) {
            g_ToastPosX = wp.x;
            g_ToastPosY = wp.y;
        }

        // Header — gold accent bar
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 winPos = ImGui::GetWindowPos();
        ImVec2 winSize = ImGui::GetWindowSize();
        dl->AddRectFilled(
            ImVec2(winPos.x + 1, winPos.y + 1),
            ImVec2(winPos.x + winSize.x - 1, winPos.y + 5),
            IM_COL32(230, 190, 65, 220));

        ImGui::Spacing();

        // Wrap notification text rather than allowing it to leave the window.
        ImGui::PushTextWrapPos(0.f);
        // Title line
        ImGui::TextColored(ImVec4(0.90f, 0.75f, 0.25f, 1.0f), "BUILD SHARED");
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.5f, 0.47f, 0.40f, 1.0f), "via %s", g_BuildToast.channel.c_str());

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        // Sender + profession info (no sender on an explicit Pie UI hand-off)
        if (!g_BuildToast.sender.empty()) {
            ImGui::Text("From:");
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "%s", g_BuildToast.sender.c_str());
        }

        ImGui::Text("Build:");
        ImGui::SameLine();
        if (!g_BuildToast.spec_name.empty()) {
            ImGui::TextColored(ImVec4(0.9f, 0.87f, 0.78f, 1.0f), "%s (%s)",
                g_BuildToast.spec_name.c_str(), g_BuildToast.profession.c_str());
        } else {
            ImGui::TextColored(ImVec4(0.9f, 0.87f, 0.78f, 1.0f), "%s",
                g_BuildToast.profession.c_str());
        }

        if (g_BuildToast.has_gear) {
            ImGui::TextColored(ImVec4(0.35f, 0.82f, 0.35f, 1.0f), "Includes gear, runes & sigils");
        } else {
            ImGui::TextColored(ImVec4(0.5f, 0.47f, 0.40f, 1.0f), "Traits & skills only");
        }

        ImGui::Spacing();
        ImGui::Spacing();

        ImGui::PopTextWrapPos();
        // Action buttons — same measured minimum as the other action footers.
        const float available=std::max(1.f,ImGui::GetContentRegionAvail().x);
        const float half=(available-ImGui::GetStyle().ItemSpacing.x)*.5f;
        const bool sideBySide=half>=UI::ActionButtonWidth("Import to Library")&&half>=UI::ActionButtonWidth("Dismiss");
        const float buttonWidth=sideBySide?half:available;
        const float buttonHeight=std::max(32.f,UI::ActionButtonHeight());
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.45f, 0.18f, 0.90f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.25f, 0.60f, 0.25f, 0.95f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.30f, 0.70f, 0.30f, 1.00f));
        if (AlterEgo::UI::AvailableActionButton("Import to Library",AlterEgo::UI::ButtonRole::Standard,!LibraryDraftOpen(),
                "Finish the current Library editor first.",ImVec2(buttonWidth,buttonHeight))) {
            std::string buildName = g_BuildToast.spec_name.empty()
                ? g_BuildToast.profession
                : g_BuildToast.spec_name;
            if (!g_BuildToast.sender.empty())
                buildName += " (" + g_BuildToast.sender + ")";

            AlterEgo::SavedBuild sb;
            bool imported = false;

            if (!g_BuildToast.ae2_code.empty()) {
                // AE2 import — includes gear data
                std::string ae2err;
                if (ImportBuildFromAE2(g_BuildToast.ae2_code, sb, ae2err)) {
                    sb.name = buildName;
                    imported = SaveImportedBuild(std::move(sb),ae2err)>=0;
                    if (APIDefs) APIDefs->GUI_SendAlert(imported?"Full build imported from chat!":ae2err.c_str());
                } else if (ae2err.find("Loading") != std::string::npos) {
                    // Palette data still loading — don't dismiss, let user retry
                    if (APIDefs) APIDefs->GUI_SendAlert("Loading skill data... click Import again.");
                } else {
                    if (APIDefs) {
                        std::string alertMsg = "AE2 import failed: " + ae2err;
                        APIDefs->GUI_SendAlert(alertMsg.c_str());
                    }
                }
            } else {
                // Plain chat link — traits & skills only
                std::string profession = g_BuildToast.profession;
                if (!profession.empty() && !AlterEgo::GW2API::HasPaletteData(profession)) {
                    AlterEgo::GW2API::FetchProfessionPaletteAsync(profession,true);
                    if (APIDefs) APIDefs->GUI_SendAlert("Loading skill data... click Import again.");
                } else if (DecodeBuildLink(g_BuildToast.chat_link, buildName, AlterEgo::GameMode::PvE, sb)) {
                    std::string error;
                    imported = SaveImportedBuild(std::move(sb),error)>=0;
                    if (APIDefs) APIDefs->GUI_SendAlert(imported?"Build imported from chat!":error.c_str());
                } else {
                    if (APIDefs) APIDefs->GUI_SendAlert("Failed to import build. Try again.");
                }
            }

            if (imported) g_BuildToast.active = false;
        }
        ImGui::PopStyleColor(3);

        if(sideBySide)ImGui::SameLine();

        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.22f, 0.20f, 0.12f, 0.80f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.35f, 0.30f, 0.14f, 0.90f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.45f, 0.38f, 0.16f, 1.00f));
        if (RenderActionButton("Dismiss", ImVec2(buttonWidth, buttonHeight))) {
            g_BuildToast.active = false;
        }
        ImGui::PopStyleColor(3);

        ImGui::Spacing();
    }
    ImGui::End();

    // X button also dismisses
    if (!open) {
        g_BuildToast.active = false;
    }

    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(1);
}

// =========================================================================
// Pie UI bridge handlers
// =========================================================================

// Pie UI announced itself (on its load, or replying to our ping).
static void OnPieUIReady(void* /*eventArgs*/) {
    AlterEgo::Callbacks::Gate::Lease callbackLease(AlterEgo::Callbacks::Runtime());
    if (!callbackLease) return;
    g_PieUIPresent.store(true);
}

// Pie UI (or any addon) is probing for Alter Ego — reply with our presence.
static void OnAlterEgoPing(void* /*eventArgs*/) {
    AlterEgo::Callbacks::Gate::Lease callbackLease(AlterEgo::Callbacks::Runtime());
    if (!callbackLease||!g_Startup->Ready()) return;
    if (APIDefs && APIDefs->Events_Raise)
        APIDefs->Events_Raise(EV_ALTER_EGO_READY, nullptr);
}

// User clicked a build link in Pie UI's chat. Payload is the full "AE2:..." code
// (or a bare "[&...]" build link). Surface it via the build toast for confirmation —
// the toast's Import button does the actual import. Runs on Pie UI's thread (Nexus
// dispatches synchronously), so copy the payload immediately.
static void OnPieImportBuild(void* eventArgs) {
    AlterEgo::Callbacks::Gate::Lease callbackLease(AlterEgo::Callbacks::Runtime());
    if (!callbackLease||!g_Startup->CoreActive()) return;
    if (!eventArgs) return;
    try {
        const auto* p=static_cast<const char*>(eventArgs);
        size_t n=0;while(n<4096 && p[n])++n;
        if(n==0||n==4096)return;
        g_PieBuildInbox.Push(std::string(p,n));
    }catch(...){ /* Never unwind into the event dispatcher. */ }
}

static void HandlePieBuildInput(const std::string& payload) {
    std::string ae2code, chatLink;
    bool hasGear = false;

    if (payload.rfind("AE2:", 0) == 0) {
        ae2code = payload;
        auto ae2data = AlterEgo::ChatLink::Base64Decode(payload.substr(4));
        if (ae2data.size() >= 4 && (ae2data[0] == 2 || ae2data[0] == 3)) {
            uint8_t flags = ae2data[1];
            hasGear = (flags >> 3) & 1;
            uint8_t linkLen = ae2data[2];
            if (3 + (size_t)linkLen <= ae2data.size()) {
                std::vector<uint8_t> linkBytes(ae2data.begin() + 3, ae2data.begin() + 3 + linkLen);
                chatLink = "[&" + AlterEgo::ChatLink::Base64Encode(linkBytes.data(), linkBytes.size()) + "]";
            }
        }
    } else if (payload.rfind("[&", 0) == 0) {
        chatLink = payload;
    } else {
        return; // unrecognized payload
    }
    if (chatLink.empty()) return;

    AlterEgo::DecodedBuildLink decoded;
    if (!AlterEgo::ChatLink::DecodeBuild(chatLink, decoded)) return;

    std::string profession = ProfessionFromCode(decoded.profession);
    if (profession == "Unknown") return;

    std::string specName;
    for (int i = 2; i >= 0; i--) {
        if (decoded.specs[i].spec_id != 0) {
            const auto si = AlterEgo::GW2API::GetSpecInfo(decoded.specs[i].spec_id);
            if (si && si->elite) specName = si->name;
            break;
        }
    }

    {
        g_BuildToast.active = true;
        g_BuildToast.sender.clear();        // no chat sender on an explicit Pie hand-off
        g_BuildToast.chat_link = chatLink;
        g_BuildToast.ae2_code = ae2code;    // empty if a bare [&...] link
        g_BuildToast.profession = profession;
        g_BuildToast.spec_name = specName;
        g_BuildToast.channel = "Pie UI";
        g_BuildToast.has_gear = hasGear;
        g_ToastNeedsFocus = true;
    }

    // Pre-fetch palette data so the import is instant when the user confirms.
    if (!AlterEgo::GW2API::HasPaletteData(profession))
        AlterEgo::GW2API::FetchProfessionPaletteAsync(profession);
}


namespace AlterEgo::ChatBridge {
namespace {
using Clock=std::chrono::steady_clock;
// Public GW2 MumbleLink ABI (Windows UTF-16, fixed-width fields), not an
// executable address. Published contextLength can be 48 even though the
// documented uiState follows it.
struct MumbleChatPrefix {
    uint32_t version,tick;
    float avatar[9];
    uint16_t name[256];
    float camera[9];
    uint16_t identity[256];
    uint32_t contextLength;
    uint8_t serverAddress[28];
    uint32_t mapId,mapType,shardId,instanceId,buildId,uiState;
};
static_assert(offsetof(MumbleChatPrefix,uiState)==1156,"MumbleLink layout");
constexpr uint32_t kGameFocused=1u<<3,kTextboxFocused=1u<<5;
std::atomic<HWND> g_WhisperGameWindow{nullptr};
struct WhisperContext {
    std::string character;
    HWND window=nullptr;
    uint32_t tick=0;
    bool textbox=false;
    bool gameFocused=false;
};
// Nexus's WndProc callback identifies the swap-chain output window.
// Do not infer its identity from a class name or ANSI/Unicode attribute.
// Foreground ownership is checked separately immediately before execution.
std::optional<WhisperContext> ReadWhisperContext(const char*& reason){
    if(!APIDefs||!APIDefs->DataLink_Get){reason="Nexus DataLink is unavailable.";return std::nullopt;}
    const auto* nexus=static_cast<const NexusLinkData_t*>(APIDefs->DataLink_Get(DL_NEXUS_LINK));
    if(!nexus){reason="Nexus gameplay status is unavailable.";return std::nullopt;}
    if(!nexus->IsGameplay){reason="Nexus reports that gameplay is inactive.";return std::nullopt;}
    const auto* mumble=APIDefs->DataLink_Get(DL_MUMBLE_LINK);
    if(!mumble){reason="GW2 MumbleLink text-box status is unavailable.";return std::nullopt;}
    const auto* identity=APIDefs->DataLink_Get(DL_MUMBLE_LINK_IDENTITY);
    if(!identity){reason="Nexus character identity is unavailable.";return std::nullopt;}
    const HWND window=g_WhisperGameWindow.load();
    DWORD pid=0;
    if(!window||!IsWindow(window)||!GetWindowThreadProcessId(window,&pid)||pid!=GetCurrentProcessId()){
        reason="Nexus has not supplied a valid game input window yet.";return std::nullopt;
    }
    MumbleChatPrefix data{};
    bool coherent=false;
    for(int attempt=0;attempt<3;++attempt){
        std::memcpy(&data,mumble,sizeof(data));
        uint32_t tickAfter=0;
        std::memcpy(&tickAfter,static_cast<const unsigned char*>(mumble)+offsetof(MumbleChatPrefix,tick),sizeof(tickAfter));
        if(data.tick==tickAfter){coherent=true;break;}
    }
    if(!coherent){reason="MumbleLink is updating; try again.";return std::nullopt;}
    // GW2's documented context layout and active map are the evidence for
    // these flags; do not impose an undocumented minimum protocol version.
    if(!data.tick||!data.mapId||data.contextLength<48||data.contextLength>256){
        reason="MumbleLink has no valid active-map text-box status.";return std::nullopt;
    }
    char name[20]{};
    std::memcpy(name,identity,sizeof(name)); // Nexus Mumble::Identity::Name
    const auto* end=static_cast<const char*>(std::memchr(name,0,sizeof(name)));
    if(!end||end==name){reason="Nexus has no complete active character name.";return std::nullopt;}
    reason=nullptr;
    return WhisperContext{std::string(name,static_cast<size_t>(end-name)),window,data.tick,
        (data.uiState&kTextboxFocused)!=0,(data.uiState&kGameFocused)!=0};
}
bool WhisperForeground(const WhisperContext& context){
    const HWND foreground=GetForegroundWindow();
    if(foreground==context.window)return true;
    // Accept an in-process overlay/owner window only with independent
    // game-focus evidence. Never send when another process owns foreground.
    if(!foreground)return context.gameFocused;
    DWORD pid=0;
    if(!GetWindowThreadProcessId(foreground,&pid)||pid!=GetCurrentProcessId())return false;
    return GetAncestor(foreground,GA_ROOTOWNER)==GetAncestor(context.window,GA_ROOTOWNER)||context.gameFocused;
}
enum class WhisperPhase {Idle,Queued,Opening,RecipientTyped,RecipientTabbed,MessageTyped,Submitted};
struct WhisperRequest {
    WhisperPhase phase=WhisperPhase::Idle;
    WhisperContext context;
    std::wstring recipientCommand,message;
    uint64_t inputRevision=0;
    Clock::time_point deadline{},readyAfter{};
};
WhisperRequest g_Whisper;
std::atomic<uint64_t> g_WhisperInputRevision{0};
bool InputHeld(){
    // Only on explicit transitions, never during idle rendering.
    for(int key=VK_BACK;key<=VK_OEM_CLEAR;++key)
        if(GetAsyncKeyState(key)&0x8000)return true;
    return (GetAsyncKeyState(VK_LBUTTON)&0x8000)||(GetAsyncKeyState(VK_RBUTTON)&0x8000)||
        (GetAsyncKeyState(VK_MBUTTON)&0x8000);
}
const char* WhisperReason(const std::optional<WhisperContext>& context,const char* contextReason,const std::string& link){
    if(!APIDefs||!APIDefs->GameBinds_IsBound||!APIDefs->GameBinds_InvokeAsync||
       !APIDefs->WndProc_SendToGameOnly)return "Native chat input is unavailable.";
    if(g_Whisper.phase!=WhisperPhase::Idle)return "A whisper is already pending.";
    if(!context)return contextReason?contextReason:"Active gameplay context is unavailable.";
    if(context->textbox)return "Finish or close the active game text box first.";
    if(!APIDefs->GameBinds_IsBound(GB_UiChatCommand))return "Bind Chat Command in GW2 controls first.";
    if(WhisperSelfRecipientCommand(context->character,link).empty())return "A valid native chat link and character are required.";
    return nullptr;
}
void WhisperAlert(const char* reason){
    if(APIDefs&&APIDefs->GUI_SendAlert)APIDefs->GUI_SendAlert(reason);
}
void AbortWhisper(const char* reason){
    g_Whisper={};
    WhisperAlert(reason);
}
void TickWhisper(){
    if(g_Whisper.phase==WhisperPhase::Idle)return;
    const auto now=Clock::now();
    // Submission is already attempted; cleanup is best-effort and must never
    // retry the message or act on a different textbox after user input.
    if(g_Whisper.phase==WhisperPhase::Submitted){
        if(now>=g_Whisper.deadline){g_Whisper={};return;}
        const char* reason=nullptr;
        const auto context=ReadWhisperContext(reason);
        if(!context||!WhisperForeground(*context)||
           context->character!=g_Whisper.context.character||context->window!=g_Whisper.context.window||
           g_WhisperInputRevision.load()!=g_Whisper.inputRevision||InputHeld()||
           !APIDefs->WndProc_SendToGameOnly){g_Whisper={};return;}
        // Only a fresh observation after Enter can authorize Escape. If the
        // game already released focus, leave every other window alone.
        if(context->tick==g_Whisper.context.tick)return;
        if(!context->textbox){g_Whisper={};return;}
        if(now<g_Whisper.readyAfter)return;
        const auto send=APIDefs->WndProc_SendToGameOnly;
        const LPARAM down=static_cast<LPARAM>((MapVirtualKeyW(VK_ESCAPE,MAPVK_VK_TO_VSC)<<16)|1u);
        g_Whisper={};
        send(context->window,WM_KEYDOWN,VK_ESCAPE,down);
        send(context->window,WM_CHAR,static_cast<WPARAM>(0x1b),down);
        send(context->window,WM_KEYUP,VK_ESCAPE,down|static_cast<LPARAM>(0xC0000000u));
        return;
    }
    if(now>=g_Whisper.deadline){AbortWhisper("Whisper Self timed out; no automatic retry.");return;}
    const char* contextReason=nullptr;
    const auto context=ReadWhisperContext(contextReason);
    if(!context){AbortWhisper(contextReason);return;}
    if(!WhisperForeground(*context)){
        AbortWhisper("Whisper Self cancelled: GW2 lost foreground focus.");return;
    }
    if(context->character!=g_Whisper.context.character||context->window!=g_Whisper.context.window||
       g_WhisperInputRevision.load()!=g_Whisper.inputRevision){
        AbortWhisper("Whisper Self cancelled: game focus, character or input changed.");return;
    }
    if(!APIDefs->WndProc_SendToGameOnly||!APIDefs->GameBinds_IsBound||
       !APIDefs->GameBinds_InvokeAsync||!APIDefs->GameBinds_IsBound(GB_UiChatCommand)){
        AbortWhisper("Whisper Self cancelled: chat input is unavailable.");return;
    }
    if(g_Whisper.phase==WhisperPhase::Queued){
        if(context->textbox||InputHeld()){AbortWhisper("Whisper Self cancelled: finish typing or release held keys.");return;}
        // The game command binding opens native chat and supplies the slash.
        // Nexus owns the bounded key press/release, not an addon worker.
        g_Whisper.context.tick=context->tick;
        g_Whisper.phase=WhisperPhase::Opening;
        g_Whisper.readyAfter=now+std::chrono::milliseconds(100);
        APIDefs->GameBinds_InvokeAsync(GB_UiChatCommand,60);
        return;
    }
    // MumbleLink confirms a textbox and fresh game ticks, but does not
    // identify the specific recipient/message field. The native Tab
    // transition is explicitly confirmed by the owner in-game.
    if(!context->textbox){
        if(g_Whisper.phase==WhisperPhase::Opening)return;
        AbortWhisper("Whisper Self cancelled: chat lost focus.");return;
    }
    if(now<g_Whisper.readyAfter||context->tick==g_Whisper.context.tick)return;
    if(InputHeld()||g_WhisperInputRevision.load()!=g_Whisper.inputRevision){
        AbortWhisper("Whisper Self cancelled: input changed; message not submitted.");return;
    }
    const auto send=APIDefs->WndProc_SendToGameOnly;
    auto type=[&](const std::wstring& text,size_t first){
        for(size_t i=first;i<text.size();++i){
            if(g_WhisperInputRevision.load()!=g_Whisper.inputRevision)return false;
            send(context->window,WM_CHAR,static_cast<WPARAM>(text[i]),1);
        }
        return true;
    };
    auto key=[&](WPARAM vk,wchar_t ch){
        const LPARAM down=static_cast<LPARAM>((MapVirtualKeyW(static_cast<UINT>(vk),MAPVK_VK_TO_VSC)<<16)|1u);
        send(context->window,WM_KEYDOWN,vk,down);
        send(context->window,WM_CHAR,static_cast<WPARAM>(ch),down);
        send(context->window,WM_KEYUP,vk,down|static_cast<LPARAM>(0xC0000000u));
    };
    auto advance=[&](WhisperPhase phase,int delay){
        g_Whisper.phase=phase;
        g_Whisper.context.tick=context->tick;
        g_Whisper.readyAfter=Clock::now()+std::chrono::milliseconds(delay);
    };
    switch(g_Whisper.phase){
        case WhisperPhase::Opening:
            // Slash was supplied by the native chat-command binding.
            if(!type(g_Whisper.recipientCommand,1)){
                AbortWhisper("Whisper Self cancelled: input changed; message not submitted.");return;
            }
            advance(WhisperPhase::RecipientTyped,60);
            return;
        case WhisperPhase::RecipientTyped:
            key(VK_TAB,L'\t');
            advance(WhisperPhase::RecipientTabbed,100);
            return;
        case WhisperPhase::RecipientTabbed:
            if(!type(g_Whisper.message,0)){
                AbortWhisper("Whisper Self cancelled: input changed; message not submitted.");return;
            }
            advance(WhisperPhase::MessageTyped,30);
            return;
        case WhisperPhase::MessageTyped:
            // One explicit submission; no retries or claim of server delivery.
            advance(WhisperPhase::Submitted,150);
            g_Whisper.deadline=Clock::now()+std::chrono::milliseconds(750);
            key(VK_RETURN,L'\r');
            return;
        default:return;
    }
}
}
const char* WhisperSelfUnavailable(const std::string& link){
    const char* contextReason=nullptr;
    const auto context=ReadWhisperContext(contextReason);
    return WhisperReason(context,contextReason,link);
}
void QueueWhisperSelf(const std::string& link){
    const char* contextReason=nullptr;
    const auto context=ReadWhisperContext(contextReason);
    if(const auto* reason=WhisperReason(context,contextReason,link)){WhisperAlert(reason);return;}
    const auto command=WhisperSelfRecipientCommand(context->character,link);
    const int length=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,command.data(),static_cast<int>(command.size()),nullptr,0);
    if(length<=0){WhisperAlert("Whisper Self unavailable: invalid character encoding.");return;}
    std::wstring wide(static_cast<size_t>(length),L'\0');
    if(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,command.data(),static_cast<int>(command.size()),wide.data(),length)!=length){
        WhisperAlert("Whisper Self unavailable: invalid character encoding.");return;
    }
    g_Whisper.phase=WhisperPhase::Queued;
    g_Whisper.context=*context;
    g_Whisper.recipientCommand=std::move(wide);
    // Native link validation admits only ASCII base64 and its wrapper.
    g_Whisper.message.assign(link.begin(),link.end());
    g_Whisper.inputRevision=g_WhisperInputRevision.load();
    g_Whisper.deadline=Clock::now()+std::chrono::seconds(2);
}
void ObserveWhisperInput(void* window,unsigned message){
    const auto hwnd=static_cast<HWND>(window);
    if(message==WM_NCDESTROY){
        auto expected=hwnd;
        g_WhisperGameWindow.compare_exchange_strong(expected,nullptr);
        g_WhisperInputRevision.fetch_add(1);
        return;
    }
    if(hwnd&&g_WhisperGameWindow.load()!=hwnd)g_WhisperGameWindow.store(hwnd);
    switch(message){
        case WM_KEYDOWN:case WM_SYSKEYDOWN:case WM_CHAR:case WM_SYSCHAR:
        case WM_LBUTTONDOWN:case WM_RBUTTONDOWN:case WM_MBUTTONDOWN:case WM_XBUTTONDOWN:
        case WM_LBUTTONDBLCLK:case WM_RBUTTONDBLCLK:case WM_MBUTTONDBLCLK:case WM_XBUTTONDBLCLK:
        case WM_MOUSEWHEEL:case WM_MOUSEHWHEEL:case WM_KILLFOCUS:case WM_ACTIVATEAPP:
            g_WhisperInputRevision.fetch_add(1);break;
        default:break;
    }
}
void SubscribeChat(const Startup::Coordinator& startup){
    g_Startup=&startup;
    APIDefs->Events_Subscribe(EV_CHAT_MESSAGE,OnEvChatMessage);
}
void SubscribePie(){
    APIDefs->Events_Subscribe(EV_ALTER_EGO_PING,OnAlterEgoPing);
    APIDefs->Events_Subscribe(EV_ALTER_EGO_IMPORT_BUILD,OnPieImportBuild);
    APIDefs->Events_Subscribe(EV_PIE_UI_READY,OnPieUIReady);
}
void UnsubscribeChat(){APIDefs->Events_Unsubscribe(EV_CHAT_MESSAGE,OnEvChatMessage);}
void UnsubscribePie(){
    APIDefs->Events_Unsubscribe(EV_ALTER_EGO_PING,OnAlterEgoPing);
    APIDefs->Events_Unsubscribe(EV_ALTER_EGO_IMPORT_BUILD,OnPieImportBuild);
    APIDefs->Events_Unsubscribe(EV_PIE_UI_READY,OnPieUIReady);
}
void AnnounceReady(){
    APIDefs->Events_Raise(EV_ALTER_EGO_READY,nullptr);
    APIDefs->Events_Raise(EV_PIE_UI_PING,nullptr);
}
void PublishDetection(bool enabled){g_ChatDetectionEnabled.store(enabled);}
void Drain(const std::string& currentCharacter,bool enabled){
    TickWhisper();
    // Explicit Pie clicks retain precedence over automatic notifications.
    g_ChatBuildInbox.Drain([&](const auto& input){HandleChatBuildInput(input,currentCharacter,enabled);});
    g_PieBuildInbox.Drain([](const auto& input){HandlePieBuildInput(input);});
}
void DiscardPending(){g_Whisper={};g_WhisperGameWindow.store(nullptr);(void)g_ChatBuildInbox.Take();(void)g_PieBuildInbox.Take();}
bool ToastActive(){return g_BuildToast.active;}
void RenderToast(){RenderBuildToast();}
ToastPosition Position(){return {g_ToastPosX,g_ToastPosY};}
void SetPosition(ToastPosition position){g_ToastPosX=position.x;g_ToastPosY=position.y;}
void ResetPosition(){g_ToastPosX=-1.0f;g_ToastPosY=100.0f;g_ToastPosInitialized=false;}
}
