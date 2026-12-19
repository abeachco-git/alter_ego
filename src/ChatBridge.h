#pragma once
#include <string>

namespace AlterEgo::Startup {class Coordinator;}
namespace AlterEgo::ChatBridge {
// The startup coordinator outlives all subscriptions and admitted callbacks.
// Separate entry points preserve the existing host registration order.
void SubscribeChat(const Startup::Coordinator& startup);
void SubscribePie();
void UnsubscribeChat();
void UnsubscribePie();
void AnnounceReady();
// Callback-side admission is atomic; render-side preference is passed by value.
void PublishDetection(bool enabled);
void Drain(const std::string& currentCharacter,bool enabled);
void DiscardPending(); // after callback gate drain
// Render-owned explicit request, using the live rather than selected character.
const char* WhisperSelfUnavailable(const std::string& link);
void QueueWhisperSelf(const std::string& link);
// The host supplies its actual game WndProc window; no class-name lookup.
void ObserveWhisperInput(void* window,unsigned message);
bool ToastActive();
void RenderToast();
struct ToastPosition {float x,y;};
ToastPosition Position();
void SetPosition(ToastPosition position);
void ResetPosition();
}
