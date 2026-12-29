// Developed by Neko Creative Technologies
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace PWGGrass
{
using Word = std::uint32_t;
struct Point { double X, Y, Z; };
struct Settings
{
	int ChunkX, ChunkY;
	Word Seed;
	double Size, Spacing, Density, PatchSize, MinimumZ, MaximumZ, MaxSlope, MinScale, MaxScale;
};

// Fixed integer mixing makes placement independent of scheduling and pool order.
inline Word Mix(Word V)
{
	V ^= V >> 16;
	V *= 0x7feb352du;
	V ^= V >> 15;
	V *= 0x846ca68bu;
	return V ^ (V >> 16);
}

inline double Unit(Word X, Word Y, Word Seed)
{
	return (Mix(Mix(X) ^ Mix(Y + 0x9e3779b9u) ^ Seed) >> 8) / 16777216.0;
}

/** Return the unique batch index, ordered from longest to shortest visibility. */
inline int Band(double Rank, double FarFraction, double MediumFraction)
{
	if (Rank < std::clamp(FarFraction, 0.0, 1.0)) return 0;
	return Rank < std::clamp(MediumFraction, 0.0, 1.0) ? 1 : 2;
}

// Continuous value noise shared by adjacent chunks.
inline double Patch(double X, double Y, Word Seed)
{
	const double I = std::floor(X), J = std::floor(Y);
	const Word A = static_cast<Word>(static_cast<std::int64_t>(I));
	const Word B = static_cast<Word>(static_cast<std::int64_t>(J));
	auto Ease = [](double T) { return T * T * (3 - 2 * T); };
	const double U = Ease(X - I), V = Ease(Y - J);
	auto Row = [&](Word K) { return Unit(A, K, Seed) * (1 - U) + Unit(A + 1, K, Seed) * U; };
	return Row(B) * (1 - V) + Row(B + 1) * V;
}

// One jittered candidate per cell. Project onto the actual accepted LOD, including stitched edges.
template<class ReadPoint, class EmitPoint>
void Generate(const Settings& S, int IndexCount, ReadPoint Read, EmitPoint Emit)
{
	if (!(S.Size > 0 && S.Spacing > 0 && S.PatchSize > 0 && S.Density > 0) || !std::isfinite(S.Size)) return;
	const int N = static_cast<int>(std::clamp(std::round(S.Size / S.Spacing), 1.0, 320.0));
	const double Step = S.Size / N, Half = S.Size * 0.5;
	const double Limit = std::tan(std::clamp(S.MaxSlope, 0.0, 89.0) * 0.017453292519943295);
	struct Cell { double X, Y; Word Key; bool Active; };
	std::vector<Cell> Cells;
	Cells.reserve(N * N);
	for (int Y = 0; Y < N; ++Y)
	{
		for (int X = 0; X < N; ++X)
		{
			const Word GX = Word(S.ChunkX) * Word(N) + Word(X);
			const Word GY = Word(S.ChunkY) * Word(N) + Word(Y);
			const double PX = (X + 0.1 + 0.8 * Unit(GX, GY, S.Seed)) * Step - Half;
			const double PY = (Y + 0.1 + 0.8 * Unit(GX, GY, S.Seed + 1)) * Step - Half;
			const double Noise = Patch((S.ChunkX * S.Size + PX) / S.PatchSize, (S.ChunkY * S.Size + PY) / S.PatchSize, S.Seed + 2);
			const double Chance = S.Density * std::clamp((Noise - 0.25) * 2.5, 0.0, 1.0);
			Cells.push_back({PX, PY, Word(Y * N + X), Unit(GX, GY, S.Seed + 3) < Chance});
		}
	}

	auto Bin = [&](double P) { return std::clamp(int(std::floor((P + Half) / Step)), 0, N - 1); };
	for (int I = 0; I + 2 < IndexCount; I += 3)
	{
		const Point A = Read(I), B = Read(I + 1), C = Read(I + 2);
		const double BX = B.X - A.X, BY = B.Y - A.Y, BZ = B.Z - A.Z;
		const double CX = C.X - A.X, CY = C.Y - A.Y, CZ = C.Z - A.Z;
		const double D = BX * CY - BY * CX;
		if (std::abs(D) < 1e-10) continue;
		const double NX = BY * CZ - BZ * CY, NY = BZ * CX - BX * CZ;
		if (NX * NX + NY * NY > Limit * Limit * D * D) continue;
		const int X0 = Bin(std::min({A.X,B.X,C.X})), X1 = Bin(std::max({A.X,B.X,C.X}));
		const int Y0 = Bin(std::min({A.Y,B.Y,C.Y})), Y1 = Bin(std::max({A.Y,B.Y,C.Y}));
		for (int Y = Y0; Y <= Y1; ++Y)
		{
			for (int X = X0; X <= X1; ++X)
			{
				Cell& P = Cells[Y * N + X];
				if (!P.Active) continue;
				const double U = ((P.X - A.X) * CY - (P.Y - A.Y) * CX) / D;
				const double V = (BX * (P.Y - A.Y) - BY * (P.X - A.X)) / D;
				if (U < -1e-8 || V < -1e-8 || U + V > 1.00000001) continue;
				P.Active = false;
				const double Z = A.Z + U * BZ + V * CZ;
				if (Z <= S.MinimumZ || Z >= S.MaximumZ) continue;
				const Word GX = Word(S.ChunkX) * Word(N) + Word(X), GY = Word(S.ChunkY) * Word(N) + Word(Y);
				const double Scale = S.MinScale + (S.MaxScale - S.MinScale) * Unit(GX, GY, S.Seed + 4);
				Emit(P.Key, Point{P.X, P.Y, Z}, 360 * Unit(GX, GY, S.Seed + 5), Scale, Unit(GX, GY, S.Seed + 6));
			}
		}
	}
}
}
