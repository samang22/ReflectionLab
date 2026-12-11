#include "Framework/RLRoomCameraBounds.h"
#include "Components/BoxComponent.h"

ARLRoomCameraBounds::ARLRoomCameraBounds(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	Tags.Add(TEXT("CameraBounds"));

#if WITH_EDITORONLY_DATA
	BoundsPreview = CreateEditorOnlyDefaultSubobject<UBoxComponent>(TEXT("BoundsPreview"));
	if (BoundsPreview)
	{
		BoundsPreview->SetupAttachment(GetRootComponent());
		// Tracking limits use world axes. Keep the outline flat and above the floor.
		BoundsPreview->SetUsingAbsoluteRotation(true);
		BoundsPreview->InitBoxExtent(FVector(HalfExtentPerScale, HalfExtentPerScale, 8.0));
		BoundsPreview->SetCollisionProfileName(TEXT("NoCollision"));
		BoundsPreview->SetGenerateOverlapEvents(false);
		BoundsPreview->SetCanEverAffectNavigation(false);
		BoundsPreview->SetHiddenInGame(true);
		BoundsPreview->bDrawOnlyIfSelected = false;
		BoundsPreview->ShapeColor = FColor(245, 185, 60);
		BoundsPreview->SetLineThickness(14.0f);
	}
#endif
}

ARLCombatCameraFrame::ARLCombatCameraFrame(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	Tags.Remove(TEXT("CameraBounds"));
	Tags.Add(TEXT("CombatCameraFrame"));
#if WITH_EDITORONLY_DATA
	if (BoundsPreview) { BoundsPreview->ShapeColor = FColor(80, 230, 165); }
#endif
}
