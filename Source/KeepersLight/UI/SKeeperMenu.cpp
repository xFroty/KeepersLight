#include "UI/SKeeperMenu.h"

#include "EngineUtils.h"
#include "GameFramework/GameUserSettings.h"
#include "Player/KeeperHUD.h"
#include "Player/KeeperSettings.h"
#include "Rules/KeeperNight.h"
#include "UI/KeeperStyle.h"
#include "World/KeeperSky.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

using namespace KeeperStyle;

namespace
{
	const TCHAR* QualityNames[] = { TEXT("Low"), TEXT("Medium"), TEXT("High"), TEXT("Epic"), TEXT("Cinematic") };

	int32 Quality()
	{
		const int32 Level = GEngine->GetGameUserSettings()->GetOverallScalabilityLevel();
		// -1 means the groups differ, which here only happens before anything is chosen.
		return Level < 0 ? 3 : FMath::Min(Level, 4);
	}
}

void SKeeperMenu::Construct(const FArguments& Args, AKeeperHUD* InOwner)
{
	Owner = InOwner;
	Root = Args._Page;

	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SImage)
			.Image(White())
			.ColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, Root == EKeeperMenuPage::Pause ? 0.68f : 0.28f))
		]
		// Shade behind the words, so they read against a bright sky.
		+ SOverlay::Slot().HAlign(HAlign_Left)
		[
			SNew(SBox).WidthOverride(1150.f)
			[
				SNew(SImage).Image(Owner->GetShade()).ColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.82f))
			]
		]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(110.f, 0.f, 0.f, 0.f)
		[
			SAssignNew(Content, SBox).WidthOverride(620.f)
		]
	];
	Show(Root);
}

FReply SKeeperMenu::OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	if (Event.GetKey() == EKeys::Escape || Event.GetKey() == EKeys::P)
	{
		if (Current != Root)
		{
			Back();
		}
		else if (Root == EKeeperMenuPage::Pause && Owner.IsValid())
		{
			Owner->Resume();
		}
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

void SKeeperMenu::Back()
{
	if (Current == EKeeperMenuPage::Settings)
	{
		FKeeperSettings::Get().Save();
		GEngine->GetGameUserSettings()->SaveSettings();
	}
	Show(Root);
}

void SKeeperMenu::Show(EKeeperMenuPage Page)
{
	Current = Page;
	// The rules need a wider column than the rest to stay on one screen.
	Content->SetWidthOverride(Page == EKeeperMenuPage::HowToPlay ? 950.f : 620.f);
	switch (Page)
	{
	case EKeeperMenuPage::Title: Content->SetContent(MakeTitle()); break;
	case EKeeperMenuPage::Pause: Content->SetContent(MakePause()); break;
	case EKeeperMenuPage::Settings: Content->SetContent(MakeSettings()); break;
	case EKeeperMenuPage::HowToPlay: Content->SetContent(MakeHowToPlay()); break;
	case EKeeperMenuPage::Credits: Content->SetContent(MakeCredits()); break;
	}
}

TSharedRef<SWidget> SKeeperMenu::MakeButton(const FText& Label, TFunction<void()> Action, float Size)
{
	TSharedPtr<SButton> Button;
	TSharedPtr<STextBlock> Words;
	SAssignNew(Button, SButton)
		.ButtonStyle(FCoreStyle::Get(), "NoBorder")
		.ContentPadding(FMargin(0.f, 7.f))
		.Cursor(EMouseCursor::Hand)
		.OnClicked_Lambda([Action] { Action(); return FReply::Handled(); })
		[
			SAssignNew(Words, STextBlock)
			.Font(Title(Size, 200))
			.ShadowOffset(FVector2D(1.5f, 1.5f))
			.Text(Label)
		];

	const TWeakPtr<SButton> Weak = Button;
	Words->SetColorAndOpacity(TAttribute<FSlateColor>::CreateLambda([Weak]
	{
		const TSharedPtr<SButton> Pinned = Weak.Pin();
		return FSlateColor(Pinned && Pinned->IsHovered() ? Amber : Ivory);
	}));
	return Button.ToSharedRef();
}

TSharedRef<SWidget> SKeeperMenu::MakeTitle()
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[ SNew(STextBlock).Font(Title(66.f, 60)).ColorAndOpacity(Ivory).Text(INVTEXT("KEEPER'S")) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, -22.f, 0.f, 0.f)
		[ SNew(STextBlock).Font(Title(96.f, 60)).ColorAndOpacity(Amber).Text(INVTEXT("LIGHT")) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 44.f)
		[
			SNew(STextBlock).Font(Voice(23.f)).ColorAndOpacity(Ivory).WrapTextAt(520.f)
			.Text(INVTEXT("Three nights. One lamp. Something in the water that cannot bear the light."))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[ MakeButton(INVTEXT("BEGIN"), [this] { Owner->Begin(); }, 30.f) ]
		+ SVerticalBox::Slot().AutoHeight()
		[ MakeButton(INVTEXT("HOW TO PLAY"), [this] { Show(EKeeperMenuPage::HowToPlay); }) ]
		+ SVerticalBox::Slot().AutoHeight()
		[ MakeButton(INVTEXT("SETTINGS"), [this] { Show(EKeeperMenuPage::Settings); }) ]
		+ SVerticalBox::Slot().AutoHeight()
		[ MakeButton(INVTEXT("CREDITS"), [this] { Show(EKeeperMenuPage::Credits); }) ]
		+ SVerticalBox::Slot().AutoHeight()
		[ MakeButton(INVTEXT("QUIT"), [this] { Owner->QuitGame(); }) ];
}

TSharedRef<SWidget> SKeeperMenu::MakePause()
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 36.f)
		[ SNew(STextBlock).Font(Title(54.f, 120)).ColorAndOpacity(Ivory).Text(INVTEXT("PAUSED")) ]
		+ SVerticalBox::Slot().AutoHeight()
		[ MakeButton(INVTEXT("RESUME"), [this] { Owner->Resume(); }, 30.f) ]
		+ SVerticalBox::Slot().AutoHeight()
		[ MakeButton(INVTEXT("HOW TO PLAY"), [this] { Show(EKeeperMenuPage::HowToPlay); }) ]
		+ SVerticalBox::Slot().AutoHeight()
		[ MakeButton(INVTEXT("SETTINGS"), [this] { Show(EKeeperMenuPage::Settings); }) ]
		+ SVerticalBox::Slot().AutoHeight()
		[ MakeButton(INVTEXT("START OVER"), [this] { Owner->Restart(); }) ]
		+ SVerticalBox::Slot().AutoHeight()
		[ MakeButton(INVTEXT("TITLE SCREEN"), [this] { Owner->ToTitle(); }) ]
		+ SVerticalBox::Slot().AutoHeight()
		[ MakeButton(INVTEXT("QUIT GAME"), [this] { Owner->QuitGame(); }) ];
}

