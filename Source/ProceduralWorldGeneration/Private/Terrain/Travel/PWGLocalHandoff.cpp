// Developed by Neko Creative Technologies
#include "Terrain/Travel/PWGLocalHandoff.h"
#include "Hydrology/PWGTravelCorridor.h"
#include "Terrain/Actors/PWGTerrainManager.h"
#include "Terrain/Actors/PWGTerrainChunk.h"
#include "Components/PrimitiveComponent.h"
#include "NavigationSystem.h"
#include "NavigationData.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"

UPWGLocalHandoff* UPWGTravelCorridor::RequestLocalHandoff(double DistanceCm, FName SurfaceId,
	const FPWGLocalNavigationSettings& NavigationSettings, AActor* SourceOwner, FString& Error)
{
	Error.Reset();
	auto* Manager = Cast<APWGTerrainManager>(GetOuter());
	if (!IsValid(Manager) || !IsCurrent() || !IsValid(SourceOwner) || SourceOwner->GetWorld() != Manager->GetWorld())
	{
		Error = TEXT("A current route and a live streaming owner in the same world are required.");
		return nullptr;
	}
	if (!FMath::IsFinite(NavigationSettings.StreamingRadiusCm) || NavigationSettings.StreamingRadiusCm < 0 ||
		!FMath::IsFinite(NavigationSettings.AgentRadiusCm) || NavigationSettings.AgentRadiusCm <= 0 ||
		!FMath::IsFinite(NavigationSettings.AgentHeightCm) || NavigationSettings.AgentHeightCm < 2 * NavigationSettings.AgentRadiusCm ||
		!FMath::IsFinite(NavigationSettings.SupportToleranceCm) || NavigationSettings.SupportToleranceCm <= 0 ||
		!FMath::IsFinite(NavigationSettings.NavHeightToleranceCm) || NavigationSettings.NavHeightToleranceCm <= 0 ||
		NavigationSettings.NavHeightToleranceCm >= NavigationSettings.AgentHeightCm ||
		!FMath::IsFinite(NavigationSettings.MaxSlopeDegrees) || NavigationSettings.MaxSlopeDegrees < 0 || NavigationSettings.MaxSlopeDegrees >= 90)
	{
		Error = TEXT("Invalid local navigation settings.");
		return nullptr;
	}

	FVector2D XY = FVector2D::ZeroVector;
	bool bFound = false;
	double Progress = 0;
	for (int32 Leg = 1; Leg < Path.Num(); ++Leg)
	{
		const int32 From = bCallerReversed ? Path.Num() - Leg : Leg - 1;
		const int32 To = bCallerReversed ? From - 1 : From + 1;
		const double Length = FVector2D::Distance(Path[From], Path[To]);
		if (DistanceCm >= Progress && DistanceCm <= Progress + Length)
		{
			XY = FMath::Lerp(Path[From], Path[To], (DistanceCm - Progress) / Length);
			bFound = true;
			break;
		}
		Progress += Length;
	}
	if (!bFound)
	{
		Error = TEXT("Distance lies outside the submitted route.");
		return nullptr;
	}

	TOptional<double> Elevation;
	bool bTerrain = SurfaceId.IsNone();
	if (!bTerrain)
	{
		for (const auto& Section : AuthoredTravel.CenterSections)
		{
			if (Section.SurfaceId != SurfaceId || DistanceCm < Section.DistanceCm.X || DistanceCm > Section.DistanceCm.Y) continue;
			const double Span = Section.DistanceCm.Y - Section.DistanceCm.X;
			const double Alpha = Span > 0 ? (DistanceCm - Section.DistanceCm.X) / Span : 0.;
			const double Z = FMath::Lerp(Section.ElevationCm.X, Section.ElevationCm.Y, Alpha);
			if (Elevation.IsSet() && !FMath::IsNearlyEqual(Elevation.GetValue(), Z, UE_KINDA_SMALL_NUMBER))
			{
				Error = TEXT("Surface ID has multiple elevations at this point.");
				return nullptr;
			}
			Elevation = Z;
			bTerrain = Section.bTerrainSupported;
		}
		if (!Elevation.IsSet())
		{
			Error = TEXT("Requested surface does not cover this point on the centerline.");
			return nullptr;
		}
	}
	FTerrainStreamingSource Source;
	Source.WorldLocation = FVector(XY, Elevation.Get(0.));
	Source.Radius = NavigationSettings.StreamingRadiusCm;
	Source.Priority = NavigationSettings.Priority;
	Source.bRequiresNavigation = true;
	const FGuid Lease = Manager->RegisterStreamingSource(Source, SourceOwner);
	if (!Lease.IsValid())
	{
		Error = TEXT("Unable to acquire local streaming source.");
		return nullptr;
	}
	auto* Handle = NewObject<UPWGLocalHandoff>(Manager);
	Handle->Manager = Manager;
	Handle->Route = this;
	Handle->SourceOwner = SourceOwner;
	Handle->Settings = NavigationSettings;
	Handle->Target = Source.WorldLocation;
	Handle->SurfaceId = SurfaceId;
	Handle->bTerrainSupported = bTerrain;
	Handle->Lease = Lease;
	return Handle;
}

