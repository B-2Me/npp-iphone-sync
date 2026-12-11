#include "PluginDefinition.h"
#include "SyncPanel.h"
#include "menuCmdID.h"
#include "resource.h"
#include "sync/Settings.h"
#include "sync/SyncWorker.h"
#include "sync/Util.h"
#include <filesystem>
#include <memory>

FuncItem funcItem[nbFunc];
NppData nppData;

namespace fs = std::filesystem;

static HMODULE g_module = nullptr;
static std::unique_ptr<nppis::SyncWorker> g_worker;
static nppis::Settings g_settings;
static fs::path g_iniPath, g_stateFile, g_logFile;
static SyncPanel g_panel;
static constexpr int kAutoSyncIdx = 2;
static constexpr int kPanelIdx = 5;
static bool g_ready = false;

static void setStatus(const std::wstring& msg)
{
    std::wstring text = L"iPhone Sync: " + msg;
    ::SendMessage(nppData._nppHandle, NPPM_SETSTATUSBAR, STATUSBAR_DOC_TYPE, (LPARAM)text.c_str());
}

void pluginInit(HANDLE hModule)
{
    g_module = (HMODULE)hModule;
}

void pluginCleanUp()
{
    onNppShutdown();
}

void commandMenuInit()
{
    setCommand(0, TEXT("Sync now"),                   cmdSyncNow,        NULL, false);
    setCommand(1, TEXT("Send current file to phone"), cmdSendCurrent,    NULL, false);
    setCommand(2, TEXT("Auto-sync"),                  cmdToggleAutoSync, NULL, false);
    setCommand(3, TEXT("Open remote folder"),         cmdOpenRemote,     NULL, false);
    setCommand(4, TEXT("Settings..."),                cmdOpenSettings,   NULL, false);
    setCommand(5, TEXT("Sync panel"),                 cmdTogglePanel,    NULL, false);
}

void commandMenuCleanUp()
{
}

bool setCommand(size_t index, const TCHAR *cmdName, PFUNCPLUGINCMD pFunc, ShortcutKey *sk, bool checkOnInit)
{
    if (index >= nbFunc || !pFunc) return false;
    lstrcpy(funcItem[index]._itemName, cmdName);
    funcItem[index]._pFunc = pFunc;
    funcItem[index]._init2Check = checkOnInit;
    funcItem[index]._pShKey = sk;
    return true;
}

static void startWorker()
{
    g_worker = std::make_unique<nppis::SyncWorker>(
        g_settings, g_stateFile, g_logFile,
        [](const std::wstring& m) { setStatus(m); },
        [](const nppis::SyncReport& r) { g_panel.showReport(r); });
    g_worker->start();
}

void onNppReady()
{
    wchar_t cfg[MAX_PATH] = {0};
    ::SendMessage(nppData._nppHandle, NPPM_GETPLUGINSCONFIGDIR, _countof(cfg), (LPARAM)cfg);
    fs::path cfgDir = cfg;
    g_iniPath = cfgDir / L"NppIphoneSync.ini";
    g_stateFile = cfgDir / L"NppIphoneSync.state";
    g_logFile = cfgDir / L"NppIphoneSync.log";

    if (!fs::exists(g_iniPath))
        nppis::writeDefaultSettings(g_iniPath.wstring());
    g_settings = nppis::loadSettings(g_iniPath.wstring());
    if (g_settings.localDir.empty())
        g_settings.localDir = nppis::defaultLocalDir();

    // reflect auto_sync in the menu check mark (cmdIDs are valid post-READY)
    ::SendMessage(nppData._nppHandle, NPPM_SETMENUITEMCHECK,
        funcItem[kAutoSyncIdx]._cmdID, g_settings.autoSync ? TRUE : FALSE);

    g_ready = true;
    nppis::logLine(g_logFile, L"plugin ready; remote_dir=" +
        (g_settings.remoteDir.empty() ? std::wstring(L"(unset)") : g_settings.remoteDir));

    g_panel.init((HINSTANCE)g_module, nppData._nppHandle);
    g_panel.setLocalDir(g_settings.localDir);
    g_panel.onSyncNow = [] { cmdSyncNow(); };
    g_panel.onOpenConflict = [](const std::wstring& p) {
        ::SendMessage(nppData._nppHandle, NPPM_DOOPEN, 0, (LPARAM)p.c_str());
    };
    g_panel.onVisibilityChange = [](bool v) {
        ::SendMessage(nppData._nppHandle, NPPM_SETMENUITEMCHECK,
            funcItem[kPanelIdx]._cmdID, v ? TRUE : FALSE);
    };
    if (HWND h = g_panel.create()) {
        DockedWidgetData& d = g_panel.data();
        d.hClient = h;
        d.pszName = NPP_PLUGIN_NAME;
        d.dlgID = kPanelIdx;
        d.uMask = DWS_ICONTAB | DWS_DF_CONT_RIGHT;
        d.hIconTab = (HICON)::LoadImageW((HINSTANCE)g_module,
            MAKEINTRESOURCEW(IDI_NPPSYNC), IMAGE_ICON, 16, 16, 0);
        d.pszModuleName = L"NppIphoneSync.dll";
        ::SendMessage(nppData._nppHandle, NPPM_DMMREGASDCKDLG, 0, (LPARAM)&d);
    }

    if (g_settings.remoteDir.empty()) {
        setStatus(L"remote_dir not set - choose 'Settings...' in the iPhone Sync menu");
        return;
    }
    startWorker();
}