TSharedRef<SWidget> SKeeperMenu::MakeSlider(const FText& Label, TFunction<float()> Get, TFunction<void(float)> Set,
	TFunction<FString()> Readout)
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[ SNew(SBox).WidthOverride(260.f) [ SNew(STextBlock).Font(Body(23.f)).ColorAndOpacity(Ivory).Text(Label) ] ]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(230.f)
			[
				SNew(SSlider)
				.SliderBarColor(FLinearColor(0.35f, 0.35f, 0.35f))
				.SliderHandleColor(Amber)
				.Value_Lambda(MoveTemp(Get))
				.OnValueChanged_Lambda(MoveTemp(Set))
			]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(16.f, 0.f, 0.f, 0.f)
		[
			SNew(STextBlock).Font(Body(20.f)).ColorAndOpacity(Dim)
			.Text_Lambda([Readout] { return FText::FromString(Readout()); })
		];
}

TSharedRef<SWidget> SKeeperMenu::MakeChoice(const FText& Label, TFunction<FString()> Readout, TFunction<void()> Next)
{
	TSharedRef<SWidget> Button = SNew(SButton)
		.ButtonStyle(FCoreStyle::Get(), "NoBorder")
		.Cursor(EMouseCursor::Hand)
		.OnClicked_Lambda([Next] { Next(); return FReply::Handled(); })
		[
			SNew(STextBlock).Font(Title(19.f, 100)).ColorAndOpacity(Amber)
			.Text_Lambda([Readout] { return FText::FromString(FString::Printf(TEXT("<  %s  >"), *Readout())); })
		];

	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[ SNew(SBox).WidthOverride(260.f) [ SNew(STextBlock).Font(Body(23.f)).ColorAndOpacity(Ivory).Text(Label) ] ]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[ Button ];
}