EPWGLocalHandoffState UPWGLocalHandoff::CheckResume(FVector& Feet)
{
	using EState = EPWGLocalHandoffState;
	Feet = FVector::ZeroVector;
	if (bStale) return EState::Stale;
	if (!Lease.IsValid()) return EState::Released;
	auto* M = Manager.Get();
	if (!M || !SourceOwner.IsValid() || !Route || !Route->IsCurrent())
	{
		bStale = true;
		Release();
		return EState::Stale;
	}
	if (!M->IsLocationReady(Target, ETerrainReadinessType::Collision)) return EState::WaitingTerrain;
	FVector Expected = Target;
	if (SurfaceId.IsNone())
	{
		FTerrainSurfaceData Ground;
		if (!M->TryGetTerrainSurfaceData(FVector2D(Target), Ground)) return EState::WaitingTerrain;
		Expected.Z = Ground.Height;
	}

	auto* World = M->GetWorld();
	FCollisionQueryParams Query(SCENE_QUERY_STAT(PWGLocalHandoff), true);
	// The lifetime owner may itself own the deck. Only ignore a moving pawn.
	if (SourceOwner->IsA<APawn>()) Query.AddIgnoredActor(SourceOwner.Get());
	const FVector Probe = FVector::UpVector * Settings.SupportToleranceCm;
	FHitResult Hit;
	if (!World->LineTraceSingleByChannel(Hit, Expected + Probe, Expected - Probe, Settings.CollisionChannel, Query))
		return EState::WaitingSupport;
	const auto* Component = Hit.GetComponent();
	const bool bMatches = bTerrainSupported ? Hit.GetActor() == M->GetChunkAtLocation(Expected) :
		Component && Component->ComponentHasTag(SurfaceId);
	if (!bMatches || Hit.bStartPenetrating) return EState::WaitingSupport;
	if (Hit.ImpactNormal.Z < FMath::Cos(FMath::DegreesToRadians(Settings.MaxSlopeDegrees))) return EState::Blocked;

	const float HalfHeight = Settings.AgentHeightCm * .5f;
	// Raise the capsule by the amount needed for its rounded bottom to clear the local slope.
	const double Lift = Settings.AgentRadiusCm * (1. / Hit.ImpactNormal.Z - 1.) + .1;
	const FVector Center = Hit.ImpactPoint + FVector::UpVector * (HalfHeight + Lift);
	if (World->OverlapBlockingTestByChannel(Center, FQuat::Identity, Settings.CollisionChannel,
		FCollisionShape::MakeCapsule(Settings.AgentRadiusCm, HalfHeight), Query)) return EState::Blocked;

	auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	if (!Nav || UNavigationSystemV1::IsNavigationBeingBuiltOrLocked(World)) return EState::WaitingNavigation;
	FNavAgentProperties Agent;
	Agent.AgentRadius = Settings.AgentRadiusCm;
	Agent.AgentHeight = Settings.AgentHeightCm;
	const auto* Data = Nav->GetNavDataForProps(Agent, Hit.ImpactPoint);
	FNavLocation Location;
	const FVector Extent(Settings.AgentRadiusCm, Settings.AgentRadiusCm, Settings.NavHeightToleranceCm);
	if (!Data || Data->GetConfig().AgentRadius < Settings.AgentRadiusCm ||
		Data->GetConfig().AgentHeight < Settings.AgentHeightCm || !Nav->ProjectPointToNavigation(Hit.ImpactPoint, Location, Extent, Data) ||
		FVector::DistSquaredXY(Location.Location, Hit.ImpactPoint) > UE_KINDA_SMALL_NUMBER ||
		FMath::Abs(Location.Location.Z - Hit.ImpactPoint.Z) > Settings.NavHeightToleranceCm)
		return EState::WaitingNavigation;

	Feet = Center - FVector::UpVector * HalfHeight;
	return EState::Ready;
}

void UPWGLocalHandoff::Release()
{
	if (Lease.IsValid() && Manager.IsValid()) Manager->UnregisterStreamingSource(Lease);
	Lease.Invalidate();
	Route = nullptr;
}

void UPWGLocalHandoff::BeginDestroy()
{
	Release();
	Super::BeginDestroy();
}
