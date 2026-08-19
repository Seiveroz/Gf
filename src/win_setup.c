/* Dungeon Flicker (Fa) — self-extracting installer for Windows.
 *
 * The file is a small Win32 stub; the game .exe and the .ico are appended
 * right after the stub binary, followed by a 20-byte trailer:
 *     [gameSize u64 LE][iconSize u64 LE][magic u32 LE = 0x46445831]
 * At runtime it copies them to %LOCALAPPDATA%\DungeonFlicker and creates
 * Start-Menu + Desktop shortcuts. An "Uninstall" shortcut removes it. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <shlobj.h>
#include <shellapi.h>
#include <objbase.h>
#include <wchar.h>
#include <stdio.h>

#define MAGIC     0x46445831u
#define SM_APP    L"DungeonFlicker"                       /* start-menu entry  */
#define SM_UNINST L"Uninstall DungeonFlicker"
#define GAME_TITLE L"دونجون فلیکر"

static wchar_t g_installDir[MAX_PATH];

static BOOL get_special_folder(int csidl, wchar_t *out) {
    return SUCCEEDED(SHGetFolderPathW(NULL, csidl | CSIDL_FLAG_CREATE, NULL, 0, out));
}

static BOOL read_embedded(BYTE **game, DWORD *gameSize, BYTE **icon, DWORD *iconSize) {
    wchar_t self[MAX_PATH];
    if (!GetModuleFileNameW(NULL, self, MAX_PATH)) return FALSE;
    HANDLE f = CreateFileW(self, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return FALSE;
    LARGE_INTEGER fs;
    if (!GetFileSizeEx(f, &fs)) { CloseHandle(f); return FALSE; }
    if (fs.QuadPart < 12) { CloseHandle(f); return FALSE; }

    BYTE trailer[12];
    LARGE_INTEGER off; off.QuadPart = fs.QuadPart - 12;
    DWORD rd = 0;
    if (!SetFilePointerEx(f, off, NULL, FILE_BEGIN)) { CloseHandle(f); return FALSE; }
    if (!ReadFile(f, trailer, 12, &rd, NULL) || rd != 12) { CloseHandle(f); return FALSE; }

    DWORD gs = (DWORD)(trailer[0] | trailer[1] << 8 | trailer[2] << 16 | ((DWORD)trailer[3]) << 24);
    DWORD is = (DWORD)(trailer[4] | trailer[5] << 8 | trailer[6] << 16 | ((DWORD)trailer[7]) << 24);
    DWORD magic = trailer[8] | trailer[9] << 8 | trailer[10] << 16 | ((DWORD)trailer[11]) << 24;
    if (magic != MAGIC) { CloseHandle(f); return FALSE; }
    /* layout: [stub][game(gs)][icon(is)][trailer(12)] */
    LONGLONG iconStart = fs.QuadPart - 12 - is;
    LONGLONG gameStart = iconStart - gs;
    if (gameStart < 0 || iconStart < gameStart + gs) { CloseHandle(f); return FALSE; }

    off.QuadPart = gameStart;
    if (!SetFilePointerEx(f, off, NULL, FILE_BEGIN)) { CloseHandle(f); return FALSE; }
    BYTE *gb = (BYTE*)LocalAlloc(LMEM_FIXED, gs);
    if (!gb) { CloseHandle(f); return FALSE; }
    rd = 0;
    if (!ReadFile(f, gb, gs, &rd, NULL) || rd != gs) { LocalFree(gb); CloseHandle(f); return FALSE; }

    off.QuadPart = iconStart;
    if (!SetFilePointerEx(f, off, NULL, FILE_BEGIN)) { CloseHandle(f); return FALSE; }
    BYTE *ib = (BYTE*)LocalAlloc(LMEM_FIXED, is);
    if (!ib) { LocalFree(gb); CloseHandle(f); return FALSE; }
    rd = 0;
    if (!ReadFile(f, ib, is, &rd, NULL) || rd != is) { LocalFree(gb); LocalFree(ib); CloseHandle(f); return FALSE; }

    CloseHandle(f);
    *game = gb; *gameSize = gs; *icon = ib; *iconSize = is;
    return TRUE;
}

static BOOL write_file(const wchar_t *path, const BYTE *data, DWORD size) {
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return FALSE;
    DWORD wr = 0;
    BOOL ok = WriteFile(f, data, size, &wr, NULL) && wr == size;
    CloseHandle(f);
    return ok;
}

static BOOL copy_own_file_to(const wchar_t *dest) {
    wchar_t self[MAX_PATH];
    if (!GetModuleFileNameW(NULL, self, MAX_PATH)) return FALSE;
    return CopyFileW(self, dest, FALSE);
}

static BOOL create_shortcut(const wchar_t *target, const wchar_t *args,
                            const wchar_t *icon, const wchar_t *linkPath) {
    CoInitialize(NULL);
    IShellLinkW *sl = NULL;
    BOOL ok = FALSE;
    if (SUCCEEDED(CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER,
                                   &IID_IShellLinkW, (void**)&sl))) {
        sl->lpVtbl->SetPath(sl, target);
        if (args && args[0]) sl->lpVtbl->SetArguments(sl, args);
        wchar_t dir[MAX_PATH];
        wcscpy(dir, target);
        wchar_t *s = wcsrchr(dir, L'\\');
        if (s) *s = 0;
        sl->lpVtbl->SetWorkingDirectory(sl, dir);
        if (icon) sl->lpVtbl->SetIconLocation(sl, icon, 0);
        sl->lpVtbl->SetDescription(sl, GAME_TITLE);
        IPersistFile *pf = NULL;
        if (SUCCEEDED(sl->lpVtbl->QueryInterface(sl, &IID_IPersistFile, (void**)&pf))) {
            ok = SUCCEEDED(pf->lpVtbl->Save(pf, linkPath, TRUE));
            pf->lpVtbl->Release(pf);
        }
        sl->lpVtbl->Release(sl);
    }
    CoUninitialize();
    return ok;
}

