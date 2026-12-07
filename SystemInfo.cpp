#include "SystemInfo.h"
#include <cwctype>
#include <wbemidl.h>
#include <oleauto.h>
#include <commdlg.h>
#include <string>
#include <sstream>
#include <iomanip>
#include <initializer_list>
#include <cstdlib>
#include <cwchar>

#pragma comment(lib, "wbemuuid.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")
#pragma comment(lib, "comdlg32.lib")

using namespace std;


const wchar_t* const sections[SECTION_COUNT] = {
    L"Загальна інформація", L"Процесор", L"Оперативна пам'ять",
    L"Відеокарта", L"Накопичувачі", L"Материнська плата", L"BIOS", L"Мережа"
};
static bool comReady = false;
static bool comInitialized = false;

bool InitializeSystemInfo()
{
    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    comInitialized = SUCCEEDED(hr);
    if (comInitialized)
    {
        hr = CoInitializeSecurity(nullptr, -1, nullptr, nullptr,
            RPC_C_AUTHN_LEVEL_DEFAULT, RPC_C_IMP_LEVEL_IMPERSONATE,
            nullptr, EOAC_NONE, nullptr);
        comReady = SUCCEEDED(hr) || hr == RPC_E_TOO_LATE;
    }
    return comReady;
}

void ShutdownSystemInfo()
{
    if (comInitialized) CoUninitialize();
    comReady = comInitialized = false;
}

wstring Uptime()
{
    ULONGLONG seconds = GetTickCount64() / 1000;
    return to_wstring(seconds / 86400) + L" д. " +
        to_wstring(seconds / 3600 % 24) + L" год. " +
        to_wstring(seconds / 60 % 60) + L" хв.";
}
wstring GiB(ULONGLONG bytes)
{
    wostringstream out;
    out << fixed << setprecision(2) << bytes / 1073741824.0 << L" ГіБ";
    return out.str();
}

wstring ErrorText(HRESULT hr)
{
    wostringstream out;
    out << L"Помилка WMI (0x" << hex << uppercase
        << static_cast<unsigned long>(hr) << L").\r\n";
    return out.str();
}

wstring ReadProperty(IWbemClassObject* object, const wchar_t* name)
{
    VARIANT value;
    VariantInit(&value);
    wstring result;
    if (SUCCEEDED(object->Get(name, 0, &value, nullptr, nullptr)))
    {
        if (value.vt == (VT_ARRAY | VT_BSTR) && value.parray)
        {
            LONG first = 0, last = -1;
            if (SUCCEEDED(SafeArrayGetLBound(value.parray, 1, &first)) &&
                SUCCEEDED(SafeArrayGetUBound(value.parray, 1, &last)))
            {
                for (LONG i = first; i <= last; ++i)
                {
                    BSTR item = nullptr;
                    if (SUCCEEDED(SafeArrayGetElement(value.parray, &i, &item)) && item)
                    {
                        if (!result.empty()) result += L", ";
                        result += item;
                    }
                    SysFreeString(item);
                }
            }
        }
        else if (value.vt != VT_NULL && value.vt != VT_EMPTY)
        {
            VARIANT text;
            VariantInit(&text);
            if (SUCCEEDED(VariantChangeType(&text, &value, 0, VT_BSTR)) && text.bstrVal)
                result = text.bstrVal;
            VariantClear(&text);
        }
    }
    VariantClear(&value);
    return result;
}

struct Field
{
    const wchar_t* name;
    const wchar_t* label;
    const wchar_t* unit = L"";
    bool bytes = false;
};

class Wmi
{
    IWbemServices* service = nullptr;
    HRESULT connection = E_FAIL;
public:
    Wmi()
    {
        if (!comReady) return;
        IWbemLocator* locator = nullptr;
        connection = CoCreateInstance(CLSID_WbemLocator, nullptr,
            CLSCTX_INPROC_SERVER, IID_IWbemLocator, (void**)&locator);
        if (FAILED(connection)) return;

        BSTR path = SysAllocString(L"ROOT\\CIMV2");
        connection = path ? locator->ConnectServer(path, nullptr, nullptr,
            nullptr, WBEM_FLAG_CONNECT_USE_MAX_WAIT, nullptr, nullptr, &service)
            : E_OUTOFMEMORY;
        SysFreeString(path);
        locator->Release();
        if (FAILED(connection)) return;

        connection = CoSetProxyBlanket(service, RPC_C_AUTHN_WINNT,
            RPC_C_AUTHZ_NONE, nullptr, RPC_C_AUTHN_LEVEL_CALL,
            RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE);
    }

