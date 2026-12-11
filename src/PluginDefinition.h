// Plugin glue for NppIphoneSync — structure follows the official
// Notepad++ plugin template (GPL-2.0, Don HO).
#ifndef PLUGINDEFINITION_H
#define PLUGINDEFINITION_H

#include "PluginInterface.h"

const TCHAR NPP_PLUGIN_NAME[] = TEXT("iPhone Sync");
const int nbFunc = 6;

void pluginInit(HANDLE hModule);
void pluginCleanUp();
void commandMenuInit();
void commandMenuCleanUp();
bool setCommand(size_t index, const TCHAR *cmdName, PFUNCPLUGINCMD pFunc,
                ShortcutKey *sk = NULL, bool checkOnInit = false);

// notification handlers invoked from beNotified
void onNppReady();
void onNppFileSaved(UINT_PTR bufferId);
void onNppShutdown();

// menu commands
void cmdSyncNow();
void cmdSendCurrent();
void cmdToggleAutoSync();
void cmdOpenRemote();
void cmdOpenSettings();
void cmdTogglePanel();

#endif // PLUGINDEFINITION_H
