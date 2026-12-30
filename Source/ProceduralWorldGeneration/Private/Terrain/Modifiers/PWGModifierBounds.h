// Developed by Neko Creative Technologies
#pragma once
#include "Terrain/Modifiers/PWGModifierLibrary.h"

namespace PWGRegistry
{
	FBox2D Footprint(const FPWGModifierRecord& Record);
	double Margin(const FPWGModifierProfile& Profile);
}
