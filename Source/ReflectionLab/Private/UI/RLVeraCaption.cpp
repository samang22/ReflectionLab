#include "UI/RLVeraCaption.h"
#include "Blueprint/WidgetTree.h"
#include "Components/AudioComponent.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ScaleBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Framework/RLGameInstance.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundWave.h"
#include "TimerManager.h"

namespace
{
	FString BalanceCaption(FString Line, int32 FontSize)
	{
		Line.TrimStartAndEndInline();
		bool bKorean = false;
		for (TCHAR Ch : Line) { if (Ch >= 0xac00 && Ch <= 0xd7a3) { bKorean = true; break; } }
		if (Line.Len() * FontSize < (bKorean ? 740 : 1150)) { return Line; }
		const int32 Mid = Line.Len() / 2;
		for (int32 Offset = 0; Offset < Mid / 2; ++Offset)
		{
			for (int32 Index : {Mid - Offset, Mid + Offset})
			{
				if (Line[Index] == ' ')
				{
					Line[Index] = '\n';
					return Line;
				}
			}
		}
		return Line;
	}
}

void URLVeraCaption::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	auto* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
	WidgetTree->RootWidget = Canvas;
	auto* Scale = WidgetTree->ConstructWidget<UScaleBox>();
	Scale->SetStretch(EStretch::ScaleToFit);
	Scale->SetStretchDirection(EStretchDirection::DownOnly);
	auto* Position = Canvas->AddChildToCanvas(Scale);
	Position->SetAnchors(FAnchors(.13f, .91f, .87f, .91f));
	Position->SetAlignment(FVector2D(0.f, .5f));
	Position->SetOffsets(FMargin(0, 0, 0, 150));
	Panel = WidgetTree->ConstructWidget<UBorder>();
	Scale->SetContent(Panel);
	Panel->SetBrushColor(FLinearColor(.003f, .012f, .02f, .81f));
	Panel->SetPadding(FMargin(26, 9));
	auto* Stack = WidgetTree->ConstructWidget<UVerticalBox>();
	Panel->SetContent(Stack);
	auto* Speaker = WidgetTree->ConstructWidget<UTextBlock>();
	Speaker->SetText(FText::AsCultureInvariant(TEXT("VERA   /   FACILITY AUDIO")));
	Speaker->SetColorAndOpacity(FLinearColor(.13f, .91f, 1.f));
	auto Font = Speaker->GetFont();
	Font.Size = 14;
	Speaker->SetFont(Font);
	Stack->AddChildToVerticalBox(Speaker)->SetHorizontalAlignment(HAlign_Center);
	Caption = WidgetTree->ConstructWidget<UTextBlock>();
	Caption->SetJustification(ETextJustify::Center);
	Caption->SetColorAndOpacity(FLinearColor::White);
	Stack->AddChildToVerticalBox(Caption)->SetPadding(FMargin(0, 4, 0, 0));
}

bool URLVeraCaption::StartLine(const FRLVeraLine& Line, USoundWave* Sound, TConstArrayView<USoundWave*> FollowUps,
	bool bTimeFragments)
{
	if (Audio && Priority >= Line.Priority) { return false; }
	auto* Next = UGameplayStatics::CreateSound2D(this, Sound);
	if (!Next) { return false; }
	StopLine();
	English = Line.English;
	Korean = Line.Korean;
	Priority = Line.Priority;
	bTimedSequence = bTimeFragments;
	for (USoundWave* Wave : FollowUps) { Remaining.Add(Wave); }
	Refresh();
	SetIndicators(true);
	PlayClip(Next);
	return true;
}

void URLVeraCaption::PlayClip(UAudioComponent* Clip)
{
	Audio = Clip;
	Audio->bIsUISound = false;
	// Waiting for an audio-thread completion per digit adds several mixer buffers to a countdown.
	// These short clips have baked-in pauses. The final clip still controls the caption lifetime.
	if (bTimedSequence && !Remaining.IsEmpty() && Audio->GetSound()->GetDuration() > 0.f)
	{
		GetWorld()->GetTimerManager().SetTimer(CaptionTimer, this, &ThisClass::FinishLine,
			Audio->GetSound()->GetDuration(), false);
	}
	else { Audio->OnAudioFinished.AddDynamic(this, &ThisClass::FinishLine); }
	UE_LOG(LogTemp, Verbose, TEXT("VERA clip: %s"), *GetNameSafe(Audio->GetSound()));
	Audio->Play();
}

void URLVeraCaption::Refresh()
{
	const auto* Game = GetGameInstance<URLGameInstance>();
	if (!Game || !Caption) { return; }
	Panel->SetBrushColor(FLinearColor(.003f,.012f,.02f,Game->Options.CaptionOpacity));
	const int32 Size = 21 + 5 * Game->GetSubtitleSize();
	auto Font = Caption->GetFont();
	Font.Size = Size;
	Caption->SetFont(Font);
	const FString& Line = Game->GetGameLanguage() == TEXT("ko") && !Korean.TrimStartAndEnd().IsEmpty() ? Korean : English;
	Caption->SetText(FText::FromString(BalanceCaption(Line.Replace(TEXT("\r"),TEXT(" ")).Replace(TEXT("\n"),TEXT(" ")), Size)));
	SetVisibility(Game->AreSubtitlesEnabled() ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}

void URLVeraCaption::SetIndicators(bool bLit)
{
	TArray<AActor*> Lamps;
	UGameplayStatics::GetAllActorsWithTag(this, TEXT("VeraLamp"), Lamps);
	for (auto* Lamp : Lamps) { Lamp->SetActorHiddenInGame(!bLit); }
}

void URLVeraCaption::FinishLine()
{
	Audio = nullptr;
	if (!Remaining.IsEmpty())
	{
		if (auto* Next = UGameplayStatics::CreateSound2D(this, Remaining[0].Get()))
		{
			Remaining.RemoveAt(0, 1, EAllowShrinking::No);
			PlayClip(Next);
			return;
		}
		Remaining.Reset();
	}
	SetIndicators(false);
	GetWorld()->GetTimerManager().SetTimer(CaptionTimer, this, &ThisClass::HideCaption, .5f);
}

void URLVeraCaption::HideCaption()
{
	RemoveFromParent();
}

void URLVeraCaption::StopLine()
{
	Remaining.Reset();
	if (GetWorld()) { GetWorld()->GetTimerManager().ClearTimer(CaptionTimer); }
	if (Audio)
	{
		Audio->OnAudioFinished.RemoveDynamic(this, &ThisClass::FinishLine);
		Audio->Stop();
		Audio = nullptr;
		if (GetWorld()) { SetIndicators(false); }
	}
}

void URLVeraCaption::NativeDestruct()
{
	StopLine();
	if (auto* Game = GetGameInstance<URLGameInstance>(); Game && Game->VeraCaption.Get() == this)
	{
		Game->VeraCaption.Reset();
	}
	Super::NativeDestruct();
}
