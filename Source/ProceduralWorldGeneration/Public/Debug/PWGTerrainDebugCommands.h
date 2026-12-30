// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"

class IConsoleObject;
struct FTerrainDebugSettings;

class FPWGTerrainDebugCommands
{
public:
	static void Register();
	static void Unregister();

private:
	static TArray<IConsoleObject*> RegisteredCommands;

	static void RegisterBoolCommand(const TCHAR* Name, const TCHAR* Help, bool FTerrainDebugSettings::* Property);

	static void RegisterFloatCommand(const TCHAR* Name, const TCHAR* Help, float FTerrainDebugSettings::* Property, float MinValue);

	static void ExecuteBoolCommand(const TArray<FString>& Args, UWorld* World, bool FTerrainDebugSettings::* Property);

	static void ExecuteFloatCommand(const TArray<FString>& Args, UWorld* World, float FTerrainDebugSettings::* Property, float MinValue);

	static void ApplyToDebugSettings(UWorld* World, TFunctionRef<void(FTerrainDebugSettings&)> Modifier);
	
	static void RegisterColorModeCommand();

	static void ExecuteColorModeCommand(const TArray<FString>& Args, UWorld* World);
	
	static void RegisterInspectorCommands();
	static void RegisterModifierCommands();

	static void ExecuteInspectorModeCommand(const TArray<FString>& Args, UWorld* World);

	static void ExecuteInspectAtCommand(const TArray<FString>& Args, UWorld* World);
};
