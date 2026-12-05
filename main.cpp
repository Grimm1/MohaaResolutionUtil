#include <windows.h>
#include <string>
#include <fstream>
#include <filesystem>
#include <vector>
#include <algorithm>
#include <shlobj.h>
#include "resource.h"

// Common screen resolutions
const std::vector<std::pair<int, int>> commonResolutions = {
    {800, 600}, {1024, 768}, {1280, 720}, {1920, 1080}, {2560, 1440}, {3840, 2160}
};

// Configuration file settings
std::wstring configFileName = L"unnamedsoldier.cfg";
std::wstring gameDir, virtualStoreDir;
bool firstRun = true;

struct ConfigLocation {
    std::wstring realPath;
    std::wstring virtualStorePath;
};

struct ApplyResult {
    std::vector<std::wstring> virtualStoreWrites;
    std::vector<std::wstring> failures;
    size_t writtenCount = 0;
};

std::wstring NormalizeDirectory(std::wstring path) {
    while (!path.empty() && (path.front() == L'"' || path.front() == L' ' || path.front() == L'\t'))
        path.erase(path.begin());
    while (!path.empty() && (path.back() == L'"' || path.back() == L' ' || path.back() == L'\t'))
        path.pop_back();
    std::replace(path.begin(), path.end(), L'/', L'\\');
    while (!path.empty() && path.back() == L'\\')
        path.pop_back();
    if (!path.empty())
        path += L'\\';
    return path;
}

