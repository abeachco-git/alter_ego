#pragma once
#include <string>

namespace AlterEgo {
// Validate a single native link and live character name; return only the
// recipient command. Keep this chat-transport-specific contract separate
// from the widely consumed stable chat-link protocol declarations.
std::string WhisperSelfRecipientCommand(const std::string& character,const std::string& link);
}
