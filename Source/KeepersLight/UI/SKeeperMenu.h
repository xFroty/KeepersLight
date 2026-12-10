#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class AKeeperHUD;
class SBox;

enum class EKeeperMenuPage : uint8
{
	Title,
	Pause,
	Settings,
	HowToPlay,
	Credits
};

/** The title screen, the pause menu and the settings behind both. */
class SKeeperMenu : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SKeeperMenu) : _Page(EKeeperMenuPage::Title) {}
		SLATE_ARGUMENT(EKeeperMenuPage, Page)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args, AKeeperHUD* InOwner);

	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;

private:
	void Show(EKeeperMenuPage Page);
	/** Leaves a page for the one the menu opened on, keeping what was chosen in the settings. */
	void Back();

	TSharedRef<SWidget> MakeTitle();
	TSharedRef<SWidget> MakePause();
	TSharedRef<SWidget> MakeSettings();
	TSharedRef<SWidget> MakeHowToPlay();
	TSharedRef<SWidget> MakeCredits();
	TSharedRef<SWidget> MakeButton(const FText& Label, TFunction<void()> Action, float Size = 24.f);
	TSharedRef<SWidget> MakeSlider(const FText& Label, TFunction<float()> Get, TFunction<void(float)> Set,
		TFunction<FString()> Readout);
	TSharedRef<SWidget> MakeChoice(const FText& Label, TFunction<FString()> Readout, TFunction<void()> Next);

	TWeakObjectPtr<AKeeperHUD> Owner;
	TSharedPtr<SBox> Content;
	/** The page the menu opened on, where Back and Escape return to. */
	EKeeperMenuPage Root = EKeeperMenuPage::Title;
	EKeeperMenuPage Current = EKeeperMenuPage::Title;
};