    ~Wmi()
    {
        if (service) service->Release();
    }

    wstring Query(const wchar_t* query, initializer_list<Field> fields)
    {
        if (!service || FAILED(connection)) return ErrorText(connection);
        IEnumWbemClassObject* enumerator = nullptr;
        BSTR language = SysAllocString(L"WQL");
        BSTR command = SysAllocString(query);
        HRESULT hr = language && command ? service->ExecQuery(language, command,
            WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY,
            nullptr, &enumerator) : E_OUTOFMEMORY;
        SysFreeString(language);
        SysFreeString(command);
        if (FAILED(hr) || !enumerator) return ErrorText(FAILED(hr) ? hr : E_FAIL);

        wstring result;
        unsigned int count = 0;
        while (true)
        {
            IWbemClassObject* object = nullptr;
            ULONG returned = 0;
            hr = enumerator->Next(5000, 1, &object, &returned);
            if (FAILED(hr) || returned == 0 || !object)
            {
                if (object) object->Release();
                if (FAILED(hr)) result += ErrorText(hr);
                else if (hr == WBEM_S_TIMEDOUT)
                    result += L"Перевищено час очікування WMI.\r\n";
                break;
            }
            if (count++) result += L"\r\n----------------------------------------\r\n\r\n";
            for (const Field& field : fields)
            {
                wstring value = ReadProperty(object, field.name);
                if (field.bytes && !value.empty())
                {
                    wchar_t* end = nullptr;
                    unsigned long long number = wcstoull(value.c_str(), &end, 10);
                    if (end != value.c_str() && *end == L'\0') value = GiB(number);
                    else value.clear();
                }
                result += field.label;
                result += L": ";
                result += value.empty() ? L"Недоступно" : value + field.unit;
                result += L"\r\n";
            }
            object->Release();
        }
        enumerator->Release();
        if (result.empty()) result = L"Дані не знайдено.\r\n";
        return result;
    }
};

wstring GeneralInfo(Wmi& wmi)
{
    wostringstream out;
    wchar_t name[MAX_COMPUTERNAME_LENGTH + 1] = {};
    DWORD size = MAX_COMPUTERNAME_LENGTH + 1;
    out << L"Ім'я комп'ютера: ";
    if (GetComputerNameW(name, &size)) out << name;
    else out << L"Недоступно";
    SYSTEM_INFO si = {};
    GetNativeSystemInfo(&si);
    out << L"\r\nАрхітектура системи: ";
    switch (si.wProcessorArchitecture)
    {
    case PROCESSOR_ARCHITECTURE_AMD64: out << L"x64"; break;
    case PROCESSOR_ARCHITECTURE_INTEL: out << L"x86"; break;
    case PROCESSOR_ARCHITECTURE_ARM64: out << L"ARM64"; break;
    default: out << L"Невідома";
    }
    out << L"\r\nЛогічні процесори (поточна група): " << si.dwNumberOfProcessors << L"\r\n\r\n";
    out << wmi.Query(L"SELECT Caption, Version, BuildNumber, OSArchitecture FROM Win32_OperatingSystem", {
        {L"Caption", L"Операційна система"}, {L"Version", L"Версія"},
        {L"BuildNumber", L"Номер збірки"}, {L"OSArchitecture", L"Розрядність ОС"}
    });
    return out.str();
}

wstring MemoryInfo()
{
    MEMORYSTATUSEX memory = {};
    memory.dwLength = sizeof(memory);
    wostringstream out;
    ULONGLONG installedKB = 0;
    if (GetPhysicallyInstalledSystemMemory(&installedKB))
        out << L"Встановлено фізично: " << GiB(installedKB * 1024ULL) << L"\r\n";
    if (!GlobalMemoryStatusEx(&memory))
        return out.str() + L"Не вдалося отримати стан пам'яті.\r\n";
    out << L"Загальний обсяг, доступний ОС: " << GiB(memory.ullTotalPhys) << L"\r\n"
        << L"Доступна пам'ять: " << GiB(memory.ullAvailPhys) << L"\r\n"
        << L"Зайнята пам'ять: " << GiB(memory.ullTotalPhys - memory.ullAvailPhys) << L"\r\n"
        << L"Завантаження пам'яті: " << memory.dwMemoryLoad << L"%\r\n";
    return out.str();
}

