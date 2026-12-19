#pragma once
namespace AlterEgo::ShortcutHost {
// All host calls remain on the existing load / render / drained unload owner.
void LoadTextures();
void UpdateMainShortcut(bool visible,bool alert);
void UpdateInventoryShortcut(bool visible);
void RemoveAllAfterDrain();
}
