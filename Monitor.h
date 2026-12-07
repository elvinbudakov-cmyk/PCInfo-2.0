#pragma once
#include "SystemInfo.h"
#include <deque>

struct Sample
{
    int cpu = -1;
    int ram = -1;
};

class Monitor
{
    ULONGLONG lastIdle = 0, lastKernel = 0, lastUser = 0;
    bool previous = false;
    std::deque<Sample> history;
public:
    void Update();
    Sample Current() const;
    const std::deque<Sample>& History() const;
    std::wstring Report() const;
};