static wstring DiskInfo(Wmi& wmi, vector<DiskUsage>& disks)
{
    disks.clear();
    wstring result = L"ФІЗИЧНІ НАКОПИЧУВАЧІ\r\n\r\n";
    result += wmi.Query(L"SELECT Model, Size, InterfaceType FROM Win32_DiskDrive", {
        {L"Model", L"Модель"}, {L"Size", L"Обсяг", L"", true},
        {L"InterfaceType", L"Тип інтерфейсу (WMI)"}
    });
    result += L"\r\nЛОГІЧНІ ДИСКИ (ЛОКАЛЬНІ)\r\n\r\n";
    DWORD drives = GetLogicalDrives();
    if (!drives) return result + L"Не вдалося отримати список дисків.\r\n";
    bool found = false;
    for (int i = 0; i < 26; ++i)
    {
        if (!(drives & (1UL << i))) continue;
        wchar_t root[] = L"A:\\";
        root[0] = static_cast<wchar_t>(L'A' + i);
        if (GetDriveTypeW(root) != DRIVE_FIXED) continue;
        found = true;
        ULARGE_INTEGER total = {}, free = {};
        result += root;
        result += L"\r\n";
        if (GetDiskFreeSpaceExW(root, nullptr, &total, &free))
        {
            disks.push_back({root, total.QuadPart, free.QuadPart});
            result += L"  Загальний обсяг: " + GiB(total.QuadPart) + L"\r\n";
            result += L"  Вільний обсяг: " + GiB(free.QuadPart) + L"\r\n\r\n";
        }
        else result += L"  Дані недоступні.\r\n\r\n";
    }
    if (!found) result += L"Локальні диски не знайдено.\r\n";
    return result;
}


void CollectSystemInfo(SystemData& data)
{
    Wmi wmi;
    data.reports[0] = GeneralInfo(wmi);
    data.reports[1] = wmi.Query(L"SELECT Name, Manufacturer, NumberOfCores, NumberOfLogicalProcessors, MaxClockSpeed FROM Win32_Processor", {
        {L"Name", L"Модель"}, {L"Manufacturer", L"Виробник"},
        {L"NumberOfCores", L"Кількість ядер"},
        {L"NumberOfLogicalProcessors", L"Кількість логічних процесорів"},
        {L"MaxClockSpeed", L"Максимальна частота за WMI", L" МГц"}
    });
    data.reports[2] = MemoryInfo();
    data.reports[3] = wmi.Query(L"SELECT Name, AdapterCompatibility, DriverVersion, VideoProcessor FROM Win32_VideoController", {
        {L"Name", L"Модель"}, {L"AdapterCompatibility", L"Виробник (WMI)"},
        {L"DriverVersion", L"Версія драйвера"}, {L"VideoProcessor", L"Відеопроцесор"}
    });
    data.reports[4] = DiskInfo(wmi, data.disks);
    data.reports[5] = wmi.Query(L"SELECT Manufacturer, Product, Version FROM Win32_BaseBoard", {
        {L"Manufacturer", L"Виробник"}, {L"Product", L"Модель"}, {L"Version", L"Версія"}
    });
    data.reports[6] = wmi.Query(L"SELECT Manufacturer, SMBIOSBIOSVersion FROM Win32_BIOS", {
        {L"Manufacturer", L"Виробник"}, {L"SMBIOSBIOSVersion", L"Версія BIOS"}
    });
    data.reports[7] = wmi.Query(L"SELECT Description, IPAddress FROM Win32_NetworkAdapterConfiguration WHERE IPEnabled = TRUE", {
        {L"Description", L"Мережевий адаптер"}, {L"IPAddress", L"IP-адреси"}
    });
    SYSTEMTIME now = {};
    GetLocalTime(&now);
    wchar_t status[128];
    swprintf_s(status, 128, L"Конфігурацію оновлено: %02u.%02u.%04u %02u:%02u:%02u",
        (unsigned)now.wDay, (unsigned)now.wMonth, (unsigned)now.wYear,
        (unsigned)now.wHour, (unsigned)now.wMinute, (unsigned)now.wSecond);
    data.updated = status;
}

