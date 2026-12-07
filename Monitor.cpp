#include "Monitor.h"
#include <sstream>
#include <iomanip>

static ULONGLONG Ticks(const FILETIME& t)
{
    ULARGE_INTEGER value = {};
    value.LowPart = t.dwLowDateTime;
    value.HighPart = t.dwHighDateTime;
    return value.QuadPart;
}

void Monitor::Update()
{
    Sample sample;
    FILETIME idle, kernel, user;
    if (GetSystemTimes(&idle, &kernel, &user))
    {
        ULONGLONG i = Ticks(idle), k = Ticks(kernel), u = Ticks(user);
        if (previous && i >= lastIdle && k >= lastKernel && u >= lastUser)
        {
            ULONGLONG total = (k - lastKernel) + (u - lastUser);
            ULONGLONG idleDelta = i - lastIdle;
            if (total && idleDelta <= total)
                sample.cpu = (int)(100.0 * (total - idleDelta) / total + 0.5);
        }
        lastIdle = i;
        lastKernel = k;
        lastUser = u;
        previous = true;
    }
    else previous = false;
    MEMORYSTATUSEX memory = {};
    memory.dwLength = sizeof(memory);
    if (GlobalMemoryStatusEx(&memory)) sample.ram = (int)memory.dwMemoryLoad;
    history.push_back(sample);
    if (history.size() > 60) history.pop_front();
}

Sample Monitor::Current() const
{
    return history.empty() ? Sample{} : history.back();
}

const std::deque<Sample>& Monitor::History() const
{
    return history;
}

std::wstring Monitor::Report() const
{
    Sample sample = Current();
    SYSTEMTIME now = {};
    GetLocalTime(&now);
    std::wostringstream out;
    out << L"Час формування звіту: " << std::setfill(L'0')
        << std::setw(2) << now.wDay << L"." << std::setw(2) << now.wMonth << L"." << now.wYear
        << L" " << std::setw(2) << now.wHour << L":" << std::setw(2) << now.wMinute << L":" << std::setw(2) << now.wSecond << L"\r\n";
    out << L"Останнє вимірювання CPU: "
        << (sample.cpu < 0 ? L"Недоступно" : std::to_wstring(sample.cpu) + L"%") << L"\r\n"
        << L"Останнє вимірювання RAM: "
        << (sample.ram < 0 ? L"Недоступно" : std::to_wstring(sample.ram) + L"%") << L"\r\n"
        << L"Час від запуску ОС: " << Uptime() << L"\r\n";
    return out.str();
}
