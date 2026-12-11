#include "SyncPanel.h"
#include "Notepad_plus_msgs.h"
#include "resource.h"
#include <algorithm>
#include <filesystem>
#include <vector>

namespace fs = std::filesystem;

void SyncPanel::init(HINSTANCE hInst, HWND nppHandle)
{
    _hInst = hInst;
    _hNpp = nppHandle;
}

HWND SyncPanel::create()
{
    _hSelf = ::CreateDialogParamW(_hInst, MAKEINTRESOURCEW(IDD_SYNCPANEL),
        _hNpp, dlgProc, reinterpret_cast<LPARAM>(this));
    return _hSelf;
}

void SyncPanel::destroy()
{
    if (_hSelf) ::DestroyWindow(_hSelf);
    _hSelf = nullptr;
}

void SyncPanel::display(bool show)
{
    if (!_hSelf) return;
    ::SendMessageW(_hNpp, show ? NPPM_DMMSHOW : NPPM_DMMHIDE, 0, (LPARAM)_hSelf);
    if (show) refreshConflicts();
}

void SyncPanel::toggle()
{
    display(!_visible);
}

void SyncPanel::setStatus(const std::wstring& s)
{
    if (_hSelf)
        ::SetDlgItemTextW(_hSelf, IDC_LBL_STATUS, s.c_str());
}

void SyncPanel::showReport(const nppis::SyncReport& rep)
{
    if (!_hSelf) return;
    HWND lb = ::GetDlgItem(_hSelf, IDC_LST_ACTIVITY);
    for (const auto& m : rep.messages)
        ::SendMessageW(lb, LB_ADDSTRING, 0, (LPARAM)m.c_str());
    int n = (int)::SendMessageW(lb, LB_GETCOUNT, 0, 0);
    while (n > 200) { ::SendMessageW(lb, LB_DELETESTRING, 0, 0); --n; }
    ::SendMessageW(lb, LB_SETTOPINDEX, (WPARAM)(n > 0 ? n - 1 : 0), 0);
    setStatus(rep.summary());
    refreshConflicts();
}

void SyncPanel::refreshConflicts()
{
    if (!_hSelf || _localDir.empty()) return;
    HWND lb = ::GetDlgItem(_hSelf, IDC_LST_CONFLICTS);
    ::SendMessageW(lb, LB_RESETCONTENT, 0, 0);
    fs::path cdir = fs::path(_localDir) / L".conflicts";
    std::error_code ec;
    std::vector<fs::directory_entry> items;
    for (auto& e : fs::directory_iterator(cdir, ec))
        if (e.is_regular_file(ec)) items.push_back(e);
    std::sort(items.begin(), items.end(),
        [](auto& a, auto& b) { return a.last_write_time() > b.last_write_time(); });
    for (auto& e : items)
        ::SendMessageW(lb, LB_ADDSTRING, 0,
            (LPARAM)e.path().filename().wstring().c_str());
    ::SetDlgItemTextW(_hSelf, IDC_LBL_CONFLICTS,
        (L"Conflicts (" + std::to_wstring(items.size()) + L"):").c_str());
}

void SyncPanel::openSelectedConflict()
{
    HWND lb = ::GetDlgItem(_hSelf, IDC_LST_CONFLICTS);
    int sel = (int)::SendMessageW(lb, LB_GETCURSEL, 0, 0);
    if (sel < 0) return;
    wchar_t name[512] = {0};
    ::SendMessageW(lb, LB_GETTEXT, sel, (LPARAM)name);
    if (name[0] && onOpenConflict)
        onOpenConflict((fs::path(_localDir) / L".conflicts" / name).wstring());
}

void SyncPanel::layout()
{
    if (!_hSelf) return;
    RECT rc; ::GetClientRect(_hSelf, &rc);
    int w = rc.right, h = rc.bottom, m = 7;
    ::MoveWindow(::GetDlgItem(_hSelf, IDC_LBL_STATUS), 48, m + 1, w - 55, 10, TRUE);
    int btnY = h - 26, lbl2Y = btnY - 12;
    int conflH = (int)((h - 60) * 0.40);
    int conflTop = lbl2Y + 12 - conflH;
    ::MoveWindow(::GetDlgItem(_hSelf, IDC_LBL_CONFLICTS), m, lbl2Y, 100, 10, TRUE);
    ::MoveWindow(::GetDlgItem(_hSelf, IDC_LST_CONFLICTS), m, conflTop < m + 20 ? m + 20 : conflTop, w - 2 * m, conflH, TRUE);
    ::MoveWindow(::GetDlgItem(_hSelf, IDC_LST_ACTIVITY), m, m + 12, w - 2 * m,
        (conflTop < m + 20 ? m + 20 : conflTop) - m - 14, TRUE);
    int bw = (w - 2 * m - 12) / 3;
    ::MoveWindow(::GetDlgItem(_hSelf, IDC_BTN_SYNC), m, btnY, bw, 15, TRUE);
    ::MoveWindow(::GetDlgItem(_hSelf, IDC_BTN_OPEN), m + bw + 6, btnY, bw, 15, TRUE);
    ::MoveWindow(::GetDlgItem(_hSelf, IDC_BTN_REFRESH), m + 2 * (bw + 6), btnY, bw, 15, TRUE);
}

INT_PTR CALLBACK SyncPanel::dlgProc(HWND hDlg, UINT msg, WPARAM wp, LPARAM lp)
{
    SyncPanel* self = msg == WM_INITDIALOG
        ? reinterpret_cast<SyncPanel*>(lp)
        : reinterpret_cast<SyncPanel*>(::GetWindowLongPtrW(hDlg, GWLP_USERDATA));
    if (!self) return FALSE;
    if (msg == WM_INITDIALOG) ::SetWindowLongPtrW(hDlg, GWLP_USERDATA, lp);

    switch (msg) {
    case WM_INITDIALOG:
        self->_hSelf = hDlg;
        return TRUE;
    case WM_SIZE:
        self->layout();
        return TRUE;
    case WM_SHOWWINDOW:
        self->_visible = wp != 0;
        if (self->onVisibilityChange) self->onVisibilityChange(self->_visible);
        if (wp) self->refreshConflicts();
        return TRUE;
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDC_BTN_SYNC:
            if (self->onSyncNow) self->onSyncNow();
            return TRUE;
        case IDC_BTN_OPEN:
            self->openSelectedConflict();
            return TRUE;
        case IDC_BTN_REFRESH:
            self->refreshConflicts();
            return TRUE;
        case IDC_LST_CONFLICTS:
            if (HIWORD(wp) == LBN_DBLCLK) { self->openSelectedConflict(); return TRUE; }
            break;
        }
        break;
    }
    return FALSE;
}