bool IsGameDirectory(const std::wstring& path) {
    const std::wstring mainPath = path + L"main";
    const DWORD attributes = GetFileAttributesW(mainPath.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

bool ReadRegistryPath(HKEY root, const wchar_t* keyPath, REGSAM view, std::wstring& path) {
    HKEY key;
    if (RegOpenKeyExW(root, keyPath, 0, KEY_READ | view, &key) != ERROR_SUCCESS)
        return false;

    const wchar_t* valueNames[] = { L"basepath", L"InstallPath", L"InstallDir", L"Install Dir", L"InstallLocation", L"Path" };
    bool found = false;
    for (const wchar_t* valueName : valueNames) {
        DWORD type = 0;
        DWORD size = 0;
        if (RegQueryValueExW(key, valueName, nullptr, &type, nullptr, &size) != ERROR_SUCCESS ||
            (type != REG_SZ && type != REG_EXPAND_SZ) || size < sizeof(wchar_t))
            continue;

        std::vector<wchar_t> buffer(size / sizeof(wchar_t) + 1, L'\0');
        if (RegQueryValueExW(key, valueName, nullptr, &type, reinterpret_cast<LPBYTE>(buffer.data()), &size) != ERROR_SUCCESS)
            continue;

        std::wstring candidate(buffer.data());
        if (type == REG_EXPAND_SZ) {
            std::vector<wchar_t> expanded(32768, L'\0');
            const DWORD expandedLength = ExpandEnvironmentStringsW(candidate.c_str(), expanded.data(), static_cast<DWORD>(expanded.size()));
            if (expandedLength == 0 || expandedLength > expanded.size())
                continue;
            candidate.assign(expanded.data());
        }

        candidate = NormalizeDirectory(candidate);
        if (IsGameDirectory(candidate)) {
            path = candidate;
            found = true;
            break;
        }
    }

    RegCloseKey(key);
    return found;
}

bool ReadRegistry(std::wstring& path) {
    const wchar_t* keyPaths[] = {
        L"Software\\2015\\MOHAA",
        L"Software\\EA GAMES\\MOHAA",
        L"Software\\EA GAMES\\Medal of Honor Allied Assault",
        L"Software\\Electronic Arts\\EA Games\\MOHAA",
        L"Software\\Electronic Arts\\Medal of Honor Allied Assault",
        L"Software\\Wow6432Node\\2015\\MOHAA",
        L"Software\\Wow6432Node\\EA GAMES\\MOHAA",
        L"Software\\Wow6432Node\\EA GAMES\\Medal of Honor Allied Assault"
    };
    const HKEY roots[] = { HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE };
    const REGSAM views[] = { 0, KEY_WOW64_32KEY, KEY_WOW64_64KEY };

    for (HKEY root : roots) {
        for (const wchar_t* keyPath : keyPaths) {
            for (REGSAM view : views) {
                if (ReadRegistryPath(root, keyPath, view, path))
                    return true;
            }
        }
    }
    return false;
}

bool BrowseForGameDirectory(std::wstring& path) {
    BROWSEINFOW browseInfo = {};
    browseInfo.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    browseInfo.lpszTitle = L"Select the Medal of Honor: Allied Assault game folder";
    LPITEMIDLIST item = SHBrowseForFolderW(&browseInfo);
    if (!item)
        return false;

    wchar_t selectedPath[MAX_PATH] = {};
    const bool selected = SHGetPathFromIDListW(item, selectedPath) != FALSE;
    CoTaskMemFree(item);
    if (!selected)
        return false;

    path = NormalizeDirectory(selectedPath);
    return true;
}

// Retrieves VirtualStore path for configuration files
std::wstring GetVirtualStorePath(const std::wstring& installPath) {
    if (installPath.size() < 3 || installPath[1] != L':' || installPath[2] != L'\\')
        return L"";

    wchar_t appData[MAX_PATH] = {};
    if (SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, appData) != S_OK)
        return L"";

    std::wstring path(appData);
    path += L"\\VirtualStore\\";
    path += installPath.substr(3);
    return NormalizeDirectory(path);
}

// Checks if a file exists at the specified path
bool FileExists(const std::wstring& path) {
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

bool ConfigExists(const ConfigLocation& location) {
    return FileExists(location.realPath) ||
        (!location.virtualStorePath.empty() && FileExists(location.virtualStorePath));
}

ConfigLocation GetConfigLocation(const std::wstring& gameFolder) {
    ConfigLocation location;
    const std::wstring relativePath = gameFolder + L"\\configs\\" + configFileName;
    location.realPath = gameDir + relativePath;
    if (!virtualStoreDir.empty())
        location.virtualStorePath = virtualStoreDir + relativePath;
    return location;
}

std::vector<ConfigLocation> GetExpansionConfigPaths() {
    std::vector<ConfigLocation> paths;
    const wchar_t* expansionFolders[] = { L"mainta", L"maintt" };
    for (const wchar_t* folder : expansionFolders) {
        ConfigLocation location = GetConfigLocation(folder);
        if (FileExists(location.realPath) ||
            (!location.virtualStorePath.empty() && FileExists(location.virtualStorePath)))
            paths.push_back(location);
    }
    return paths;
}

bool ReadConfig(const std::wstring& path, std::vector<std::string>& lines) {
    std::ifstream file{ std::filesystem::path(path) };
    if (!file.is_open())
        return false;

    std::string line;
    while (std::getline(file, line))
        lines.push_back(line);
    return !file.bad();
}

bool WriteConfig(const std::wstring& path, const std::vector<std::string>& lines) {
    std::ofstream file{ std::filesystem::path(path), std::ios::trunc };
    if (!file.is_open())
        return false;
    for (const auto& line : lines)
        file << line << "\n";
    file.close();
    return !file.fail();
}

bool EnsureParentDirectory(const std::wstring& path) {
    const size_t separator = path.find_last_of(L"\\/");
    if (separator == std::wstring::npos)
        return false;
    const std::wstring parent = path.substr(0, separator);
    const int result = SHCreateDirectoryExW(nullptr, parent.c_str(), nullptr);
    return result == ERROR_SUCCESS || result == ERROR_ALREADY_EXISTS || result == ERROR_FILE_EXISTS;
}

// Updates or adds a setting in the configuration
void UpdateSetting(std::vector<std::string>& lines, const std::string& key, const std::string& value) {
    std::string newLine = "seta " + key + " \"" + value + "\"";
    bool found = false;
    for (auto& line : lines) {
        if (line.find("seta " + key) == 0) {
            line = newLine;
            found = true;
            break;
        }
    }
    if (!found) {
        lines.push_back(newLine);
    }
}

// Verifies if resolution is in common resolutions list
bool IsCommonResolution(int width, int height) {
    for (const auto& res : commonResolutions) {
        if (res.first == width && res.second == height)
            return true;
    }
    return false;
}

template <typename Update>
ApplyResult ApplySettings(const std::vector<ConfigLocation>& locations, Update update) {
    ApplyResult result;
    for (const ConfigLocation& location : locations) {
        const bool realExists = FileExists(location.realPath);
        const bool virtualExists = !location.virtualStorePath.empty() && FileExists(location.virtualStorePath);
        std::vector<std::string> lines;
        bool readSucceeded = realExists && ReadConfig(location.realPath, lines);
        if (!readSucceeded && virtualExists) {
            lines.clear();
            readSucceeded = ReadConfig(location.virtualStorePath, lines);
        }
        if (!readSucceeded) {
            std::wstring failure = location.realPath + L" (read failed)";
            if (!location.virtualStorePath.empty())
                failure += L"; " + location.virtualStorePath + L" (read failed)";
            result.failures.push_back(failure);
            continue;
        }

        update(lines);
        if ((realExists || EnsureParentDirectory(location.realPath)) && WriteConfig(location.realPath, lines)) {
            ++result.writtenCount;
            continue;
        }

        if (!location.virtualStorePath.empty() &&
            (virtualExists || EnsureParentDirectory(location.virtualStorePath)) &&
            WriteConfig(location.virtualStorePath, lines)) {
            ++result.writtenCount;
            result.virtualStoreWrites.push_back(location.virtualStorePath);
            continue;
        }
        std::wstring failure = location.realPath + L" (write failed); ";
        if (location.virtualStorePath.empty())
            failure += L"VirtualStore path unavailable";
        else
            failure += location.virtualStorePath + L" (fallback failed)";
        result.failures.push_back(failure);
    }
    return result;
}

ApplyResult ApplyResolutionSettings(const std::vector<ConfigLocation>& paths, int width, int height) {
    return ApplySettings(paths, [width, height](std::vector<std::string>& lines) {
        UpdateSetting(lines, "r_customwidth", std::to_string(width));
        UpdateSetting(lines, "r_customheight", std::to_string(height));
        UpdateSetting(lines, "r_mode", "-1");
        UpdateSetting(lines, "r_forceClampToEdge", "1");
    });
}

ApplyResult ApplyMaxQualitySettings(const std::vector<ConfigLocation>& paths) {
    return ApplySettings(paths, [](std::vector<std::string>& lines) {
        UpdateSetting(lines, "r_textureMode", "GL_LINEAR_MIPMAP_LINEAR");
        UpdateSetting(lines, "r_gamma", "1.000000");
        UpdateSetting(lines, "r_intensity", "1.2");
        UpdateSetting(lines, "r_finish", "1");
        UpdateSetting(lines, "r_ext_compressed_textures", "1");
        UpdateSetting(lines, "r_texturebits", "32");
        UpdateSetting(lines, "r_colorbits", "32");
        UpdateSetting(lines, "r_picmip", "0");
        UpdateSetting(lines, "r_forceClampToEdge", "1");
        UpdateSetting(lines, "cg_shadows", "2");
        // Disable reduced-lighting fast paths and keep spherical entity lights enabled.
        UpdateSetting(lines, "r_fastdlights", "0");
        UpdateSetting(lines, "r_fastentlight", "0");
        UpdateSetting(lines, "r_drawspherelights", "1");
        UpdateSetting(lines, "cg_marks_add", "1");
        UpdateSetting(lines, "cg_marks_max", "256");
        UpdateSetting(lines, "cg_rain", "1");
        UpdateSetting(lines, "r_drawstaticdecals", "1");
        UpdateSetting(lines, "ter_error", "4");
        UpdateSetting(lines, "ter_maxlod", "6");
        UpdateSetting(lines, "ter_maxtris", "24576");
        UpdateSetting(lines, "vss_draw", "1");
        UpdateSetting(lines, "vss_maxcount", "10");
        UpdateSetting(lines, "cg_effectdetail", "1.0");
        UpdateSetting(lines, "r_lodviewmodelcap", "1.0");
        UpdateSetting(lines, "r_lodcap", "1.0");
        UpdateSetting(lines, "r_lodscale", "1.1");
        UpdateSetting(lines, "r_subdivisions", "3");
    });
}

std::wstring FormatApplyResult(const ApplyResult& result, const wchar_t* successMessage) {
    std::wstring message = successMessage;
    if (!result.virtualStoreWrites.empty()) {
        message += L"\n\nSettings were saved to VirtualStore because the real game folder could not be written to, or the config only existed there:";
        for (const std::wstring& path : result.virtualStoreWrites)
            message += L"\n" + path;
    }
    if (!result.failures.empty()) {
        message += L"\n\nFailed to read or write:";
        for (const std::wstring& path : result.failures)
            message += L"\n" + path;
    }
    return message;
}

// Dialog procedure for expansions dialog
INT_PTR CALLBACK ExpansionsDlgProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_INITDIALOG:
        SetDlgItemTextW(hwnd, IDC_EXPANSIONS_TEXT, L"Expansion configs found for Spearhead and/or Breakthrough. Apply settings to these as well?");
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(wParam) == IDC_YES_BUTTON) {
            EndDialog(hwnd, IDOK);
        }
        else if (LOWORD(wParam) == IDC_NO_BUTTON) {
            EndDialog(hwnd, IDCANCEL);
        }
        return TRUE;
    case WM_CLOSE:
        EndDialog(hwnd, IDCANCEL);
        return TRUE;
    }
    return FALSE;
}

