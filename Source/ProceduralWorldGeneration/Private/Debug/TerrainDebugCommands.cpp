// Developed by Neko Creative Technologies

#include "Debug/TerrainDebugCommands.h"

#include "Debug/TerrainDebugComponent.h"
#include "Debug/TerrainDebugSettings.h"
#include "Generation/TerrainManager.h"

#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Containers/UnrealString.h"

TArray<IConsoleObject*> FTerrainDebugCommands::RegisteredCommands;

void FTerrainDebugCommands::Register()
{
#if !UE_BUILD_SHIPPING

	if (!RegisteredCommands.IsEmpty())
	{
		return;
	}

	RegisterBoolCommand(TEXT("pwg.Debug"), TEXT("Enable or disable terrain debugging."), &FTerrainDebugSettings::bEnabled);
	RegisterBoolCommand(TEXT("pwg.Debug.Bounds"), TEXT("Toggle chunk boundaries."), &FTerrainDebugSettings::bDrawChunkBounds);
	RegisterBoolCommand(TEXT("pwg.Debug.Coordinates"), TEXT("Toggle chunk coordinates."), &FTerrainDebugSettings::bDrawChunkCoordinates);
	RegisterBoolCommand(TEXT("pwg.Debug.LOD"), TEXT("Toggle chunk LOD labels."), &FTerrainDebugSettings::bDrawChunkLOD);
	RegisterBoolCommand(TEXT("pwg.Debug.Generation"), TEXT("Toggle generation state labels."), &FTerrainDebugSettings::bDrawGenerationState);
	RegisterBoolCommand(TEXT("pwg.Debug.Collision"), TEXT("Toggle collision visualization."), &FTerrainDebugSettings::bDrawCollisionState);
	RegisterBoolCommand(TEXT("pwg.Debug.Sources"), TEXT("Toggle streaming source visualization."), &FTerrainDebugSettings::bDrawStreamingSources);
	RegisterBoolCommand(TEXT("pwg.Debug.Retention"), TEXT("Toggle retention distance visualization."), &FTerrainDebugSettings::bDrawRetentionDistance);
	RegisterBoolCommand(TEXT("pwg.Debug.ViewDistance"), TEXT("Toggle view distance visualization."), &FTerrainDebugSettings::bDrawViewDistance);
	RegisterBoolCommand(TEXT("pwg.Debug.Stats"), TEXT("Toggle runtime statistics."), &FTerrainDebugSettings::bShowRuntimeStatistics);
	RegisterBoolCommand(TEXT("pwg.Debug.Foreground"), TEXT("Toggle foreground debug drawing."), &FTerrainDebugSettings::bDrawInForeground);

	RegisterBoolCommand(TEXT("pwg.Debug.CurrentChunk"), TEXT("Toggle current chunk screen information."), &FTerrainDebugSettings::bShowCurrentChunk);
	RegisterBoolCommand(TEXT("pwg.Debug.SurfaceTint"), TEXT("Toggle terrain surface debug tint."), &FTerrainDebugSettings::bDrawSurfaceTint);

	RegisterFloatCommand(TEXT("pwg.Debug.LineThickness"), TEXT("Set debug line thickness."), &FTerrainDebugSettings::LineThickness, 0.f);
	RegisterFloatCommand(TEXT("pwg.Debug.TextScale"), TEXT("Set world debug text scale."), &FTerrainDebugSettings::TextScale, 0.1f);
	RegisterFloatCommand(TEXT("pwg.Debug.Distance"), TEXT("Set maximum debug drawing distance."), &FTerrainDebugSettings::DebugDrawDistance, 0.f);
	RegisterFloatCommand(TEXT("pwg.Debug.RefreshInterval"), TEXT("Set debug refresh interval."), &FTerrainDebugSettings::RefreshInterval, 0.01f);
	RegisterFloatCommand(TEXT("pwg.Debug.VerticalOffset"), TEXT("Set debug drawing vertical offset."), &FTerrainDebugSettings::VerticalOffset, -TNumericLimits<float>::Max());

	RegisterFloatCommand(TEXT("pwg.Debug.ScreenTextScale"), TEXT("Set screen debug text scale."), &FTerrainDebugSettings::ScreenTextScale, 0.1f);
	RegisterFloatCommand(TEXT("pwg.Debug.TintStrength"), TEXT("Set terrain debug tint strength."), &FTerrainDebugSettings::SurfaceTintStrength, 0.f);

	RegisterColorModeCommand();

#endif
}

void FTerrainDebugCommands::Unregister()
{
	for (IConsoleObject* Command : RegisteredCommands)
	{
		if (Command)
		{
			IConsoleManager::Get().UnregisterConsoleObject(Command, false);
		}
	}

	RegisteredCommands.Reset();
}

void FTerrainDebugCommands::RegisterBoolCommand(const TCHAR* Name, const TCHAR* Help, bool FTerrainDebugSettings::* Property)
{
	IConsoleObject* Command = IConsoleManager::Get().RegisterConsoleCommand(
		Name,
		Help,
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda(
			[Property](const TArray<FString>& Args, UWorld* World)
			{
				ExecuteBoolCommand(Args, World, Property);
			}),
		ECVF_Default);

	if (Command)
	{
		RegisteredCommands.Add(Command);
	}
}

