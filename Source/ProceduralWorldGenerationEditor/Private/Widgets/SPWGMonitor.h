// Developed by Neko Creative Technologies

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class SPWGMonitor : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPWGMonitor)
	{
	}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

private:
	TSharedRef<SWidget> BuildHeader();
	TSharedRef<SWidget> BuildToolbar();
	TSharedRef<SWidget> BuildContent();
	TSharedRef<SWidget> BuildFooter();
};