// Dialog procedure for first-run dialog
INT_PTR CALLBACK FirstRunDlgProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_INITDIALOG:
        SetDlgItemTextW(hwnd, IDC_FIRSTRUN_TEXT, L"Have you run Medal of Honor: Allied Assault and its expansions at least once?");
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(wParam) == IDC_YES_BUTTON) {
            std::ofstream config("MohaaResolutionUtil.cfg");
            config << "firstRun=0\n";
            config.close();
            firstRun = false;
            EndDialog(hwnd, IDOK);
        }
        else if (LOWORD(wParam) == IDC_NO_BUTTON) {
            MessageBoxW(hwnd, L"Please run Medal of Honor and its expansions first, then re-run this program.", L"Info", MB_OK | MB_ICONINFORMATION);
            EndDialog(hwnd, IDCANCEL);
        }
        return TRUE;
    case WM_CLOSE:
        EndDialog(hwnd, IDCANCEL);
        return TRUE;
    }
    return FALSE;
}

// Dialog procedure for main dialog
INT_PTR CALLBACK MainDlgProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    static HFONT hLinkFont;
    static HCURSOR hHandCursor;

    switch (msg) {
    case WM_INITDIALOG: {
        // Initialize default resolution values
        SetDlgItemTextW(hwnd, IDC_WIDTH_EDIT, L"1920");
        SetDlgItemTextW(hwnd, IDC_HEIGHT_EDIT, L"1080");

        // Create underlined font for hyperlink
        HFONT hFont = (HFONT)SendMessage(hwnd, WM_GETFONT, 0, 0);
        LOGFONT lf;
        GetObject(hFont, sizeof(LOGFONT), &lf);
        lf.lfUnderline = TRUE;
        hLinkFont = CreateFontIndirect(&lf);

        // Set hyperlink font
        SendDlgItemMessageW(hwnd, IDC_HYPERLINK, WM_SETFONT, (WPARAM)hLinkFont, TRUE);

        // Load hand cursor
        hHandCursor = LoadCursor(nullptr, IDC_HAND);

        // Load bitmap for display
        HBITMAP hBitmap = (HBITMAP)LoadBitmapW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(100));
        if (hBitmap) {
            SendDlgItemMessageW(hwnd, IDC_IMAGE, STM_SETIMAGE, IMAGE_BITMAP, (LPARAM)hBitmap);
        }
        return TRUE;
    }
    case WM_SETCURSOR: {
        // Set hand cursor for hyperlink
        POINT pt;
        GetCursorPos(&pt);
        ScreenToClient(hwnd, &pt);
        HWND hwndLink = GetDlgItem(hwnd, IDC_HYPERLINK);
        RECT rect;
        GetClientRect(hwndLink, &rect);
        MapWindowPoints(hwndLink, hwnd, (LPPOINT)&rect, 2);
        if (PtInRect(&rect, pt)) {
            SetCursor(hHandCursor);
            return TRUE;
        }
        break;
    }
    case WM_NOTIFY: {
        // Handle hyperlink clicks
        LPNMHDR pnmh = (LPNMHDR)lParam;
        if (pnmh->idFrom == IDC_HYPERLINK && (pnmh->code == NM_CLICK || pnmh->code == NM_RETURN)) {
            ShellExecuteW(nullptr, L"open", L"https://grimms3dworlds.ddns.net", nullptr, nullptr, SW_SHOWNORMAL);
            return TRUE;
        }
        break;
    }
    case WM_COMMAND:
        if (LOWORD(wParam) == IDC_HYPERLINK && HIWORD(wParam) == STN_CLICKED) {
            ShellExecuteW(nullptr, L"open", L"https://grimms3dworlds.ddns.net", nullptr, nullptr, SW_SHOWNORMAL);
            return TRUE;
        }
        if (LOWORD(wParam) == IDC_APPLY_BUTTON) {
            // Apply custom resolution
            wchar_t widthStr[10], heightStr[10];
            GetDlgItemTextW(hwnd, IDC_WIDTH_EDIT, widthStr, 10);
            GetDlgItemTextW(hwnd, IDC_HEIGHT_EDIT, heightStr, 10);
            int width = _wtoi(widthStr);
            int height = _wtoi(heightStr);

            if (width <= 0 || height <= 0) {
                MessageBoxW(hwnd, L"Invalid resolution values.", L"Error", MB_OK | MB_ICONERROR);
                return TRUE;
            }

            if (!IsCommonResolution(width, height)) {
                if (MessageBoxW(hwnd, L"The resolution is not common. Are you sure you want to apply it?", L"Confirm", MB_YESNO | MB_ICONQUESTION) != IDYES)
                    return TRUE;
            }

            // Get base game configuration paths
            std::vector<ConfigLocation> basePaths = { GetConfigLocation(L"main") };

            // Handle expansion configurations
            std::vector<ConfigLocation> expansionPaths = GetExpansionConfigPaths();
            std::vector<ConfigLocation> allPaths = basePaths;
            if (!expansionPaths.empty()) {
                if (DialogBoxW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_EXPANSIONS_DIALOG), hwnd, ExpansionsDlgProc) == IDOK) {
                    allPaths.insert(allPaths.end(), expansionPaths.begin(), expansionPaths.end());
                }
            }

            const ApplyResult result = ApplyResolutionSettings(allPaths, width, height);
            const std::wstring message = FormatApplyResult(result, L"Resolution settings applied.");
            MessageBoxW(hwnd, message.c_str(), result.failures.empty() ? L"Success" : L"Warning",
                MB_OK | (result.failures.empty() ? MB_ICONINFORMATION : MB_ICONWARNING));
        }
        else if (LOWORD(wParam) == IDC_MAX_QUALITY_BUTTON) {
            // Apply maximum quality settings
            std::vector<ConfigLocation> basePaths = { GetConfigLocation(L"main") };

            std::vector<ConfigLocation> expansionPaths = GetExpansionConfigPaths();
            std::vector<ConfigLocation> allPaths = basePaths;
            if (!expansionPaths.empty()) {
                if (DialogBoxW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_EXPANSIONS_DIALOG), hwnd, ExpansionsDlgProc) == IDOK) {
                    allPaths.insert(allPaths.end(), expansionPaths.begin(), expansionPaths.end());
                }
            }

            const ApplyResult result = ApplyMaxQualitySettings(allPaths);
            const std::wstring message = FormatApplyResult(result, L"Max quality settings applied.");
            MessageBoxW(hwnd, message.c_str(), result.failures.empty() ? L"Success" : L"Warning",
                MB_OK | (result.failures.empty() ? MB_ICONINFORMATION : MB_ICONWARNING));
        }
        return TRUE;
    case WM_DESTROY:
        // Clean up resources
        if (hLinkFont) {
            DeleteObject(hLinkFont);
        }
        return TRUE;
    case WM_CLOSE:
        EndDialog(hwnd, 0);
        return TRUE;
    }
    return FALSE;
}