void FTerrainDebugCommands::RegisterFloatCommand(const TCHAR* Name, const TCHAR* Help, float FTerrainDebugSettings::* Property, float MinValue)
{
	IConsoleObject* Command = IConsoleManager::Get().RegisterConsoleCommand(
		Name,
		Help,
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda(
			[Property, MinValue](const TArray<FString>& Args, UWorld* World)
			{
				ExecuteFloatCommand(Args, World, Property, MinValue);
			}),
		ECVF_Default);

	if (Command)
	{
		RegisteredCommands.Add(Command);
	}
}

void FTerrainDebugCommands::ExecuteBoolCommand(const TArray<FString>& Args, UWorld* World, bool FTerrainDebugSettings::* Property)
{
	if (Args.IsEmpty())
	{
		ApplyToDebugSettings(World, [Property](FTerrainDebugSettings& Settings)
		{
			Settings.*Property = !(Settings.*Property);
		});

		return;
	}

	if (Args.Num() != 1)
	{
		UE_LOG(LogTemp, Warning, TEXT("PWG Debug: Expected 0, 1, true, false or no argument."));
		return;
	}

	const FString& Argument = Args[0];

	const bool bEnable = Argument == TEXT("1") || Argument.Equals(TEXT("true"), ESearchCase::IgnoreCase);
	const bool bDisable = Argument == TEXT("0") || Argument.Equals(TEXT("false"), ESearchCase::IgnoreCase);

	if (!bEnable && !bDisable)
	{
		UE_LOG(LogTemp, Warning, TEXT("PWG Debug: Invalid boolean argument."));
		return;
	}

	ApplyToDebugSettings(World, [Property, bEnable](FTerrainDebugSettings& Settings)
	{
		Settings.*Property = bEnable;
	});
}

void FTerrainDebugCommands::ExecuteFloatCommand(const TArray<FString>& Args, UWorld* World, float FTerrainDebugSettings::* Property, float MinValue)
{
	if (Args.Num() != 1)
	{
		UE_LOG(LogTemp, Warning, TEXT("PWG Debug: Expected one numeric argument."));
		return;
	}

	float Value = 0.f;

	if (!LexTryParseString(Value, *Args[0]) || !FMath::IsFinite(Value))
	{
		UE_LOG(LogTemp, Warning, TEXT("PWG Debug: Invalid numeric argument."));
		return;
	}

	Value = FMath::Max(MinValue, Value);

	ApplyToDebugSettings(World, [Property, Value](FTerrainDebugSettings& Settings)
	{
		Settings.*Property = Value;
	});
}

void FTerrainDebugCommands::ApplyToDebugSettings(UWorld* World, TFunctionRef<void(FTerrainDebugSettings&)> Modifier)
{
	check(IsInGameThread());

	if (!IsValid(World) || !World->IsGameWorld())
	{
		UE_LOG(LogTemp, Warning, TEXT("PWG Debug: No valid gameplay world."));
		return;
	}

	int32 ModifiedComponents = 0;

	for (TActorIterator<ATerrainManager> It(World); It; ++It)
	{
		ATerrainManager* Manager = *It;

		if (!IsValid(Manager))
		{
			continue;
		}

		UTerrainDebugComponent* DebugComponent = Manager->GetTerrainDebugComponent();

		if (!IsValid(DebugComponent))
		{
			continue;
		}

		FTerrainDebugSettings Settings = DebugComponent->GetDebugSettings();

		Modifier(Settings);

		DebugComponent->SetDebugSettings(Settings);

		++ModifiedComponents;
	}

	UE_LOG(LogTemp, Log, TEXT("PWG Debug: Updated %d terrain debug components."), ModifiedComponents);
}

void FTerrainDebugCommands::RegisterColorModeCommand()
{
	IConsoleObject* Command = IConsoleManager::Get().RegisterConsoleCommand(
		TEXT("pwg.Debug.ColorMode"),
		TEXT("Set chunk boundary color mode: Visibility, LOD, Generation."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&FTerrainDebugCommands::ExecuteColorModeCommand),
		ECVF_Default);

	if (Command)
	{
		RegisteredCommands.Add(Command);
	}
}

void FTerrainDebugCommands::ExecuteColorModeCommand(const TArray<FString>& Args, UWorld* World)
{
	if (Args.Num() != 1)
	{
		UE_LOG(LogTemp, Warning, TEXT("PWG Debug: Expected Visibility, LOD or Generation."));
		return;
	}

	const FString& Argument = Args[0];

	ETerrainDebugColorMode ColorMode;

	if (Argument.Equals(TEXT("Visibility"), ESearchCase::IgnoreCase))
	{
		ColorMode = ETerrainDebugColorMode::Visibility;
	}
	else if (Argument.Equals(TEXT("LOD"), ESearchCase::IgnoreCase))
	{
		ColorMode = ETerrainDebugColorMode::LOD;
	}
	else if (Argument.Equals(TEXT("Generation"), ESearchCase::IgnoreCase))
	{
		ColorMode = ETerrainDebugColorMode::GenerationState;
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("PWG Debug: Invalid color mode."));
		return;
	}

	ApplyToDebugSettings(World, [ColorMode](FTerrainDebugSettings& Settings)
	{
		Settings.ColorMode = ColorMode;
	});
}