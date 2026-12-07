#pragma once
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <string>
#include <vector>

constexpr int SECTION_COUNT = 8;
extern const wchar_t* const sections[SECTION_COUNT];

struct DiskUsage
{
    std::wstring name;
    ULONGLONG total, free;
};

struct SystemData
{
    std::wstring reports[SECTION_COUNT];
    std::vector<DiskUsage> disks;
    std::wstring updated;
};

bool InitializeSystemInfo();
void ShutdownSystemInfo();
void CollectSystemInfo(SystemData& data);
std::wstring MemoryInfo();
std::wstring GiB(ULONGLONG bytes);
std::wstring Uptime();
void SaveReport(HWND hwnd, const SystemData& data, const std::wstring& monitoring);