TSharedRef<SWidget> SKeeperMenu::MakeSettings()
{
	const auto Percent = [](float Value) { return FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Value * 100.f)); };

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 30.f)
		[ SNew(STextBlock).Font(Title(46.f, 120)).ColorAndOpacity(Ivory).Text(INVTEXT("SETTINGS")) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f)
		[
			MakeSlider(INVTEXT("Mouse sensitivity"),
				[] { return (FKeeperSettings::Get().Sensitivity - 0.2f) / 2.8f; },
				[](float Value) { FKeeperSettings::Get().Sensitivity = 0.2f + Value * 2.8f; },
				[] { return FString::Printf(TEXT("%.1f"), FKeeperSettings::Get().Sensitivity); })
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f)
		[
			MakeSlider(INVTEXT("Volume"),
				[] { return FKeeperSettings::Get().Volume; },
				[this](float Value)
				{
					FKeeperSettings::Get().Volume = Value;
					FKeeperSettings::Get().ApplyVolume(Owner->GetWorld());
				},
				[Percent] { return Percent(FKeeperSettings::Get().Volume); })
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f)
		[
			MakeSlider(INVTEXT("Brightness"),
				[] { return (FKeeperSettings::Get().Brightness + 1.f) / 2.5f; },
				[this](float Value)
				{
					FKeeperSettings::Get().Brightness = Value * 2.5f - 1.f;
					for (TActorIterator<AKeeperSky> It(Owner->GetWorld()); It; ++It)
					{
						It->RefreshBrightness();
					}
				},
				[] { return FString::Printf(TEXT("%+.1f"), FKeeperSettings::Get().Brightness); })
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f)
		[
			MakeSlider(INVTEXT("Field of view"),
				[] { return (FKeeperSettings::Get().FieldOfView - 70.f) / 40.f; },
				[](float Value) { FKeeperSettings::Get().FieldOfView = FMath::RoundToFloat(70.f + Value * 40.f); },
				[] { return FString::Printf(TEXT("%.0f°"), FKeeperSettings::Get().FieldOfView); })
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f)
		[
			MakeChoice(INVTEXT("Difficulty"),
				[] { return FString(KeeperNightRules::Difficulty(FKeeperSettings::Get().Difficulty).Name); },
				[]
				{
					int32& Level = FKeeperSettings::Get().Difficulty;
					Level = (FMath::Clamp(Level, 0, KeeperNightRules::Difficulties - 1) + 1) % KeeperNightRules::Difficulties;
				})
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f)
		[
			MakeChoice(INVTEXT("Invert mouse Y"),
				[] { return FString(FKeeperSettings::Get().bInvertY ? TEXT("On") : TEXT("Off")); },
				[] { FKeeperSettings::Get().bInvertY = !FKeeperSettings::Get().bInvertY; })
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f)
		[
			MakeChoice(INVTEXT("Graphics quality"),
				[] { return FString(QualityNames[Quality()]); },
				[]
				{
					UGameUserSettings* Video = GEngine->GetGameUserSettings();
					Video->SetOverallScalabilityLevel((Quality() + 1) % 4);
					Video->ApplyNonResolutionSettings();
				})
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f)
		[
			MakeChoice(INVTEXT("Display"),
				[]
				{
					return FString(GEngine->GetGameUserSettings()->GetFullscreenMode() == EWindowMode::Windowed
						? TEXT("Window") : TEXT("Fullscreen"));
				},
				[]
				{
					UGameUserSettings* Video = GEngine->GetGameUserSettings();
					const bool bWindowed = Video->GetFullscreenMode() == EWindowMode::Windowed;
					Video->SetFullscreenMode(bWindowed ? EWindowMode::WindowedFullscreen : EWindowMode::Windowed);
					Video->SetScreenResolution(bWindowed ? Video->GetDesktopResolution() : FIntPoint(1600, 900));
					Video->ApplyResolutionSettings(false);
				})
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f)
		[
			MakeChoice(INVTEXT("Vertical sync"),
				[] { return FString(GEngine->GetGameUserSettings()->IsVSyncEnabled() ? TEXT("On") : TEXT("Off")); },
				[]
				{
					UGameUserSettings* Video = GEngine->GetGameUserSettings();
					Video->SetVSyncEnabled(!Video->IsVSyncEnabled());
					Video->ApplyNonResolutionSettings();
				})
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 34.f, 0.f, 0.f)
		[
			MakeButton(INVTEXT("BACK"), [this] { Back(); })
		];
}

