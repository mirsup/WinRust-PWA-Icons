// PwaIcons: supply the missing taskbar icon of an installed Chromium web app.
// No browser extension, injected code, polling, or modifications to shortcuts.
// Build (MinGW-w64, x64): see build.sh.  --refresh reloads links; --stop undoes changes.
#define _WIN32_WINNT 0x0a00
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#define _UNICODE
#include <windows.h>
#include <shellapi.h>
#include <appmodel.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <propsys.h>
#include <strsafe.h>
#include <stdlib.h>
#include <wchar.h>
#ifdef CHECK_LINKS
#include <stdio.h>
#endif

#define N(a) (sizeof(a) / sizeof(*(a)))
#define APPKEY(n) {{0x9f4c2855, 0x9f79, 0x4b39, {0xa8, 0xd0, 0xe1, 0xd4, 0x2d, 0xe1, 0xd5, 0xf3}}, n}
static const PROPERTYKEY idKey = APPKEY(5), iconKey = APPKEY(3);
static const WCHAR className[] = L"WinRust.PwaIcons.Window.1";
static const WCHAR *browsers[] = {L"msedge", L"chrome", L"brave", L"vivaldi"};
static const WCHAR pinFolder[] = L"\\Microsoft\\Internet Explorer\\Quick Launch\\User Pinned\\TaskBar";

typedef struct Item {
    struct Item *next;
    WCHAR *id, *resource;
    int browser;
    HWND window; // non-NULL only in the undo list
    DWORD pid;
} Item;
static Item *links, *assigned;
static ULONGLONG lastScan;
static HWND host;
static UINT shellMsg;

static void drop(Item **p) {
    Item *i = *p;
    *p = i->next;
    free(i->resource);
    free(i->id);
    free(i);
}
static Item *add(Item **list, int browser, const WCHAR *id, const WCHAR *res) {
    Item *i = calloc(1, sizeof(*i));
    if (!i)
        return NULL;
    i->browser = browser;
    i->id = _wcsdup(id);
    i->resource = _wcsdup(res);
    if (!i->id || !i->resource) {
        drop(&i);
        return NULL;
    }
    i->next = *list;
    *list = i;
    return i;
}
static Item *lookup(int browser, const WCHAR *id) {
    for (Item *i = links; i; i = i->next)
        if (browser == i->browser && !_wcsicmp(id, i->id))
            return i;
    return NULL;
}
static int browserOf(const WCHAR *path, BOOL allowProxy) {
    const WCHAR *name = PathFindFileNameW(path);
    for (size_t i = 0; i < N(browsers); i++) {
        size_t n = wcslen(browsers[i]);
        if (!_wcsnicmp(name, browsers[i], n) &&
            (!_wcsicmp(name + n, L".exe") || (allowProxy && !_wcsicmp(name + n, L"_proxy.exe"))))
            return (int)i;
    }
    return -1;
}
static BOOL localPath(const WCHAR *file) {
    if (!file[0] || file[1] != L':' || file[2] != L'\\')
        return FALSE;
    WCHAR root[] = {file[0], L':', L'\\', 0};
    return GetDriveTypeW(root) == DRIVE_FIXED;
}
static BOOL property(IPropertyStore *store, const PROPERTYKEY *key, WCHAR *out, size_t cap) {
    PROPVARIANT v = {0};
    out[0] = 0;
    HRESULT hr = IPropertyStore_GetValue(store, key, &v);
    if (SUCCEEDED(hr) && v.vt == VT_LPWSTR && v.pwszVal)
        hr = StringCchCopyW(out, cap, v.pwszVal);
    else if (v.vt != VT_EMPTY && v.vt != VT_NULL)
        hr = E_FAIL;
    PropVariantClear(&v);
    return SUCCEEDED(hr);
}
static void readLink(const WCHAR *path) {
    IShellLinkW *l = NULL;
    IPersistFile *file = NULL;
    IPropertyStore *s = NULL;
    WCHAR target[1024], args[4096], icon[1024], full[1024], id[256], res[1056];
    int index = 0;
    if (FAILED(
            CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, &IID_IShellLinkW, (void **)&l)))
        return;
    // Read link metadata only; never resolve a missing target or execute the link.
    if (FAILED(IShellLinkW_QueryInterface(l, &IID_IPersistFile, (void **)&file)) ||
        FAILED(IPersistFile_Load(file, path, STGM_READ)) ||
        IShellLinkW_GetPath(l, target, N(target), NULL, SLGP_RAWPATH) != S_OK)
        goto done;
    int browser = browserOf(target, TRUE);
    if (browser < 0 || IShellLinkW_GetArguments(l, args, N(args)) != S_OK || !wcsstr(args, L"--app-id=") ||
        FAILED(IShellLinkW_QueryInterface(l, &IID_IPropertyStore, (void **)&s)) ||
        !property(s, &idKey, id, N(id)) || !*id || lookup(browser, id) ||
        IShellLinkW_GetIconLocation(l, icon, N(icon), &index) != S_OK)
        goto done;
    DWORD len = ExpandEnvironmentStringsW(icon, full, N(full));
    if (!len || len > N(full) || !localPath(full) || _wcsicmp(PathFindExtensionW(full), L".ico") ||
        GetFileAttributesW(full) == INVALID_FILE_ATTRIBUTES)
        goto done;
    if (SUCCEEDED(StringCchPrintfW(res, N(res), L"%s,0", full)))
        add(&links, browser, id, res);