// Program entry point
int WINAPI WinMain(
    _In_ HINSTANCE hInstance,
    _In_opt_ HINSTANCE hPrevInstance,
    _In_ LPSTR lpCmdLine,
    _In_ int nCmdShow
) {
    // Check first-run status
    std::ifstream config("MohaaResolutionUtil.cfg");
    if (config.is_open()) {
        std::string line;
        std::getline(config, line);
        if (line.find("firstRun=0") != std::string::npos)
            firstRun = false;
        config.close();
    }

    // Show first-run dialog if necessary
    if (firstRun) {
        if (DialogBoxW(hInstance, MAKEINTRESOURCEW(IDD_FIRSTRUN_DIALOG), nullptr, FirstRunDlgProc) != IDOK) {
            return 0;
        }
    }

    if (!ReadRegistry(gameDir) && !BrowseForGameDirectory(gameDir)) {
        MessageBoxW(nullptr,
            L"Could not find a valid MOHAA installation in the registry, and no game folder was selected. "
            L"Select the folder containing the game's main directory.",
            L"Game folder not found", MB_OK | MB_ICONERROR);
        return 1;
    }
    if (!IsGameDirectory(gameDir)) {
        const std::wstring message = L"The selected folder does not contain a main directory:\n" + gameDir;
        MessageBoxW(nullptr, message.c_str(), L"Invalid game folder", MB_OK | MB_ICONERROR);
        return 1;
    }

    virtualStoreDir = GetVirtualStorePath(gameDir);

    const ConfigLocation baseConfig = GetConfigLocation(L"main");
    if (!ConfigExists(baseConfig)) {
        std::wstring message = L"Base game configuration file not found. Please run the game first.\n\nChecked paths:\n";
        message += baseConfig.realPath;
        if (!baseConfig.virtualStorePath.empty())
            message += L"\n" + baseConfig.virtualStorePath;
        MessageBoxW(nullptr, message.c_str(), L"Configuration not found", MB_OK | MB_ICONERROR);
        return 1;
    }

    // Show main dialog
    DialogBoxW(hInstance, MAKEINTRESOURCEW(IDD_MAIN_DIALOG), nullptr, MainDlgProc);

    return 0;
}