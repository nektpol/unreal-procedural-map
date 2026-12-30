// Developed by Neko Creative Technologies

#include "ProceduralWorldGenerationEditor.h"

#include "Widgets/SPWGMonitor.h"
#include "Widgets/SPWGBiomeAtlas.h"
#include "Widgets/SPWGHydrologyAtlas.h"
#include "HAL/IConsoleManager.h"
#include "PWGBiomeTravel.h"

#include "Framework/Docking/TabManager.h"
#include "Framework/Commands/UIAction.h"
#include "Widgets/Docking/SDockTab.h"
#include "ToolMenus.h"
#include "Monitoring/PWGMonitorSession.h"

#define LOCTEXT_NAMESPACE "FProceduralWorldGenerationEditorModule"

const FName FProceduralWorldGenerationEditorModule::MonitorTabName(TEXT("PWGMonitor"));
static const FName BiomeTabName(TEXT("PWGBiomeAtlas"));
static const FName HydrologyTabName(TEXT("PWGHydrologyAtlas"));

static void OpenHydrologyAtlas()
{
	FGlobalTabmanager::Get()->TryInvokeTab(HydrologyTabName);
}

static FAutoConsoleCommand HydrologyAtlasCommand(TEXT("pwg.HydrologyAtlas"),
	TEXT("Open the regional hydrology inspector."),FConsoleCommandDelegate::CreateStatic(&OpenHydrologyAtlas));

void FProceduralWorldGenerationEditorModule::StartupModule()
{
	MonitorSession = MakeShared<FPWGMonitorSession>();

	MonitorSession->Initialize();

	FGlobalTabmanager::Get()->RegisterNomadTabSpawner(HydrologyTabName, FOnSpawnTab::CreateLambda([](const FSpawnTabArgs&)
	{
		return SNew(SDockTab).TabRole(ETabRole::NomadTab)[SNew(SPWGHydrologyAtlas)];
	})).SetDisplayName(LOCTEXT("HydrologyTitle", "PWG Hydrology Atlas")).SetMenuType(ETabSpawnerMenuType::Hidden);

	FGlobalTabmanager::Get()->RegisterNomadTabSpawner(BiomeTabName, FOnSpawnTab::CreateLambda([](const FSpawnTabArgs&)
	{
		return SNew(SDockTab).TabRole(ETabRole::NomadTab)[SNew(SPWGBiomeAtlas)];
	})).SetDisplayName(LOCTEXT("BiomeAtlasTitle", "PWG Biome Atlas")).SetMenuType(ETabSpawnerMenuType::Hidden);

	FGlobalTabmanager::Get()->RegisterNomadTabSpawner(
		MonitorTabName,
		FOnSpawnTab::CreateRaw(this, &FProceduralWorldGenerationEditorModule::SpawnMonitorTab))
		.SetDisplayName(LOCTEXT("MonitorTabTitle", "PWG Monitor"))
		.SetTooltipText(LOCTEXT("MonitorTabTooltip", "Monitor procedural world generation performance."))
		.SetMenuType(ETabSpawnerMenuType::Hidden);

	UToolMenus::RegisterStartupCallback(
		FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FProceduralWorldGenerationEditorModule::RegisterMenus));
}

void FProceduralWorldGenerationEditorModule::ShutdownModule()
{
	PWGBiomeTravel::Shutdown();
	if (auto Tab=FGlobalTabmanager::Get()->FindExistingLiveTab(HydrologyTabName)) Tab->RequestCloseTab();
	FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(HydrologyTabName);
	UToolMenus::UnRegisterStartupCallback(this);
	UToolMenus::UnregisterOwner(this);

	const TSharedPtr<SDockTab> ExistingTab = FGlobalTabmanager::Get()->FindExistingLiveTab(MonitorTabName);

	if (ExistingTab.IsValid())
	{
		ExistingTab->RequestCloseTab();
	}

	FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(MonitorTabName);
	if (auto Tab = FGlobalTabmanager::Get()->FindExistingLiveTab(BiomeTabName)) Tab->RequestCloseTab();
	FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(BiomeTabName);

	if (MonitorSession.IsValid())
	{
		MonitorSession->Shutdown();

		MonitorSession.Reset();
	}
}

void FProceduralWorldGenerationEditorModule::RegisterMenus()
{
	FToolMenuOwnerScoped OwnerScoped(this);

	UToolMenu* Menu = UToolMenus::Get()->ExtendMenu(TEXT("LevelEditor.MainMenu.Window"));

	if (!Menu)
	{
		return;
	}

	FToolMenuSection& Section = Menu->FindOrAddSection(TEXT("ProceduralWorldGeneration"));

	Section.AddMenuEntry(TEXT("OpenPWGHydrology"), LOCTEXT("HydrologyAtlas", "PWG Hydrology Atlas"),
		LOCTEXT("HydrologyHint", "Inspect connected drainage, basins and rivers on the selected manager."),
		FSlateIcon(), FUIAction(FExecuteAction::CreateStatic(&OpenHydrologyAtlas)));

	Section.AddMenuEntry(TEXT("OpenPWGBiomes"), LOCTEXT("BiomeAtlas", "PWG Biome Atlas"),
		LOCTEXT("BiomeAtlasTip", "Preview climate and biome distribution for the selected terrain manager."),
		FSlateIcon(), FUIAction(FExecuteAction::CreateLambda([]() { FGlobalTabmanager::Get()->TryInvokeTab(BiomeTabName); })));

	Section.AddMenuEntry(
		TEXT("OpenPWGMonitor"),
		LOCTEXT("OpenMonitorLabel", "PWG Monitor"),
		LOCTEXT("OpenMonitorTooltip", "Open the Procedural World Generation monitoring window."),
		FSlateIcon(),
		FUIAction(FExecuteAction::CreateRaw(this, &FProceduralWorldGenerationEditorModule::OpenMonitorWindow)));
}

void FProceduralWorldGenerationEditorModule::OpenMonitorWindow()
{
	FGlobalTabmanager::Get()->TryInvokeTab(MonitorTabName);
}

TSharedRef<SDockTab> FProceduralWorldGenerationEditorModule::SpawnMonitorTab(const FSpawnTabArgs& SpawnTabArgs)
{
	return SNew(SDockTab)
		.TabRole(ETabRole::NomadTab)
		[
			SNew(SPWGMonitor)
			.MonitorSession(MonitorSession)
		];
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FProceduralWorldGenerationEditorModule, ProceduralWorldGenerationEditor)
