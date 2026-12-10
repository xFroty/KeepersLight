#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class AKeeperCharacter;
class AKeeperCreature;
class AKeeperGameState;
class AKeeperHUD;

/** Everything drawn over the game while playing: clock, tasks, condition, prompts, radio and the endings. */
class SKeeperHud : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SKeeperHud) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& Args, AKeeperHUD* InOwner);

private:
	const AKeeperGameState* State() const;
	const AKeeperCharacter* Player() const;
	const AKeeperCreature* Captain() const;
	/** The playing HUD hides behind the menus and the ending card. */
	EVisibility PlayingVisibility() const;
	EVisibility EndingVisibility() const;

	TSharedRef<SWidget> MakeClock();
	TSharedRef<SWidget> MakeTasks();
	TSharedRef<SWidget> MakeCondition();
	TSharedRef<SWidget> MakeStock();
	TSharedRef<SWidget> MakeCentre();
	TSharedRef<SWidget> MakeRadio();
	/** The upgrades laid out at dawn, until one is taken. */
	TSharedRef<SWidget> MakeOffer();
	/** The controls, shown briefly the first day and night. */
	TSharedRef<SWidget> MakeKeys();
	TSharedRef<SWidget> MakeEnding();
	TSharedRef<SWidget> MakeBar(const FText& Label, TFunction<float()> Value, TFunction<FLinearColor()> Color);

	TWeakObjectPtr<AKeeperHUD> Owner;
};
