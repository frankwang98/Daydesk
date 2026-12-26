#define UNICODE
#define _UNICODE
#include <windows.h>
#include <shlobj.h>
#include <stdlib.h>
#include <stdio.h>
#include <wchar.h>
#include "controls.h"
#include "../Desk.h"

static BOOL ready, unsaved;

static void *allocate(size_t count, size_t size) {
    void *p = calloc(count, size);
    if (!p) {
        MessageBoxW(NULL, L"内存不足", L"Daydesk", MB_ICONERROR);
        ExitProcess(1);
    }
    return p;
}

static wchar_t *wide(const char *text) {
    int length = MultiByteToWideChar(CP_UTF8, 0, text, -1, NULL, 0);
    wchar_t *result = allocate(length, sizeof(wchar_t));
    MultiByteToWideChar(CP_UTF8, 0, text, -1, result, length);
    return result;
}

static const char *request(int action, size_t index, const wchar_t *value) {
    int length = WideCharToMultiByte(CP_UTF8, 0, value, -1, NULL, 0, NULL, NULL);
    char *text = allocate(length, 1);
    WideCharToMultiByte(CP_UTF8, 0, value, -1, text, length, NULL, NULL);
    const char *reply = desk(action, index, text);
    free(text);
    return reply;
}

static BOOL success(HWND dialog, const char *reply) {
    if (*reply == '=') return TRUE;
    wchar_t *error = wide(reply + 1);
    MessageBoxW(dialog, error, L"Daydesk", MB_ICONERROR);
    free(error);
    return FALSE;
}

static void refresh(HWND dialog, int selected) {
    HWND list = GetDlgItem(dialog, ID_TASKS);
    SendMessageW(list, LB_RESETCONTENT, 0, 0);
    int count = atoi(desk(DESK_COUNT, 0, "") + 1), done = 0;
    HDC dc = GetDC(list);
    HGDIOBJ previous = SelectObject(dc, (HFONT)SendMessageW(list, WM_GETFONT, 0, 0));
    int extent = 0;
    for (int i = 0; i < count; i++) {
        wchar_t *row = wide(desk(DESK_ITEM, i, "") + 1);
        BOOL checked = *row == L'+';
        done += checked;
        *row = checked ? L'☑' : L'☐';
        SendMessageW(list, LB_ADDSTRING, 0, (LPARAM)row);
        SIZE size;
        if (GetTextExtentPoint32W(dc, row, (int)wcslen(row), &size) && size.cx > extent)
            extent = size.cx;
        free(row);
    }
    SelectObject(dc, previous);
    ReleaseDC(list, dc);
    SendMessageW(list, LB_SETHORIZONTALEXTENT, extent + 8, 0);
    if (count) SendMessageW(list, LB_SETCURSEL, selected < count ? selected : count - 1, 0);
    wchar_t label[96];
    swprintf(label, 96, L"待办      已完成  %d / %d", done, count);
    SetDlgItemTextW(dialog, ID_PROGRESS, label);
}

static BOOL load(HWND dialog) {
    PWSTR root = NULL;
    if (FAILED(SHGetKnownFolderPath(&FOLDERID_LocalAppData, 0, NULL, &root))) {
        MessageBoxW(dialog, L"无法定位本地应用数据目录", L"Daydesk", MB_ICONERROR);
        return FALSE;
    }
    size_t capacity = wcslen(root) + 32;
    wchar_t *path = allocate(capacity, sizeof(wchar_t));
    swprintf(path, capacity, L"%ls\\Daydesk", root);
    CoTaskMemFree(root);
    if (!CreateDirectoryW(path, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) {
        free(path);
        MessageBoxW(dialog, L"无法创建数据目录", L"Daydesk", MB_ICONERROR);
        return FALSE;
    }
    wcscat(path, L"\\board.txt");
    const char *reply = request(DESK_LOAD, 0, path);
    free(path);
    if (!success(dialog, reply)) return FALSE;
    wchar_t *note = wide(reply + 1);
    size_t n = wcslen(note), j = 0;
    wchar_t *lines = allocate(2*n + 1, sizeof(wchar_t));
    for (size_t i = 0; i < n; i++) {
        if (note[i] == L'\n' && (!i || note[i-1] != L'\r')) lines[j++] = L'\r';
        lines[j++] = note[i];
    }
    SendDlgItemMessageW(dialog, ID_NOTE, EM_SETLIMITTEXT, 0, 0);
    SetDlgItemTextW(dialog, ID_NOTE, lines);
    free(lines);
    free(note);
    refresh(dialog, 0);
    return TRUE;
}

static void edit(HWND dialog, int action) {
    HWND control = GetDlgItem(dialog, action == DESK_ADD ? ID_DRAFT : ID_NOTE);
    int length = GetWindowTextLengthW(control);
    wchar_t *value = allocate((size_t)length + 1, sizeof(wchar_t));
    GetWindowTextW(control, value, length + 1);
    if (action == DESK_NOTE) {
        wchar_t *out = value;
        for (wchar_t *p = value; *p; p++)
            if (*p != L'\r' || p[1] != L'\n') *out++ = *p;
        *out = 0;
        const char *reply = request(action, 0, value);
        unsaved = *reply == '!';
        wchar_t *message = wide(unsaved ? reply + 1 : "已保存到本机");
        SetDlgItemTextW(dialog, ID_STATUS, message);
        free(message);
    } else if (length && success(dialog, request(action, 0, value))) {
        SetWindowTextW(control, L"");
        refresh(dialog, 0);
        SetFocus(control);
    }
    free(value);
}

static INT_PTR CALLBACK handler(HWND dialog, UINT message, WPARAM w, LPARAM l) {
    if (message == WM_INITDIALOG) {
        ready = load(dialog);
        if (!ready) EndDialog(dialog, 1);
        return TRUE;
    }
    if (message == WM_CLOSE || (message == WM_COMMAND && LOWORD(w) == IDCANCEL)) {
        if (!unsaved || MessageBoxW(dialog, L"随手记未保存，仍要退出吗？", L"Daydesk",
                                    MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) == IDYES)
            EndDialog(dialog, 0);
        return TRUE;
    }
    if (message != WM_COMMAND || !ready) return FALSE;
    int id = LOWORD(w);
    if (id == IDOK) edit(dialog, DESK_ADD);
    else if (id == ID_NOTE && HIWORD(w) == EN_CHANGE) edit(dialog, DESK_NOTE);
    else if (id == ID_TOGGLE || id == ID_REMOVE || (id == ID_TASKS && HIWORD(w) == LBN_DBLCLK)) {
        int index = (int)SendDlgItemMessageW(dialog, ID_TASKS, LB_GETCURSEL, 0, 0);
        if (index != LB_ERR && success(dialog, desk(id == ID_REMOVE ? DESK_REMOVE : DESK_TOGGLE, index, "")))
            refresh(dialog, index);
    } else return FALSE;
    return TRUE;
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE prev, LPSTR args, int show) {
    SetProcessDPIAware();
    return (int)DialogBoxW(instance, MAKEINTRESOURCEW(ID_DESK), NULL, handler);
}
