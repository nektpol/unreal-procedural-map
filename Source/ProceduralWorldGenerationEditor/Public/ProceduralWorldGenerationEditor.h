// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"

class SDockTab;
class FSpawnTabArgs;
class FPWGMonitorSession;

class FProceduralWorldGenerationEditorModule : public IModuleInterface
{
public:
    virtual void StartupModule() override;
    virtual void ShutdownModule() override;

private:
    static const FName MonitorTabName;

    TSharedPtr<FPWGMonitorSession> MonitorSession;

    void RegisterMenus();

    void OpenMonitorWindow();

    TSharedRef<SDockTab> SpawnMonitorTab(const FSpawnTabArgs& SpawnTabArgs);
};