void onNppFileSaved(UINT_PTR bufferId)
{
    if (!g_ready) return;

    wchar_t path[4096] = {0};
    ::SendMessage(nppData._nppHandle, NPPM_GETFULLPATHFROMBUFFERID, bufferId, (LPARAM)path);
    if (!path[0]) return;

    // the settings INI opened in NPP itself was saved -> reload + restart worker
    if (_wcsicmp(path, g_iniPath.wstring().c_str()) == 0) {
        g_settings = nppis::loadSettings(g_iniPath.wstring());
        if (g_settings.localDir.empty())
            g_settings.localDir = nppis::defaultLocalDir();
        g_panel.setLocalDir(g_settings.localDir);
        g_worker.reset();
        ::SendMessage(nppData._nppHandle, NPPM_SETMENUITEMCHECK,
            funcItem[kAutoSyncIdx]._cmdID, g_settings.autoSync ? TRUE : FALSE);
        if (!g_settings.remoteDir.empty()) startWorker();
        setStatus(L"settings reloaded");
        nppis::logLine(g_logFile, L"settings reloaded from INI");
        return;
    }

    if (!g_worker || !g_settings.autoSync || !g_settings.syncOnSave) return;
    if (g_settings.localDir.empty()) return;
    if (nppis::isUnderDir(g_settings.localDir, path))
        g_worker->requestSync();
}

void onNppShutdown()
{
    g_ready = false;
    g_worker.reset(); // joins the worker thread
    g_panel.destroy();
}

//--- menu commands ---------------------------------------------------------

void cmdSyncNow()
{
    if (g_worker) {
        g_worker->requestSync();
        setStatus(L"sync requested");
    } else {
        ::MessageBoxW(nppData._nppHandle,
            L"remote_dir is not configured.\nSet it in Plugins > iPhone Sync > Settings...",
            L"iPhone Sync", MB_OK | MB_ICONINFORMATION);
    }
}

void cmdSendCurrent()
{
    wchar_t path[4096] = {0};
    ::SendMessage(nppData._nppHandle, NPPM_GETFULLCURRENTPATH, _countof(path), (LPARAM)path);
    if (!path[0]) {
        ::MessageBoxW(nppData._nppHandle, L"No file on disk - save the document first.",
            L"iPhone Sync", MB_OK | MB_ICONINFORMATION);
        return;
    }
    if (g_worker) {
        g_worker->requestPushFile(path);
        setStatus(std::wstring(L"sending ") + fs::path(path).filename().wstring());
    } else {
        ::MessageBoxW(nppData._nppHandle,
            L"remote_dir is not configured.\nSet it in Plugins > iPhone Sync > Settings...",
            L"iPhone Sync", MB_OK | MB_ICONINFORMATION);
    }
}

void cmdToggleAutoSync()
{
    g_settings.autoSync = !g_settings.autoSync;
    nppis::saveSettings(g_iniPath.wstring(), g_settings);
    ::SendMessage(nppData._nppHandle, NPPM_SETMENUITEMCHECK,
        funcItem[kAutoSyncIdx]._cmdID, g_settings.autoSync ? TRUE : FALSE);
    setStatus(g_settings.autoSync ? L"auto-sync ON" : L"auto-sync OFF");
    nppis::logLine(g_logFile, g_settings.autoSync ? L"auto-sync enabled" : L"auto-sync disabled");
}

void cmdOpenRemote()
{
    if (!g_settings.remoteDir.empty())
        ::ShellExecuteW(nppData._nppHandle, L"explore", g_settings.remoteDir.c_str(),
            nullptr, nullptr, SW_SHOW);
    else
        setStatus(L"remote_dir not set");
}

void cmdOpenSettings()
{
    if (!fs::exists(g_iniPath))
        nppis::writeDefaultSettings(g_iniPath.wstring());
    ::SendMessage(nppData._nppHandle, NPPM_DOOPEN, 0, (LPARAM)g_iniPath.wstring().c_str());
}

void cmdTogglePanel()
{
    g_panel.toggle();
}
