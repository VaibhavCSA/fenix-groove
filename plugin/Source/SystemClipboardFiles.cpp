// Puts a file on the OS clipboard as a *file* (Windows CF_HDROP), the same thing
// Explorer does on Ctrl+C. Apps that accept pasted files (Explorer, the desktop,
// many DAWs' browsers) can then Ctrl+V the .mid. Kept out of the JUCE translation
// units so <windows.h> can't clash with JUCE headers.
#include "SystemClipboardFiles.h"

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shlobj.h>

#include <cstring>

bool copyFileToSystemClipboard(const std::wstring& path) {
    const size_t chars = path.size();
    const SIZE_T bytes = sizeof(DROPFILES) + (chars + 2) * sizeof(wchar_t);  // double-NUL terminated list
    HGLOBAL mem = GlobalAlloc(GHND, bytes);
    if (mem == nullptr) return false;
    auto* drop = static_cast<DROPFILES*>(GlobalLock(mem));
    if (drop == nullptr) {
        GlobalFree(mem);
        return false;
    }
    drop->pFiles = sizeof(DROPFILES);
    drop->fWide = TRUE;
    std::memcpy(reinterpret_cast<char*>(drop) + sizeof(DROPFILES), path.c_str(), chars * sizeof(wchar_t));
    GlobalUnlock(mem);

    if (!OpenClipboard(nullptr)) {
        GlobalFree(mem);
        return false;
    }
    EmptyClipboard();
    const bool ok = SetClipboardData(CF_HDROP, mem) != nullptr;  // clipboard owns `mem` on success
    CloseClipboard();
    if (!ok) GlobalFree(mem);
    return ok;
}

#else

bool copyFileToSystemClipboard(const std::wstring&) { return false; }

#endif