static wstring HtmlEscape(const wstring& text)
{
    wstring result;
    for (wchar_t ch : text)
    {
        switch (ch)
        {
        case L'&': result += L"&amp;"; break;
        case L'<': result += L"&lt;"; break;
        case L'>': result += L"&gt;"; break;
        case L'"': result += L"&quot;"; break;
        default: result += ch;
        }
    }
    return result;
}

void SaveReport(HWND hwnd, const SystemData& data, const wstring& monitoring)
{
    wchar_t file[MAX_PATH] = L"PCInfo_Report";
    OPENFILENAMEW dialog = {};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = hwnd;
    dialog.lpstrFilter = L"Текстовий звіт (*.txt)\0*.txt\0HTML-звіт (*.html)\0*.html\0";
    dialog.nFilterIndex = 1;
    dialog.lpstrFile = file;
    dialog.nMaxFile = MAX_PATH;
    dialog.lpstrDefExt = L"txt";
    dialog.Flags = OFN_EXPLORER | OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetSaveFileNameW(&dialog))
    {
        if (CommDlgExtendedError())
            MessageBoxW(hwnd, L"Не вдалося відкрити діалог збереження.", L"PCInfo", MB_ICONERROR);
        return;
    }
    wstring path = file;
    size_t dot = path.find_last_of(L'.');
    wstring ext = dot == wstring::npos ? L"" : path.substr(dot);
    for (wchar_t& ch : ext) ch = towlower(ch);
    bool html = ext == L".html" || ext == L".htm";
    if (!html && ext != L".txt")
    {
        MessageBoxW(hwnd, L"Виберіть розширення .txt або .html.", L"PCInfo", MB_ICONWARNING);
        return;
    }
    wstring report = L"PCInfo — звіт про конфігурацію комп'ютера";
    if (html)
    {
        report = L"<!doctype html><html lang='uk'><meta charset='utf-8'><title>PCInfo</title>"
            L"<style>body{font:16px Segoe UI,Arial;background:#edf2f5;color:#243746;max-width:960px;margin:32px auto;padding:0 20px}"
            L"h1{color:#126e82}section{background:white;border-left:5px solid #168b84;padding:16px 24px;margin:16px 0}"
            L"pre{font:15px Segoe UI,Arial;white-space:pre-wrap;overflow-wrap:anywhere}</style><body><h1>" + report + L"</h1><p>" + HtmlEscape(data.updated) + L"</p>";
    }
    else report += L"\r\n" + data.updated + L"\r\n";
    for (int i = 0; i <= SECTION_COUNT; ++i)
    {
        wstring title = i == SECTION_COUNT ? L"Моніторинг" : sections[i];
        wstring content = i == SECTION_COUNT ? monitoring : data.reports[i];
        if (html) report += L"<section><h2>" + HtmlEscape(title) + L"</h2><pre>" + HtmlEscape(content) + L"</pre></section>";
        else report += L"\r\n==== " + title + L" ====\r\n" + content + L"\r\n";
    }
    if (html) report += L"</body></html>";
    report.insert(report.begin(), L'\xFEFF');
    int size = WideCharToMultiByte(CP_UTF8, 0, report.data(), (int)report.size(), nullptr, 0, nullptr, nullptr);
    if (size <= 0)
    {
        MessageBoxW(hwnd, L"Помилка перетворення тексту.", L"PCInfo", MB_ICONERROR);
        return;
    }
    string utf8(size, '\0');
    if (WideCharToMultiByte(CP_UTF8, 0, report.data(), (int)report.size(), &utf8[0], size, nullptr, nullptr) != size)
    {
        MessageBoxW(hwnd, L"Помилка перетворення тексту.", L"PCInfo", MB_ICONERROR);
        return;
    }
    HANDLE output = CreateFileW(file, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (output == INVALID_HANDLE_VALUE)
    {
        MessageBoxW(hwnd, L"Не вдалося створити файл.", L"PCInfo", MB_ICONERROR);
        return;
    }
    DWORD written = 0;
    BOOL ok = WriteFile(output, utf8.data(), (DWORD)utf8.size(), &written, nullptr);
    BOOL closed = CloseHandle(output);
    if (ok && closed && written == utf8.size())
        MessageBoxW(hwnd, L"Звіт успішно збережено.", L"PCInfo", MB_OK | MB_ICONINFORMATION);
    else MessageBoxW(hwnd, L"Не вдалося повністю записати звіт.", L"PCInfo", MB_ICONERROR);
}
