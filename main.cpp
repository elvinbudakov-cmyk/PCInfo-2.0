#include "SystemInfo.h"
#include "Monitor.h"
#include <algorithm>
#include <string>

using namespace std;

const int ID_LIST = 100, ID_REFRESH = 101, ID_SAVE = 102;
const UINT_PTR ID_TIMER = 1;
const int MONITOR_PAGE = SECTION_COUNT;
const COLORREF BG = RGB(237, 242, 246), SIDEBAR = RGB(35, 49, 62);
const COLORREF INK = RGB(35, 52, 66), MUTED = RGB(90, 108, 124);
const COLORREF BLUE = RGB(48, 116, 187), GREEN = RGB(25, 141, 110);
const COLORREF ORANGE = RGB(200, 112, 40), PURPLE = RGB(126, 83, 160);
const COLORREF WHITE = RGB(255, 255, 255);
const COLORREF accents[] = {RGB(24, 120, 137), BLUE, GREEN, PURPLE, ORANGE,
    RGB(158, 92, 68), RGB(110, 115, 145), RGB(29, 132, 146), BLUE};
const wchar_t* navCodes[] = {L"OS", L"CPU", L"RAM", L"GPU", L"SSD", L"MB", L"BIOS", L"NET", L"LIVE"};

HWND hList = nullptr, hInfo = nullptr, hRefresh = nullptr, hSave = nullptr;
HFONT font = nullptr, titleFont = nullptr, largeFont = nullptr, smallFont = nullptr;
HBRUSH whiteBrush = nullptr, sideBrush = nullptr;
SystemData data;
Monitor monitor;
int page = 0;
bool collecting = false, ready = false;
bool timerReady = false;

const wchar_t* PageName(int index)
{
    return index == MONITOR_PAGE ? L"Моніторинг" : sections[index];
}

void Fill(HDC dc, RECT rect, COLORREF color)
{
    HBRUSH brush = CreateSolidBrush(color);
    FillRect(dc, &rect, brush);
    DeleteObject(brush);
}

void Text(HDC dc, const wstring& text, RECT rect, HFONT f, COLORREF color,
    UINT format = DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS)
{
    HGDIOBJ old = SelectObject(dc, f);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    DrawTextW(dc, text.c_str(), -1, &rect, format | DT_NOPREFIX);
    SelectObject(dc, old);
}

void Line(HDC dc, int x1, int y1, int x2, int y2, COLORREF color, int width = 1)
{
    HPEN pen = CreatePen(PS_SOLID, width, color);
    HGDIOBJ old = SelectObject(dc, pen);
    MoveToEx(dc, x1, y1, nullptr);
    LineTo(dc, x2, y2);
    SelectObject(dc, old);
    DeleteObject(pen);
}

wstring Percent(int value)
{
    return value < 0 ? L"—" : to_wstring(value) + L"%";
}

void Bar(HDC dc, RECT rect, int percent, COLORREF color)
{
    Fill(dc, rect, RGB(221, 231, 237));
    if (percent < 0) return;
    rect.right = rect.left + (rect.right - rect.left) * std::min(100, percent) / 100;
    if (rect.right > rect.left) Fill(dc, rect, color);
}

void Card(HDC dc, RECT rect, const wstring& label, const wstring& value,
    const wstring& note, COLORREF color, int percent = -1)
{
    Fill(dc, rect, WHITE);
    Fill(dc, {rect.left, rect.top, rect.right, rect.top + 4}, color);
    Text(dc, label, {rect.left + 14, rect.top + 10, rect.right - 12, rect.top + 32}, smallFont, MUTED);
    Text(dc, value, {rect.left + 14, rect.top + 32, rect.right - 12, rect.top + 70}, (percent < 0 && label == L"ЧАС РОБОТИ ОС") ? font : largeFont, color);
    Text(dc, note, {rect.left + 14, rect.top + 72, rect.right - 12, rect.top + 92}, smallFont, MUTED);
    if (percent >= 0) Bar(dc, {rect.left + 14, rect.bottom - 15, rect.right - 14, rect.bottom - 8}, percent, color);
}