static void remove_all_shortcuts(void) {
    wchar_t dir[MAX_PATH], lnk[MAX_PATH];
    if (get_special_folder(CSIDL_PROGRAMS, dir)) {
        wsprintfW(lnk, L"%s\\%s.lnk", dir, SM_APP);
        DeleteFileW(lnk);
        wsprintfW(lnk, L"%s\\%s.lnk", dir, SM_UNINST);
        DeleteFileW(lnk);
    }
    if (get_special_folder(CSIDL_DESKTOPDIRECTORY, dir)) {
        wsprintfW(lnk, L"%s\\%s.lnk", dir, SM_APP);
        DeleteFileW(lnk);
    }
}

static void do_uninstall(void) {
    remove_all_shortcuts();
    wchar_t app[MAX_PATH], pattern[MAX_PATH], fp[MAX_PATH];
    get_special_folder(CSIDL_LOCAL_APPDATA, app);
    wsprintfW(app, L"%s\\DungeonFlicker", app);
    wsprintfW(pattern, L"%s\\*", app);
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            wsprintfW(fp, L"%s\\%s", app, fd.cFileName);
            DeleteFileW(fp);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    RemoveDirectoryW(app);
    MessageBoxW(NULL, L"دونجون فلیکر با موفقیت حذف نصب شد.", L"حذف نصب", MB_OK | MB_ICONINFORMATION);
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE hPrev, LPWSTR lpCmd, int nShow) {
    (void)hInst; (void)hPrev; (void)nShow;
    if (lpCmd && (wcsstr(lpCmd, L"-u") || wcsstr(lpCmd, L"--uninstall"))) {
        do_uninstall();
        return 0;
    }

    BYTE *game = NULL, *icon = NULL;
    DWORD gs = 0, is = 0;
    if (!read_embedded(&game, &gs, &icon, &is)) {
        MessageBoxW(NULL, L"فایل نصبکننده خراب است.", L"خطا", MB_OK | MB_ICONERROR);
        return 1;
    }

    wchar_t app[MAX_PATH], start[MAX_PATH], desk[MAX_PATH];
    if (!get_special_folder(CSIDL_LOCAL_APPDATA, app)) { MessageBoxW(NULL,L"خطای سیستم.",L"خطا",MB_OK|MB_ICONERROR); return 1; }
    get_special_folder(CSIDL_PROGRAMS, start);
    get_special_folder(CSIDL_DESKTOPDIRECTORY, desk);
    wsprintfW(g_installDir, L"%s\\DungeonFlicker", app);
    wchar_t gamePath[MAX_PATH], iconPath[MAX_PATH], setupPath[MAX_PATH];
    wsprintfW(gamePath, L"%s\\DungeonFlicker.exe", g_installDir);
    wsprintfW(iconPath, L"%s\\DungeonFlicker.ico", g_installDir);
    wsprintfW(setupPath, L"%s\\setup.exe", g_installDir);

    for (wchar_t *p = g_installDir + 1; *p; p++)
        if (*p == L'\\') { *p = 0; CreateDirectoryW(g_installDir, NULL); *p = L'\\'; }
    CreateDirectoryW(g_installDir, NULL);

    BOOL ok = write_file(gamePath, game, gs) && write_file(iconPath, icon, is);
    LocalFree(game); LocalFree(icon);
    if (!ok) {
        MessageBoxW(NULL, L"نصب کامل نشد (عدم دسترسی به پوشهی نصب).", L"خطا", MB_OK | MB_ICONERROR);
        return 1;
    }
    copy_own_file_to(setupPath);          /* copy installer for uninstall */

    /* Start-Menu game shortcut + uninstall shortcut */
    wchar_t lnk[MAX_PATH];
    if (get_special_folder(CSIDL_PROGRAMS, start)) {
        wsprintfW(lnk, L"%s\\%s.lnk", start, SM_APP);
        create_shortcut(gamePath, NULL, iconPath, lnk);
        /* uninstall: run the copied installer with -u, then delete it + folder */
        wchar_t cmd[MAX_PATH];
        wsprintfW(cmd, L"%s\\uninstaller.cmd", g_installDir);
        wchar_t content[1200];
        swprintf(content, 1200,
            L"@echo off\r\n"
            L"taskkill /IM DungeonFlicker.exe /F >nul 2>nul\r\n"
            L"del /q \"%s\\DungeonFlicker.exe\" >nul 2>nul\r\n"
            L"del /q \"%s\\DungeonFlicker.ico\" >nul 2>nul\r\n"
            L"del /q \"%s\\setup.exe\" >nul 2>nul\r\n"
            L"rmdir /s /q \"%s\" >nul 2>nul\r\n"
            L"del \"%s\\%s.lnk\" >nul 2>nul\r\n"
            L"del \"%s\\%s.lnk\" >nul 2>nul\r\n"
            L"del \"%s\\%s.lnk\" >nul 2>nul\r\n",
            g_installDir, g_installDir, g_installDir, g_installDir,
            start, SM_APP, start, SM_UNINST, desk, SM_APP);
        /* write as UTF-8 (all content is ASCII) */
        size_t clen = wcslen(content);
        char *c8 = (char*)LocalAlloc(LMEM_FIXED, clen * 4 + 1);
        if (c8) {
            int n = WideCharToMultiByte(CP_UTF8, 0, content, (int)clen, c8, (int)(clen*4), NULL, NULL);
            if (n > 0) {
                HANDLE f = CreateFileW(cmd, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
                if (f != INVALID_HANDLE_VALUE) { DWORD wr=0; WriteFile(f, c8, n, &wr, NULL); CloseHandle(f); }
            }
            LocalFree(c8);
        }
        wsprintfW(lnk, L"%s\\%s.lnk", start, SM_UNINST);
        create_shortcut(cmd, NULL, NULL, lnk);
    }
    /* desktop shortcut */
    if (get_special_folder(CSIDL_DESKTOPDIRECTORY, desk)) {
        wsprintfW(lnk, L"%s\\%s.lnk", desk, SM_APP);
        create_shortcut(gamePath, NULL, iconPath, lnk);
    }

    wchar_t msg[512];
    swprintf(msg, 512,
        L"%s با موفقیت نصب شد.\r\n\r\nمسیر نصب:\r\n%s\r\n\r\n"
        L"میانبرها در استارت منو و دسکتاپ ایجاد شدند.",
        GAME_TITLE, g_installDir);
    MessageBoxW(NULL, msg, L"نصب کامل شد", MB_OK | MB_ICONINFORMATION);

    ShellExecuteW(NULL, L"open", gamePath, NULL, g_installDir, SW_SHOWNORMAL);
    return 0;
}
