#pragma once

#include "DockingFeature/Docking.h"
#include "sync/SyncEngine.h"
#include <functional>
#include <string>
#include <windows.h>

class SyncPanel {
public:
    void init(HINSTANCE hInst, HWND nppHandle);
    HWND create();
    void destroy();
    bool isVisible() const { return _visible; }
    void display(bool show);
    void toggle();

    void setLocalDir(const std::wstring& dir) { _localDir = dir; }
    void setStatus(const std::wstring& s);
    void showReport(const nppis::SyncReport& rep);
    void refreshConflicts();

    HWND getHSelf() const { return _hSelf; }
    DockedWidgetData& data() { return _data; }

    std::function<void()> onSyncNow;
    std::function<void(const std::wstring& absPath)> onOpenConflict;
    std::function<void(bool visible)> onVisibilityChange;

private:
    static INT_PTR CALLBACK dlgProc(HWND, UINT, WPARAM, LPARAM);
    void layout();
    void openSelectedConflict();

    HWND _hSelf = nullptr;
    HINSTANCE _hInst = nullptr;
    HWND _hNpp = nullptr;
    bool _visible = false;
    std::wstring _localDir;
    DockedWidgetData _data{};
};
