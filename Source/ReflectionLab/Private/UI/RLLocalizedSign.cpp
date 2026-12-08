#include "UI/RLLocalizedSign.h"

#include "Framework/Application/SlateApplication.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Text/STextBlock.h"

URLWorldLabelComponent::URLWorldLabelComponent()
{
	SetDrawAtDesiredSize(true);
	SetPivot(FVector2D(0.5, 0.5));
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetCanEverAffectNavigation(false);
	SetCastShadow(false);
}

void URLWorldLabelComponent::SetLabel(const FText& Text, const FLinearColor& Color, float WorldSize)
{
	if (FSlateApplication::IsInitialized())
	{
		SetSlateWidget(SNew(STextBlock)
			.Text(Text)
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", FMath::Max(1, FMath::RoundToInt(WorldSize))))
			.ColorAndOpacity(Color)
			.Justification(ETextJustify::Center));
	}
}

ARLLocalizedSign::ARLLocalizedSign()
{
	WorldLabel = CreateDefaultSubobject<URLWorldLabelComponent>(TEXT("WorldLabel"));
	SetRootComponent(WorldLabel);
}

void ARLLocalizedSign::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	UpdateLabel();
}

void ARLLocalizedSign::BeginPlay()
{
	Super::BeginPlay();
	UpdateLabel();
}

void ARLLocalizedSign::UpdateLabel()
{
	WorldLabel->SetLabel(Label, LabelColor, WorldSize);
}