done:
    if (s)
        IPropertyStore_Release(s);
    if (file)
        IPersistFile_Release(file);
    IShellLinkW_Release(l);
}
static void scanFolder(const WCHAR *dir, BOOL programs) {
    WCHAR path[1400];
    WIN32_FIND_DATAW f;
    if (!localPath(dir) || FAILED(StringCchPrintfW(path, N(path), L"%s\\*", dir)))
        return;
    HANDLE search = FindFirstFileW(path, &f);
    if (search == INVALID_HANDLE_VALUE)
        return;
    do {
        if (f.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_OFFLINE))
            continue;
        if (FAILED(StringCchPrintfW(path, N(path), L"%s\\%s", dir, f.cFileName)))
            continue;
        if (!(f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
            if (!_wcsicmp(PathFindExtensionW(f.cFileName), L".lnk"))
                readLink(path);
        } else if (programs && (StrStrIW(f.cFileName, L"Edge") || StrStrIW(f.cFileName, L"Chrome") ||
                                StrStrIW(f.cFileName, L"Brave") || StrStrIW(f.cFileName, L"Vivaldi")))
            scanFolder(path, FALSE);
    } while (FindNextFileW(search, &f));
    FindClose(search);
}
static void scan(void) {
    while (links)
        drop(&links);
    const int folders[] = {CSIDL_DESKTOPDIRECTORY, CSIDL_APPDATA, CSIDL_PROGRAMS,
                           CSIDL_COMMON_DESKTOPDIRECTORY};
    for (size_t k = 0; k < N(folders); k++) {
        WCHAR path[MAX_PATH + 128];
        if (FAILED(SHGetFolderPathW(NULL, folders[k] | CSIDL_FLAG_DONT_VERIFY, NULL, SHGFP_TYPE_CURRENT,
                                    path)))
            continue;
        if (folders[k] == CSIDL_APPDATA && FAILED(StringCchCatW(path, N(path), pinFolder)))
            continue;
        scanFolder(path, folders[k] == CSIDL_PROGRAMS);
    }
    lastScan = GetTickCount64();
}
// A packaged Edge PWA can have no .lnk anywhere. Read the installed app's
// manifest, not browser history/profile databases. Accept only a 32-letter
// extension ID, and only local ICO files under that exact app directory.
static BOOL edgeAppId(const WCHAR *id, WCHAR out[33]) {
    WCHAR family[256], names[2048], *pkgs[8], path[1024];
    const WCHAR *end = wcschr(id, L'!');
    if (!end || _wcsicmp(end, L"!App") || end - id < 24 || end - id >= 255 || end[-14] != L'_' ||
        end[-23] != L'-')
        return FALSE;
    if (FAILED(StringCchCopyNW(family, N(family), id, (size_t)(end - id))))
        return FALSE;
    UINT32 count = N(pkgs), size = N(names);
    if (GetPackagesByPackageFamily(family, &count, pkgs, &size, names) != ERROR_SUCCESS)
        return FALSE;
    for (UINT32 i = 0; i < count; i++) {
        size = N(path);
        if (GetPackagePathByFullName(pkgs[i], &size, path) != ERROR_SUCCESS || !localPath(path) ||
            FAILED(StringCchCatW(path, N(path), L"\\AppxManifest.xml")))
            continue;
        HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL, OPEN_EXISTING,
                               0, NULL);
        if (f == INVALID_HANDLE_VALUE)
            continue;
        char xml[16385];
        DWORD n = 0;
        BOOL ok = ReadFile(f, xml, sizeof(xml) - 1, &n, NULL);
        CloseHandle(f);
        if (!ok)
            continue;
        xml[n] = 0;
        const char *tag = strstr(xml, "--app-id=");
        if (!tag || !StrStrIA(xml, "msedge"))
            continue;
        tag += 9;
        if (strspn(tag, "abcdefghijklmnop") != 32)
            continue;
        for (int j = 0; j < 32; j++)
            out[j] = (WCHAR)tag[j];
        out[32] = 0;
        return TRUE;
    }
    return FALSE;
}
static Item *edgePackage(const WCHAR *id) {
    WCHAR key[33], base[MAX_PATH + 64], pattern[1400], res[1400];
    WIN32_FIND_DATAW profile, ico;
    if (!edgeAppId(id, key) ||
        FAILED(SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA | CSIDL_FLAG_DONT_VERIFY, NULL,
                                SHGFP_TYPE_CURRENT, base)) ||
        !localPath(base) || FAILED(StringCchCatW(base, N(base), L"\\Microsoft\\Edge\\User Data")))
        return NULL;
    if (FAILED(StringCchPrintfW(pattern, N(pattern), L"%s\\*", base)))
        return NULL;
    HANDLE profiles = FindFirstFileW(pattern, &profile);
    if (profiles == INVALID_HANDLE_VALUE)
        return NULL;
    Item *match = NULL;
    do {
        if (!(profile.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ||
            (profile.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ||
            (_wcsicmp(profile.cFileName, L"Default") && _wcsnicmp(profile.cFileName, L"Profile ", 8)))
            continue;
        if (FAILED(StringCchPrintfW(pattern, N(pattern), L"%s\\%s\\Web Applications\\_crx__%s\\*.ico", base,
                                    profile.cFileName, key)))
            continue;
        HANDLE icons = FindFirstFileW(pattern, &ico);
        if (icons == INVALID_HANDLE_VALUE)
            continue;
        FindClose(icons);
        if (ico.dwFileAttributes &
            (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_OFFLINE))
            continue;
        *PathFindFileNameW(pattern) = 0;
        if (SUCCEEDED(StringCchPrintfW(res, N(res), L"%s%s,0", pattern, ico.cFileName)))
            match = add(&links, 0, id, res);
    } while (!match && FindNextFileW(profiles, &profile));
    FindClose(profiles);
    return match;
}
static BOOL chromiumWindow(HWND w) {
    WCHAR cls[64];
    return w && IsWindowVisible(w) && GetAncestor(w, GA_ROOT) == w && GetClassNameW(w, cls, N(cls)) &&
           !wcscmp(cls, L"Chrome_WidgetWin_1") && !(GetWindowLongPtrW(w, GWL_EXSTYLE) & WS_EX_TOOLWINDOW);
}
static int processBrowser(DWORD pid) {
    WCHAR path[1024];
    DWORD size = N(path);
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!p)
        return -1;
    BOOL ok = QueryFullProcessImageNameW(p, 0, path, &size);
    CloseHandle(p);
    return ok ? browserOf(path, FALSE) : -1;
}
static IPropertyStore *windowStore(HWND w) {
    IPropertyStore *s = NULL;
    if (FAILED(SHGetPropertyStoreForWindow(w, &IID_IPropertyStore, (void **)&s)))
        return NULL;
    return s;
}
static BOOL setIcon(IPropertyStore *s, WCHAR *resource) {
    PROPVARIANT v = {0}; // VT_EMPTY removes only the icon property.
    if (resource) {
        v.vt = VT_LPWSTR;
        v.pwszVal = resource;
    }
    return SUCCEEDED(IPropertyStore_SetValue(s, &iconKey, &v)) && SUCCEEDED(IPropertyStore_Commit(s));
}
static BOOL stillOurs(Item *i, IPropertyStore *s) {
    WCHAR id[256], res[1056];
    DWORD pid = 0;
    GetWindowThreadProcessId(i->window, &pid);
    return i->pid == pid && property(s, &idKey, id, N(id)) && !_wcsicmp(id, i->id) &&
           property(s, &iconKey, res, N(res)) && !wcscmp(res, i->resource);
}
static void restore(void) {
    while (assigned) {
        IPropertyStore *s = windowStore(assigned->window);
        if (s) {
            if (stillOurs(assigned, s))
                setIcon(s, NULL);
            IPropertyStore_Release(s);
        }
        drop(&assigned);
    }
}
static void apply(HWND w, BOOL retry) {
    if (!chromiumWindow(w))
        return;
    DWORD pid = 0;
    GetWindowThreadProcessId(w, &pid);
    IPropertyStore *s = windowStore(w);
    if (!s)
        return;
    WCHAR id[256], res[1056];
    // An ordinary browser window or a window with a good icon is left alone.
    if (!property(s, &idKey, id, N(id)) || !*id) {
        if (retry)
            SetTimer(host, (UINT_PTR)w, 2000, NULL);
        goto done;
    }
    if (!property(s, &iconKey, res, N(res)) || *res)
        goto done;
    int browser = processBrowser(pid);
    if (browser < 0)
        goto done;
    if (!lastScan)
        scan();
    Item *icon = lookup(browser, id);
    if (!icon && browser == 0)
        icon = edgePackage(id);
    if (!icon && (StrStrIW(id, L"!App") || StrStrIW(id, L"_crx_")) && GetTickCount64() - lastScan > 15000) {
        scan();
        icon = lookup(browser, id);
    }
    if (!icon)
        goto done;
    DWORD check = 0;
    GetWindowThreadProcessId(w, &check);
    if (pid != check)
        goto done;
    Item **old = &assigned;
    while (*old) {
        if ((*old)->window == w || !IsWindow((*old)->window))
            drop(old);
        else
            old = &(*old)->next;
    }
    Item *record = add(&assigned, browser, id, icon->resource);
    if (record) {
        record->window = w;
        record->pid = pid;
        if (!setIcon(s, record->resource))
            drop(&assigned);
    }
done:
    IPropertyStore_Release(s);
}
static BOOL CALLBACK existing(HWND w, LPARAM param) {
    (void)param;
    apply(w, TRUE);
    return TRUE;
}
static void CALLBACK initialCheck(HWND h, UINT msg, UINT_PTR id, DWORD time) {
    (void)msg;
    (void)time;
    KillTimer(h, id);
    apply((HWND)id, TRUE);
}
static void schedule(HWND w, UINT delay) {
    if (chromiumWindow(w))
        SetTimer(host, (UINT_PTR)w, delay, initialCheck);
}
static void CALLBACK onEvent(HWINEVENTHOOK hook, DWORD event, HWND w, LONG object, LONG child, DWORD tid,
                             DWORD time) {
    (void)hook;
    (void)tid;
    (void)time;
    if (event == EVENT_SYSTEM_FOREGROUND || (object == OBJID_WINDOW && !child))
        schedule(w, 180);
}
static LRESULT CALLBACK windowProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (shellMsg && msg == shellMsg) {
        if (wp == HSHELL_WINDOWCREATED || wp == HSHELL_WINDOWREPLACED)
            schedule((HWND)lp, 900);
        if (wp == HSHELL_WINDOWDESTROYED) {
            KillTimer(h, (UINT_PTR)lp);
            for (Item **i = &assigned; *i; i = &(*i)->next)
                if ((*i)->window == (HWND)lp) {
                    drop(i);
                    break;
                }
        }
        return 0;
    }
    switch (msg) {
    case WM_TIMER:
        KillTimer(h, wp);
        apply((HWND)wp, FALSE);
        return 0;
    case WM_APP + 1:
        restore();
        scan();
        EnumWindows(existing, 0);
        return 0;
    case WM_CLOSE:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
#ifndef CHECK_LINKS
int WINAPI wWinMain(HINSTANCE instance, HINSTANCE prev, PWSTR args, int show) {
    (void)prev;
    (void)show;
    const WCHAR *commands[] = {L"Local\\WinRust.PwaIcons.Stop.1", L"Local\\WinRust.PwaIcons.Refresh.1"};
    for (int i = 0; i < 2; i++)
        if (!_wcsicmp(args, i ? L"--refresh" : L"--stop")) {
            HANDLE cmd = OpenEventW(EVENT_MODIFY_STATE, FALSE, commands[i]);
            if (!cmd)
                return 1;
            BOOL sent = SetEvent(cmd);
            CloseHandle(cmd);
            return sent ? 0 : 2;
        }
    HANDLE signal[2];
    signal[0] = CreateEventW(NULL, FALSE, FALSE, commands[0]);
    if (!signal[0] || GetLastError() == ERROR_ALREADY_EXISTS)
        return 0;
    signal[1] = CreateEventW(NULL, FALSE, FALSE, commands[1]);
    if (!signal[1])
        return 1;
    if (FAILED(CoInitializeEx(NULL, COINIT_APARTMENTTHREADED)))
        return 2;
    WNDCLASSW cls = {0};
    cls.lpfnWndProc = windowProc;
    cls.hInstance = instance;
    cls.lpszClassName = className;
    if (!RegisterClassW(&cls))
        return 3;
    host = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, className, L"PwaIcons", WS_POPUP, 0, 0, 0,
                           0, NULL, NULL, instance, NULL);
    if (!host)
        return 4;
    shellMsg = RegisterWindowMessageW(L"SHELLHOOK");
    BOOL shell = shellMsg && RegisterShellHookWindow(host);
    // Out-of-process events: no injection, no scanning loop. One-shot timers let Edge finish window setup.
    DWORD flags = WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS;
    HWINEVENTHOOK fg =
        SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, NULL, onEvent, 0, 0, flags);
    HWINEVENTHOOK shown =
        shell ? NULL : SetWinEventHook(EVENT_OBJECT_SHOW, EVENT_OBJECT_SHOW, NULL, onEvent, 0, 0, flags);
    if (!fg && !shown && !shell)
        return 5;
    EnumWindows(existing, 0);
    MSG msg;
    for (;;) {
        DWORD r = MsgWaitForMultipleObjectsEx(2, signal, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        if (r == WAIT_OBJECT_0 || r == WAIT_FAILED)
            break;
        if (r == WAIT_OBJECT_0 + 1) {
            SendMessageW(host, WM_APP + 1, 0, 0);
            continue;
        }
        if (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT)
                break;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    if (fg)
        UnhookWinEvent(fg);
    if (shown)
        UnhookWinEvent(shown);
    if (shell)
        DeregisterShellHookWindow(host);
    restore();
    while (links)
        drop(&links);
    DestroyWindow(host);
    CoUninitialize();
    CloseHandle(signal[1]);
    CloseHandle(signal[0]);
    return 0;
}
#else
int wmain(void) {
    if (FAILED(CoInitializeEx(NULL, COINIT_APARTMENTTHREADED)))
        return 2;
    scan();
    int n = 0;
    for (Item *i = links; i; i = i->next) {
        ++n;
        wprintf(L"%ls PWA #%d: local ICO, distinct app ID\n", browsers[i->browser], n);
    }
    while (links)
        drop(&links);
    CoUninitialize();
    return n ? 0 : 1;
}
#endif
