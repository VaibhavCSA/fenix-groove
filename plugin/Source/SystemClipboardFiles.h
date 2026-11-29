#pragma once

#include <string>

// Returns false where unsupported (macOS/Linux for now) or on failure.
bool copyFileToSystemClipboard(const std::wstring& path);