TSharedRef<SWidget> SKeeperMenu::MakeCredits()
{
	const auto Paragraph = [](const FText& Words, const FSlateFontInfo& Font, const FLinearColor& Color)
	{
		return SNew(STextBlock).Font(Font).ColorAndOpacity(Color).WrapTextAt(600.f).Text(Words);
	};

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 24.f)
		[ SNew(STextBlock).Font(Title(40.f, 120)).ColorAndOpacity(Ivory).Text(INVTEXT("CREDITS")) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f)
		[ Paragraph(INVTEXT("A game by xFroty. The island, lighthouse, creature, sounds and code were made for it and are free under the MIT License."), Body(22.f), Ivory) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)
		[ Paragraph(INVTEXT("github.com/xFroty/KeepersLight"), Body(21.f), Amber) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f)
		[ Paragraph(INVTEXT("Scanned rocks, props and surfaces from Poly Haven (polyhaven.com). Hand by Dan Ulrich (Blender Studio), flare pistol by 3dmodelscc0. All released under CC0."), Body(22.f), Ivory) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f)
		[ Paragraph(INVTEXT("Typefaces Cinzel and EB Garamond, under the SIL Open Font License."), Body(22.f), Ivory) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 22.f, 0.f, 0.f)
		[ Paragraph(INVTEXT("Keeper's Light uses Unreal\u00AE Engine. Unreal\u00AE is a trademark or registered trademark of Epic Games, Inc. in the United States of America and elsewhere. Unreal\u00AE Engine, Copyright 1998 \u2013 2026, Epic Games, Inc. All rights reserved."), Body(17.f), Dim) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 30.f, 0.f, 0.f)
		[ MakeButton(INVTEXT("BACK"), [this] { Show(Root); }) ];
}

TSharedRef<SWidget> SKeeperMenu::MakeHowToPlay()
{
	const auto Paragraph = [](const FText& Words, const FSlateFontInfo& Font, const FLinearColor& Color)
	{
		return SNew(STextBlock).Font(Font).ColorAndOpacity(Color).WrapTextAt(930.f).Text(Words);
	};

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 24.f)
		[ SNew(STextBlock).Font(Title(40.f, 120)).ColorAndOpacity(Ivory).Text(INVTEXT("HOW TO PLAY")) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 5.f)
		[ Paragraph(INVTEXT("By day, gather wood, fuel and scrap. Repair the generator by the shed and fill its tank. The workbench in the shed turns scrap and fuel into flares."), Body(21.f), Ivory) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 5.f)
		[ Paragraph(INVTEXT("By night, the great lamp must keep burning. If it stays dark too long, the ship strikes the rocks. The storm will try to take your light from you."), Body(21.f), Ivory) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 5.f)
		[ Paragraph(INVTEXT("What comes out of the sea fears light, but not for ever. Hold the beam on one to burn it. A flare destroys it, makes a fire barrel burst or blows up a red keg. The big ones ignore the light."), Body(21.f), Ivory) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 5.f)
		[ Paragraph(INVTEXT("One of them does not burn. Any light stops it dead; in the dark it keeps coming."), Body(21.f), Ivory) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 5.f)
		[ Paragraph(INVTEXT("The radio may call a vessel in. Take the great lamp at the tower door and hold its light on her, then guide a true boat in or burn a false one."), Body(21.f), Ivory) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 5.f)
		[ Paragraph(INVTEXT("At low water a sandbar leads from beside the pier to a wreck and her sea chest. Be back before the tide."), Body(21.f), Ivory) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 5.f)
		[ Paragraph(INVTEXT("The torch charges by day, and fastest beside the running generator. At dawn, take one of three upgrades."), Body(21.f), Ivory) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 18.f, 0.f, 0.f)
		[
			Paragraph(INVTEXT("WASD  move      SHIFT  run      SPACE  jump\nE  use      F  torch      ESC  pause\nRIGHT MOUSE  burn      LEFT MOUSE  flare\nG  guide a vessel in      1 2 3  take an upgrade"),
				Body(21.f), Amber)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 30.f, 0.f, 0.f)
		[ MakeButton(INVTEXT("BACK"), [this] { Show(Root); }) ];
}