void DrawGraph(HDC dc, RECT rect, bool cpu)
{
    COLORREF color = cpu ? BLUE : GREEN;
    Fill(dc, rect, WHITE);
    Fill(dc, {rect.left, rect.top, rect.left + 5, rect.bottom}, color);
    Sample sample = monitor.Current();
    wstring label = cpu ? L"Завантаження процесора" : L"Завантаження оперативної пам'яті";
    Text(dc, label, {rect.left + 17, rect.top + 6, rect.right - 105, rect.top + 34}, font, INK);
    Text(dc, Percent(cpu ? sample.cpu : sample.ram), {rect.right - 100, rect.top + 5, rect.right - 16, rect.top + 37}, titleFont, color,
        DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    RECT plot = {rect.left + 55, rect.top + 43, rect.right - 18, rect.bottom - 30};
    if (plot.bottom <= plot.top || plot.right <= plot.left) return;
    for (int i = 0; i <= 4; ++i)
    {
        int y = plot.top + (plot.bottom - plot.top) * i / 4;
        Line(dc, plot.left, y, plot.right, y, RGB(219, 229, 236));
        Text(dc, to_wstring(100 - 25 * i) + L"%", {rect.left + 8, y - 9, plot.left - 5, y + 9}, smallFont, MUTED, DT_RIGHT | DT_SINGLELINE | DT_VCENTER);
    }
    for (int i = 0; i <= 6; ++i)
    {
        int x = plot.left + (plot.right - plot.left) * i / 6;
        Line(dc, x, plot.top, x, plot.bottom, RGB(230, 237, 242));
    }
    const auto& samples = monitor.History();
    int oldX = 0, oldY = 0;
    bool previous = false;
    for (size_t i = 0; i < samples.size(); ++i)
    {
        int value = cpu ? samples[i].cpu : samples[i].ram;
        int x = plot.left + (plot.right - plot.left) * (60 - (int)samples.size() + (int)i) / 59;
        if (value < 0) { previous = false; continue; }
        int y = plot.bottom - (plot.bottom - plot.top) * value / 100;
        if (previous) Line(dc, oldX, oldY, x, y, color, 2);
        Fill(dc, {x - 2, y - 2, x + 2, y + 2}, color);
        oldX = x; oldY = y; previous = true;
    }
    Text(dc, L"До 60 вимірювань (приблизно 1 с між ними)", {plot.left, plot.bottom + 6, plot.right, rect.bottom - 4}, smallFont, MUTED);
}

int DiskRows(int height)
{
    return std::min((int)data.disks.size(), std::min(4, std::max(1, (height - 440) / 48)));
}

void DrawDisks(HDC dc, int left, int right, int height)
{
    int rows = DiskRows(height);
    if (!rows) return;
    int top = 161;
    Fill(dc, {left, top, right, top + rows * 48 + 38}, WHITE);
    Text(dc, L"Заповнення локальних дисків", {left + 15, top + 6, right - 15, top + 30}, font, INK);
    for (int i = 0; i < rows; ++i)
    {
        const DiskUsage& disk = data.disks[i];
        ULONGLONG used = disk.total >= disk.free ? disk.total - disk.free : 0;
        int percent = disk.total ? (int)(100.0 * used / disk.total + 0.5) : -1;
        int y = top + 32 + i * 48;
        Text(dc, disk.name + L"   " + GiB(used) + L" / " + GiB(disk.total), {left + 15, y, right - 80, y + 22}, smallFont, INK);
        Text(dc, Percent(percent), {right - 75, y, right - 15, y + 22}, font, ORANGE, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        Bar(dc, {left + 15, y + 26, right - 15, y + 36}, percent, percent >= 90 ? RGB(181, 64, 56) : ORANGE);
    }
    if (rows < (int)data.disks.size())
        Text(dc, L"Інші диски наведено у текстовому переліку нижче.", {left + 15, top + rows * 48 + 17, right - 15, top + rows * 48 + 36}, smallFont, MUTED);
}

void PaintContent(HDC dc, int w, int h)
{
    int left = 244, right = w - 22;
    Fill(dc, {0, 0, w, h}, BG);
    Fill(dc, {0, 0, 222, h}, SIDEBAR);
    Text(dc, L"PCInfo", {19, 18, 211, 54}, largeFont, WHITE);
    Text(dc, L"Системна діагностика", {20, 55, 214, 78}, smallFont, RGB(179, 202, 215));
    Line(dc, 20, 90, 201, 90, RGB(78, 97, 111));
    Text(dc, L"КОНФІГУРАЦІЯ ПК", {20, 96, 213, 118}, smallFont, RGB(179, 202, 215));
    Text(dc, L"PCInfo 2.0  |  WinAPI", {17, h - 50, 220, h - 18}, smallFont, RGB(179, 202, 215));
    Text(dc, PageName(page), {left, 15, right - 345, 57}, titleFont, INK);
    Fill(dc, {left, 66, right, 70}, accents[page]);
    wstring description = page == MONITOR_PAGE ? L"Поточне навантаження системи" : L"Відомості про апаратні та програмні компоненти";
    Text(dc, description, {left, 77, right, 106}, smallFont, MUTED);
    Sample sample = monitor.Current();
    if (page == 0 || page == MONITOR_PAGE)
    {
        int gap = 12, width = (right - left - 2 * gap) / 3;
        int x = left;
        Card(dc, {x, 113, x + width, 222}, L"ПРОЦЕСОР", Percent(sample.cpu), L"Поточне навантаження", BLUE, sample.cpu);
        x += width + gap;
        Card(dc, {x, 113, x + width, 222}, L"ОПЕРАТИВНА ПАМ'ЯТЬ", Percent(sample.ram), L"Використання RAM", GREEN, sample.ram);
        x += width + gap;
        Card(dc, {x, 113, right, 222}, L"ЧАС РОБОТИ ОС", Uptime(), L"Від моменту запуску", PURPLE);
    }
    if (page == MONITOR_PAGE)
    {
        int top = 235, bottom = h - 66;
        int middle = top + (bottom - top - 12) / 2;
        DrawGraph(dc, {left, top, right, middle}, true);
        DrawGraph(dc, {left, middle + 12, right, bottom}, false);
        Text(dc, L"CPU: поточна група процесорів. Графіки містять лише фактичні вимірювання.", {left, h - 64, right, h - 35}, smallFont, MUTED);
    }
    else if (page == 0)
        Text(dc, L"Загальні характеристики системи", {left, 230, right, 260}, font, INK);
    else if (page == 4)
    {
        Text(dc, L"Фізичні накопичувачі та логічні диски", {left, 113, right, 146}, font, INK);
        DrawDisks(dc, left, right, h);
    }
    else if (page == 2)
    {
        Text(dc, L"Поточне використання RAM: " + Percent(sample.ram), {left, 112, right, 141}, font, GREEN);
        Bar(dc, {left, 145, right, 156}, sample.ram, GREEN);
    }
    else
    {
        Fill(dc, {left, 113, right, 148}, WHITE);
        Fill(dc, {left, 113, left + 5, 148}, accents[page]);
        Text(dc, L"Детальна інформація  /  " + wstring(navCodes[page]), {left + 15, 113, right - 10, 148}, font, INK);
    }
    Line(dc, left, h - 34, right, h - 34, RGB(205, 218, 227));
    wstring status = collecting ? L"Отримання системної інформації..." : data.updated;
    if (!timerReady) status += L" | Таймер недоступний";
    Text(dc, status, {left, h - 32, right, h - 5}, smallFont, MUTED);
}

void Layout(HWND hwnd)
{
    RECT r; GetClientRect(hwnd, &r);
    int w = r.right, h = r.bottom;
    MoveWindow(hRefresh, w - 347, 21, 165, 34, TRUE);
    MoveWindow(hSave, w - 170, 21, 148, 34, TRUE);
    MoveWindow(hList, 12, 123, 198, std::max(1, h - 180), TRUE);
    int top = page == 0 ? 265 : 161;
    if (page == 2) top = 169;
    if (page == 4 && !data.disks.empty()) top = 209 + DiskRows(h) * 48;
    MoveWindow(hInfo, 244, top, std::max(1, w - 266), std::max(1, h - top - 45), TRUE);
    ShowWindow(hInfo, page == MONITOR_PAGE ? SW_HIDE : SW_SHOW);
    InvalidateRect(hwnd, nullptr, FALSE);
}

void ShowSection(HWND hwnd)
{
    int index = (int)SendMessageW(hList, LB_GETCURSEL, 0, 0);
    if (index < 0 || index > MONITOR_PAGE) index = 0;
    page = index;
    if (page < SECTION_COUNT)
    {
        wstring text = page == 2 && ready ? L"Детальні дані на момент відкриття розділу.\r\n\r\n" + MemoryInfo() : data.reports[page];
        SetWindowTextW(hInfo, text.c_str());
        SendMessageW(hInfo, EM_SETSEL, 0, 0);
        SendMessageW(hInfo, EM_SCROLLCARET, 0, 0);
    }
    Layout(hwnd);
}

void Refresh(HWND hwnd)
{
    collecting = true;
    EnableWindow(hRefresh, FALSE);
    EnableWindow(hSave, FALSE);
    InvalidateRect(hwnd, nullptr, FALSE);
    UpdateWindow(hwnd);
    HCURSOR old = SetCursor(LoadCursorW(nullptr, IDC_WAIT));
    CollectSystemInfo(data);
    ready = true;
    collecting = false;
    EnableWindow(hRefresh, TRUE);
    EnableWindow(hSave, TRUE);
    SetCursor(old);
    ShowSection(hwnd);
}

HFONT MakeFont(int size, int weight = FW_NORMAL)
{
    return CreateFontW(-size, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
}

LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_CREATE:
    {
        HINSTANCE instance = ((LPCREATESTRUCTW)lParam)->hInstance;
        font = MakeFont(17); titleFont = MakeFont(25, FW_SEMIBOLD);
        largeFont = MakeFont(27, FW_SEMIBOLD); smallFont = MakeFont(14);
        whiteBrush = CreateSolidBrush(WHITE); sideBrush = CreateSolidBrush(SIDEBAR);
        if (!font || !titleFont || !largeFont || !smallFont || !whiteBrush || !sideBrush) return -1;
        hList = CreateWindowW(L"LISTBOX", nullptr, WS_CHILD | WS_VISIBLE | WS_TABSTOP |
            LBS_NOTIFY | LBS_OWNERDRAWFIXED | LBS_HASSTRINGS | LBS_NOINTEGRALHEIGHT,
            0, 0, 0, 0, hwnd, (HMENU)(INT_PTR)ID_LIST, instance, nullptr);
        hRefresh = CreateWindowW(L"BUTTON", L"Оновити дані", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
            0, 0, 0, 0, hwnd, (HMENU)(INT_PTR)ID_REFRESH, instance, nullptr);
        hSave = CreateWindowW(L"BUTTON", L"Зберегти звіт", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
            0, 0, 0, 0, hwnd, (HMENU)(INT_PTR)ID_SAVE, instance, nullptr);
        hInfo = CreateWindowW(L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_MULTILINE |
            ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL,
            0, 0, 0, 0, hwnd, nullptr, instance, nullptr);
        if (!hList || !hRefresh || !hSave || !hInfo) return -1;
        SendMessageW(hInfo, WM_SETFONT, (WPARAM)font, TRUE);
        SendMessageW(hInfo, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(14, 14));
        SendMessageW(hInfo, EM_SETLIMITTEXT, 0x7FFFFFFE, 0);
        for (int i = 0; i <= MONITOR_PAGE; ++i)
            SendMessageW(hList, LB_ADDSTRING, 0, (LPARAM)PageName(i));
        SendMessageW(hList, LB_SETCURSEL, 0, 0);
        EnableWindow(hSave, FALSE);
        monitor.Update();
        timerReady = SetTimer(hwnd, ID_TIMER, 1000, nullptr) != 0;
        Layout(hwnd);
        PostMessageW(hwnd, WM_APP + 1, 0, 0);
        return 0;
    }
    case WM_APP + 1:
        Refresh(hwnd);
        return 0;
    case WM_MEASUREITEM:
    {
        MEASUREITEMSTRUCT* item = (MEASUREITEMSTRUCT*)lParam;
        if (item->CtlID == ID_LIST) { item->itemHeight = 38; return TRUE; }
        break;
    }
    case WM_DRAWITEM:
    {
        DRAWITEMSTRUCT* item = (DRAWITEMSTRUCT*)lParam;
        HDC dc = item->hDC; RECT r = item->rcItem;
        if (item->CtlID == ID_LIST)
        {
            if (item->itemID == (UINT)-1 || item->itemID > MONITOR_PAGE) return TRUE;
            int index = (int)item->itemID;
            bool selected = (item->itemState & ODS_SELECTED) != 0;
            Fill(dc, r, selected ? RGB(56, 76, 92) : SIDEBAR);
            if (selected) Fill(dc, {r.left, r.top + 3, r.left + 4, r.bottom - 3}, accents[index]);
            Fill(dc, {r.left + 10, r.top + 10, r.left + 16, r.bottom - 10}, accents[index]);
            Text(dc, PageName(index), {r.left + 24, r.top, r.right - 4, r.bottom}, font, WHITE);
            if (item->itemState & ODS_FOCUS) { RECT f = r; InflateRect(&f, -5, -3); DrawFocusRect(dc, &f); }
            return TRUE;
        }
        if (item->CtlID == ID_REFRESH || item->CtlID == ID_SAVE)
        {
            COLORREF color = item->CtlID == ID_REFRESH ? BLUE : GREEN;
            if (item->itemState & ODS_DISABLED) color = RGB(131, 148, 160);
            else if (item->itemState & ODS_SELECTED) color = RGB(39, 65, 83);
            Fill(dc, r, color);
            Text(dc, item->CtlID == ID_REFRESH ? L"Оновити дані" : L"Зберегти звіт", r, font, WHITE, DT_CENTER | DT_SINGLELINE | DT_VCENTER);
            if (item->itemState & ODS_FOCUS) { RECT f = r; InflateRect(&f, -4, -4); DrawFocusRect(dc, &f); }
            return TRUE;
        }
        break;
    }
    case WM_CTLCOLORLISTBOX:
        SetBkColor((HDC)wParam, SIDEBAR);
        SetTextColor((HDC)wParam, WHITE);
        return (LRESULT)sideBrush;
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT:
        SetBkColor((HDC)wParam, WHITE);
        SetTextColor((HDC)wParam, INK);
        return (LRESULT)whiteBrush;
    case WM_COMMAND:
        if (LOWORD(wParam) == ID_LIST && HIWORD(wParam) == LBN_SELCHANGE) ShowSection(hwnd);
        else if (LOWORD(wParam) == ID_REFRESH && HIWORD(wParam) == BN_CLICKED) Refresh(hwnd);
        else if (LOWORD(wParam) == ID_SAVE && HIWORD(wParam) == BN_CLICKED && ready)
        {
            // Keep the configuration snapshot intact; the monitoring section contains current values.
            SaveReport(hwnd, data, monitor.Report());
        }
        return 0;
    case WM_TIMER:
        if (wParam == ID_TIMER)
        {
            monitor.Update();
            if (page == 0 || page == 2 || page == MONITOR_PAGE)
            {
                RECT r; GetClientRect(hwnd, &r);
                r.left = 244; r.top = 110; r.right -= 22;
                r.bottom = page == 0 ? 223 : page == 2 ? 160 : r.bottom - 35;
                InvalidateRect(hwnd, &r, FALSE);
            }
        }
        return 0;
    case WM_SIZE:
        if (hInfo && wParam != SIZE_MINIMIZED) Layout(hwnd);
        return 0;
    case WM_GETMINMAXINFO:
    {
        MINMAXINFO* info = (MINMAXINFO*)lParam;
        info->ptMinTrackSize.x = 1040;
        info->ptMinTrackSize.y = 690;
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT r; GetClientRect(hwnd, &r);
        if (r.right > 0 && r.bottom > 0)
        {
            HDC buffer = CreateCompatibleDC(dc);
            HBITMAP bitmap = buffer ? CreateCompatibleBitmap(dc, r.right, r.bottom) : nullptr;
            if (bitmap)
            {
                HGDIOBJ old = SelectObject(buffer, bitmap);
                PaintContent(buffer, r.right, r.bottom);
                BitBlt(dc, ps.rcPaint.left, ps.rcPaint.top, ps.rcPaint.right - ps.rcPaint.left,
                    ps.rcPaint.bottom - ps.rcPaint.top, buffer, ps.rcPaint.left, ps.rcPaint.top, SRCCOPY);
                SelectObject(buffer, old);
                DeleteObject(bitmap);
            }
            else PaintContent(dc, r.right, r.bottom);
            if (buffer) DeleteDC(buffer);
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_DESTROY:
        KillTimer(hwnd, ID_TIMER);
        PostQuitMessage(0);
        return 0;
    case WM_NCDESTROY:
        // Child windows have been destroyed; the fonts and brushes are no longer needed.
        if (font) DeleteObject(font);
        if (titleFont) DeleteObject(titleFont);
        if (largeFont) DeleteObject(largeFont);
        if (smallFont) DeleteObject(smallFont);
        if (whiteBrush) DeleteObject(whiteBrush);
        if (sideBrush) DeleteObject(sideBrush);
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }
    return DefWindowProcW(hwnd, message, wParam, lParam);
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show)
{
    InitializeSystemInfo();
    WNDCLASSW wc = {};
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = instance;
    wc.lpszClassName = L"PCInfoWindow";
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    if (!RegisterClassW(&wc)) { ShutdownSystemInfo(); return 1; }
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName,
        L"PCInfo 2.0 — Інформація про конфігурацію комп'ютера",
        WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT,
        1160, 780, nullptr, nullptr, instance, nullptr);
    if (!hwnd) { ShutdownSystemInfo(); return 1; }
    ShowWindow(hwnd, show);
    UpdateWindow(hwnd);
    MSG msg = {};
    BOOL result;
    while ((result = GetMessageW(&msg, nullptr, 0, 0)) > 0)
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    ShutdownSystemInfo();
    return result == -1 ? 1 : (int)msg.wParam;
}
