#pragma once
#include "imgui.h"
// Shared bounded text measurement and content-child presentation for both pages.
ImVec2 MeasureCompletionText(const char* text);
bool BeginCompletionResults(const char* id);
