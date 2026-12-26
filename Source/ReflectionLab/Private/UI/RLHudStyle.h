#pragma once

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"

namespace RLHud
{
	inline const FLinearColor Cyan(.09f,.88f,.98f);
	inline const FLinearColor Dim(.58f,.74f,.81f);
	inline const FLinearColor Amber(1.f,.56f,.09f);
	inline const FLinearColor Danger(1.f,.2f,.12f);
	inline const FLinearColor Violet(.86f,.36f,1.f);

	inline UHorizontalBox* Card(UWidgetTree* Tree, UWidget* Content, FMargin Padding = FMargin(18,10))
	{
		auto* Group = Tree->ConstructWidget<UHorizontalBox>();
		auto* Edge = Tree->ConstructWidget<UBorder>();
		auto* Body = Tree->ConstructWidget<UBorder>();
		Edge->SetPadding(FMargin(3,0,0,0));
		Edge->SetBrushColor(FLinearColor(.09f,.88f,.98f,.95f));
		Body->SetBrushColor(FLinearColor(.005f,.013f,.024f,.88f));
		Body->SetPadding(Padding);
		Body->SetContent(Content);
		Group->AddChildToHorizontalBox(Edge);
		Group->AddChildToHorizontalBox(Body)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		return Group;
	}

	inline UTextBlock* Label(UWidgetTree* Tree, const TCHAR* Name, int32 Size, FLinearColor Color)
	{
		auto* Text = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), FName(Name));
		auto Font = Text->GetFont();
		Font.Size = Size;
		Text->SetFont(Font);
		Text->SetColorAndOpacity(Color);
		return Text;
	}
}
