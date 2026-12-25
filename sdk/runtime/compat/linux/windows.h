#pragma once
// Linux: the Windows types the shared renderer code names, from the adapter header DXC ships for Linux
#include <dxc/WinAdapter.h>

#include <cstdint>
#include <cstdlib>
#include <cwchar>

#ifndef MAX_PATH
#define MAX_PATH 4096
#endif
using HWND = void*;
using HMONITOR = void*;
using UINT64 = uint64_t;
using INT = int;
using FLOAT = float;
typedef struct tagRECT {
    LONG left, top, right, bottom;
} RECT;

#include <cstdio>
#include <string>
// a file by its path, the mode in wide characters as Windows' has it
inline FILE* _wfopen(const char* path, const wchar_t* mode) {
    std::string narrow;
    for (; *mode; mode++) narrow += char(*mode);
    return std::fopen(path, narrow.c_str());
}

// the key messages app/linux.cpp passes to GameInfo::message, and the keys the port reads by their Windows codes
constexpr uint32_t WM_KEYDOWN = 0x100, WM_KEYUP = 0x101, WM_SYSKEYDOWN = 0x104, WM_SYSKEYUP = 0x105;
constexpr int VK_BACK = 0x08, VK_RETURN = 0x0D, VK_ESCAPE = 0x1B, VK_SPACE = 0x20, VK_LEFT = 0x25, VK_UP = 0x26,
              VK_RIGHT = 0x27, VK_DOWN = 0x28, VK_F3 = 0x72, VK_F4 = 0x73, VK_F10 = 0x79;
