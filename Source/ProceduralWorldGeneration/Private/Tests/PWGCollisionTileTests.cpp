// Developed by Neko Creative Technologies
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "NoiseMap/PWGNoiseMap.h"
#include "Terrain/Geometry/PWGTerrainMeshData.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPWGCollisionTileTest,"PWG.Generation.Collision.Tiles",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPWGCollisionTileTest::RunTest(const FString& Parameters)
{
	auto Map = FNoiseMap::GenerateNoiseMap(33,33,FNoiseMapGenerationParameters(117,80.f,4,.5f,2.f,FVector2D(13,-61)));
	FRichCurve Curve;
	Curve.AddKey(0,0);
	Curve.AddKey(1,1);
	FTerrainMeshData Mesh(Map,100,100,Curve);
	Mesh.PartitionCollision(3);
	if (!TestEqual(TEXT("Uneven subdivision"),Mesh.CollisionTiles.Num(),9)) return false;
	const auto& Faces = Mesh.GetTriangles();
	TSet<FIntVector> Remaining;
	for (int32 I=0; I<Faces.Num(); I+=3) Remaining.Add(FIntVector(Faces[I],Faces[I+1],Faces[I+2]));
	for (const auto& Tile : Mesh.CollisionTiles)
	{
		FProcMeshSection Section;
		Section.bEnableCollision = true;
		TArray<int32> Source;
		for (const auto& V : Tile.Vertices)
		{
			Source.Add(Mesh.GetVertices().Find(V));
			Section.ProcVertexBuffer.AddDefaulted_GetRef().Position = V;
		}
		for (int32 Index : Tile.Indices) Section.ProcIndexBuffer.Add(Index);
		for (int32 I=0; I<Tile.Indices.Num(); I+=3)
		{
			const int32* T = Tile.Indices.GetData()+I;
			if (!Remaining.Remove(FIntVector(Source[T[0]],Source[T[1]],Source[T[2]]))) return false;
		}
		TestTrue(TEXT("Reuse exact body"),Tile.Matches(Section));
		Section.ProcVertexBuffer[0].Position.Z += 1;
		TestFalse(TEXT("Reject changed height"),Tile.Matches(Section));
		Section.ProcVertexBuffer[0].Position = Tile.Vertices[0];
		Swap(Section.ProcIndexBuffer[0],Section.ProcIndexBuffer[1]);
		TestFalse(TEXT("Reject changed winding"),Tile.Matches(Section));
	}
	TestTrue(TEXT("All faces including stitched edges covered once"),Remaining.IsEmpty());
	Mesh.PartitionCollision(1);
	TestTrue(TEXT("Opt out"),Mesh.CollisionTiles.IsEmpty());
	FTerrainMeshData Coarse(Map,100,100,Curve,1);
	Coarse.PartitionCollision(3);
	TestTrue(TEXT("Coarse stays whole"),Coarse.CollisionTiles.IsEmpty());
	return true;
}
#endif
