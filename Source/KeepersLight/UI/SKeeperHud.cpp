#include "UI/SKeeperHud.h"

#include "Creature/KeeperCreature.h"
#include "Game/KeeperGameMode.h"
#include "Game/KeeperGameState.h"
#include "Player/KeeperCharacter.h"
#include "Player/KeeperHUD.h"
#include "Rules/KeeperNight.h"
#include "UI/KeeperStyle.h"
#include "World/KeeperInteractable.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

using namespace KeeperStyle;

namespace
{
	constexpr float BarWidth = 230.f;

	FText Text(const FString& String)
	{
		return FText::FromString(String);
	}

	TSharedRef<STextBlock> Label(const FSlateFontInfo& Font, const FLinearColor& Color, TFunction<FString()> Content)
	{
		return SNew(STextBlock)
			.Font(Font)
			.ColorAndOpacity(Color)
			.ShadowOffset(FVector2D(1.5f, 1.5f))
			.ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.85f))
			.Text_Lambda([Content] { return Text(Content()); });
	}

	const TCHAR* Roman(int32 Number)
	{
		return Number <= 1 ? TEXT("I") : Number == 2 ? TEXT("II") : TEXT("III");
	}

	struct FHudHint
	{
		const TCHAR* Key;
		const TCHAR* Does;
	};

	constexpr int32 HudHintRows = 5;
	const FHudHint DayHints[HudHintRows] = {
		{ TEXT("WASD"), TEXT("move") }, { TEXT("SHIFT"), TEXT("run") }, { TEXT("E"), TEXT("use") },
		{ TEXT("F"), TEXT("torch") }, { TEXT("ESC"), TEXT("pause") } };
	const FHudHint NightHints[HudHintRows] = {
		{ TEXT("RIGHT MOUSE"), TEXT("burn them") }, { TEXT("LEFT MOUSE"), TEXT("flare") }, { TEXT("F"), TEXT("torch") },
		{ TEXT(""), TEXT("") }, { TEXT(""), TEXT("") } };
}

void SKeeperHud::Construct(const FArguments& Args, AKeeperHUD* InOwner)
{
	Owner = InOwner;
	SetVisibility(EVisibility::HitTestInvisible);

	ChildSlot
	[
		SNew(SOverlay)

		// Blood at the edges of sight.
		+ SOverlay::Slot()
		[
			SNew(SImage)
			.Image(Owner->GetVignette())
			.ColorAndOpacity_Lambda([this]
			{
				const AKeeperCharacter* Keeper = Player();
				const float Hurt = Keeper ? Keeper->GetHurtFlash() : 0.f;
				const float Faint = Keeper ? FMath::GetMappedRangeValueClamped(FVector2D(60.f, 10.f), FVector2D(0.f, 0.75f), Keeper->GetHealth()) : 0.f;
				return FSlateColor(FLinearColor(0.35f, 0.f, 0.f, FMath::Min(1.f, FMath::Max(Hurt, Faint))));
			})
		]

		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0.f, 28.f)
		[ MakeClock() ]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(40.f, 34.f)
		[ MakeTasks() ]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(40.f, 38.f)
		[ MakeCondition() ]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(44.f, 38.f)
		[ MakeStock() ]
		+ SOverlay::Slot()
		[ MakeCentre() ]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0.f, 120.f)
		[ MakeRadio() ]
		// The top right corner is empty, so the keys cannot run into anything there.
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(44.f, 34.f)
		[ MakeKeys() ]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(44.f, 0.f)
		[ MakeOffer() ]

		// Fade in from black.
		+ SOverlay::Slot()
		[
			SNew(SImage)
			.Image(White())
			.ColorAndOpacity_Lambda([this]
			{
				return FSlateColor(FLinearColor(0.f, 0.f, 0.f, Owner.IsValid() ? Owner->GetFade() : 0.f));
			})
		]

		+ SOverlay::Slot()
		[ MakeEnding() ]
	];
}

const AKeeperGameState* SKeeperHud::State() const
{
	return Owner.IsValid() ? Owner->GetWorld()->GetGameState<AKeeperGameState>() : nullptr;
}

const AKeeperCharacter* SKeeperHud::Player() const
{
	return Owner.IsValid() ? Cast<AKeeperCharacter>(Owner->GetOwningPawn()) : nullptr;
}

EVisibility SKeeperHud::PlayingVisibility() const
{
	const AKeeperGameState* Game = State();
	return Game && Game->IsPlaying() && !Owner->IsMenuOpen() ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
}

EVisibility SKeeperHud::EndingVisibility() const
{
	const AKeeperGameState* Game = State();
	return Game && Game->GetOutcome() != EKeeperOutcome::Playing && !Owner->IsMenuOpen()
		? EVisibility::HitTestInvisible : EVisibility::Collapsed;
}

TSharedRef<SWidget> SKeeperHud::MakeClock()
{
	return SNew(SVerticalBox)
		.Visibility(this, &SKeeperHud::PlayingVisibility)
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
		[
			Label(Title(26.f, 300), Ivory, [this]
			{
				const AKeeperGameState* Game = State();
				return Game ? FString::Printf(TEXT("%s %s"), Game->IsNight() ? TEXT("NIGHT") : TEXT("DAY"),
					Roman(Game->GetClock().DayNumber)) : FString();
			})
		]
		// A hairline that burns down with the phase.
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 4.f)
		[
			SNew(SBox).WidthOverride(220.f).HeightOverride(2.f).HAlign(HAlign_Center)
			[
				SNew(SBox)
				.WidthOverride_Lambda([this]
				{
					const AKeeperGameState* Game = State();
					return FOptionalSize(Game ? 220.f * (1.f - Game->GetClock().PhaseAlpha()) : 0.f);
				})
				[ SNew(SImage).Image(White()).ColorAndOpacity(Amber) ]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
		[
			Label(Body(19.f), Dim, [this]
			{
				const AKeeperGameState* Game = State();
				if (!Game)
				{
					return FString();
				}
				const int32 Left = FMath::CeilToInt(Game->GetClock().PhaseRemaining());
				return FString::Printf(TEXT("%s in %d:%02d"), Game->IsNight() ? TEXT("dawn") : TEXT("dark"), Left / 60, Left % 60);
			})
		]
		// The countdown that matters most.
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 14.f)
		[
			SNew(STextBlock)
			.Font(Title(34.f, 200))
			.ShadowOffset(FVector2D(2.f, 2.f))
			.ShadowColorAndOpacity(FLinearColor::Black)
			.ColorAndOpacity_Lambda([]
			{
				const float Pulse = 0.7f + 0.3f * FMath::Sin(FPlatformTime::Seconds() * 7.0);
				return FSlateColor(FLinearColor(1.f, 0.24f, 0.12f, Pulse));
			})
			.Visibility_Lambda([this]
			{
				return Owner.IsValid() && Owner->IsLampDark() ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
			})
			.Text_Lambda([this]
			{
				const AKeeperGameState* Game = State();
				const float Left = Game ? Game->GetDarkAllowance() - Game->GetDarkness() : 0.f;
				return ::Text(FString::Printf(TEXT("THE LAMP IS DARK  %d"), FMath::Max(0, FMath::CeilToInt(Left))));
			})
		]
		// What is left of the Captain.
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 8.f)
		[
			SNew(SVerticalBox)
			.Visibility_Lambda([this] { return Captain() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[
				SNew(STextBlock).Font(Title(18.f, 400)).ColorAndOpacity(Ivory).Text(INVTEXT("THE CAPTAIN"))
				.ShadowOffset(FVector2D(1.5f, 1.5f)).ShadowColorAndOpacity(FLinearColor::Black)
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 5.f)
			[
				SNew(SBox).WidthOverride(460.f).HeightOverride(9.f)
				[
					SNew(SOverlay)
					+ SOverlay::Slot()
					[ SNew(SImage).Image(White()).ColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.6f)) ]
					+ SOverlay::Slot().HAlign(HAlign_Left)
					[
						SNew(SBox)
						.WidthOverride_Lambda([this] { return FOptionalSize(Captain() ? 460.f * Captain()->GetVitalityShare() : 0.f); })
						[ SNew(SImage).Image(White()).ColorAndOpacity(Blood) ]
					]
				]
			]
		];
}

const AKeeperCreature* SKeeperHud::Captain() const
{
	const AKeeperGameState* Game = State();
	const AKeeperGameMode* Mode = Game && Game->IsPlaying() ? Owner->GetWorld()->GetAuthGameMode<AKeeperGameMode>() : nullptr;
	return Mode ? Mode->GetCaptain() : nullptr;
}

TSharedRef<SWidget> SKeeperHud::MakeTasks()
{
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox).Visibility(this, &SKeeperHud::PlayingVisibility);
	for (int32 Index = 0; Index < 4; ++Index)
	{
		Box->AddSlot().AutoHeight().Padding(0.f, 2.f)
		[
			SNew(STextBlock)
			.Font(Body(20.f))
			.ShadowOffset(FVector2D(1.5f, 1.5f))
			.ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.85f))
			.ColorAndOpacity_Lambda([this, Index]
			{
				const bool bDone = Owner.IsValid() && Owner->GetTasks().IsValidIndex(Index) && Owner->GetTasks()[Index].bDone;
				return FSlateColor(bDone ? Dim : Ivory);
			})
			.Text_Lambda([this, Index]
			{
				if (!Owner.IsValid() || !Owner->GetTasks().IsValidIndex(Index))
				{
					return FText::GetEmpty();
				}
				const FKeeperTask& Task = Owner->GetTasks()[Index];
				return ::Text(FString(Task.bDone ? TEXT("✓  ") : TEXT("•  ")) + Task.Text);
			})
		];
	}
	return Box;
}

TSharedRef<SWidget> SKeeperHud::MakeBar(const FText& Name, TFunction<float()> Value, TFunction<FLinearColor()> Color)
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(112.f)
			[
				SNew(STextBlock).Font(Title(14.f, 200)).ColorAndOpacity(Ivory).Text(Name)
				.ShadowOffset(FVector2D(1.f, 1.f))
			]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(BarWidth).HeightOverride(8.f)
			[
				SNew(SOverlay)
				+ SOverlay::Slot()
				[ SNew(SImage).Image(White()).ColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.55f)) ]
				+ SOverlay::Slot().HAlign(HAlign_Left)
				[
					SNew(SBox)
					.WidthOverride_Lambda([Value] { return FOptionalSize(BarWidth * FMath::Clamp(Value(), 0.f, 1.f)); })
					[
						SNew(SImage).Image(White())
						.ColorAndOpacity_Lambda([Color] { return FSlateColor(Color()); })
					]
				]
			]
		];
}

TSharedRef<SWidget> SKeeperHud::MakeCondition()
{
	return SNew(SVerticalBox)
		.Visibility(this, &SKeeperHud::PlayingVisibility)
		// At night, the one thing worth knowing at a glance.
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)
		[
			SNew(STextBlock)
			.Font(Title(18.f, 200))
			.ShadowOffset(FVector2D(1.5f, 1.5f))
			.ShadowColorAndOpacity(FLinearColor::Black)
			.ColorAndOpacity_Lambda([this] { return FSlateColor(Player() && Player()->IsSheltered() ? Amber : Blood); })
			.Text_Lambda([this]
			{
				if (!State() || !State()->IsNight() || !Player())
				{
					return FText::GetEmpty();
				}
				return Player()->IsSheltered() ? INVTEXT("SAFE IN THE LIGHT") : INVTEXT("IN THE DARK");
			})
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)
		[
			MakeBar(INVTEXT("HEALTH"), [this] { return Player() ? Player()->GetHealth() / 100.f : 0.f; },
				[this] { return Player() && Player()->GetHealth() < 40.f ? Blood : Ivory; })
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)
		[
			MakeBar(INVTEXT("BREATH"), [this] { return Player() ? Player()->GetStamina() / 100.f : 0.f; },
				[this] { return Player() && Player()->IsWinded() ? Blood : Dim; })
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)
		[
			MakeBar(INVTEXT("TORCH"), [this] { return Player() ? Player()->GetBattery() / 100.f : 0.f; },
				[this] { return Player() && Player()->IsFlashlightOn() ? Amber : Dim; })
		];
}

TSharedRef<SWidget> SKeeperHud::MakeStock()
{
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox).Visibility(this, &SKeeperHud::PlayingVisibility);
	const TCHAR* Names[] = { TEXT("WOOD"), TEXT("FUEL"), TEXT("SCRAP") };
	for (int32 Index = 0; Index < 3; ++Index)
	{
		const EKeeperResource Type = static_cast<EKeeperResource>(Index);
		Row->AddSlot().AutoWidth().Padding(18.f, 0.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[
				Label(Title(30.f, 0), Ivory, [this, Type]
				{
					return Player() ? FString::FromInt(Player()->GetResource(Type)) : FString();
				})
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[
				SNew(STextBlock).Font(Title(13.f, 200)).ColorAndOpacity(Ivory).Text(::Text(Names[Index]))
				.ShadowOffset(FVector2D(1.f, 1.f))
			]
		];
	}
	// The pistol's flares stand a little apart from the things gathered.
	Row->AddSlot().AutoWidth().Padding(52.f, 0.f, 0.f, 0.f)
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
		[
			SNew(STextBlock).Font(Title(30.f, 0)).ShadowOffset(FVector2D(1.5f, 1.5f)).ShadowColorAndOpacity(FLinearColor::Black)
			.ColorAndOpacity_Lambda([this] { return FSlateColor(Player() && Player()->GetFlares() > 0 ? Ivory : Blood); })
			.Text_Lambda([this] { return Player() ? ::Text(FString::FromInt(Player()->GetFlares())) : FText::GetEmpty(); })
		]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
		[
			SNew(STextBlock).Font(Title(13.f, 200)).ColorAndOpacity(Amber).Text(INVTEXT("FLARES"))
			.ShadowOffset(FVector2D(1.f, 1.f))
		]
	];
	return Row;
}

TSharedRef<SWidget> SKeeperHud::MakeCentre()
{
	return SNew(SOverlay)
		.Visibility(this, &SKeeperHud::PlayingVisibility)
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(4.f).HeightOverride(4.f)
			[ SNew(SImage).Image(White()).ColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, 0.55f)) ]
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(0.f, 110.f, 0.f, 0.f)
		[
			Label(Body(24.f), Ivory, [this]
			{
				const AKeeperCharacter* Keeper = Player();
				const IKeeperInteractable* Target = Keeper ? Cast<IKeeperInteractable>(Keeper->GetFocused()) : nullptr;
				return Target ? Target->GetPrompt(*Keeper) : FString();
			})
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(0.f, 170.f, 0.f, 0.f)
		[
			SNew(SBox).WidthOverride(200.f).HeightOverride(4.f)
			.Visibility_Lambda([this]
			{
				return Player() && Player()->GetHoldProgress() > 0.f ? EVisibility::HitTestInvisible : EVisibility::Hidden;
			})
			[
				SNew(SOverlay)
				+ SOverlay::Slot()
				[ SNew(SImage).Image(White()).ColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.6f)) ]
				+ SOverlay::Slot().HAlign(HAlign_Left)
				[
					SNew(SBox)
					.WidthOverride_Lambda([this] { return FOptionalSize(Player() ? 200.f * Player()->GetHoldProgress() : 0.f); })
					[ SNew(SImage).Image(White()).ColorAndOpacity(Amber) ]
				]
			]
		];
}

TSharedRef<SWidget> SKeeperHud::MakeKeys()
{
	// Said once, when it is first needed, for those who went straight to Begin.
	TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox)
		.Visibility_Lambda([this]
		{
			const AKeeperGameState* Game = State();
			const bool bNew = Game && Game->GetClock().DayNumber == 1
				&& Game->GetClock().PhaseElapsed < (Game->IsNight() ? 25.f : 30.f);
			// The great lamp has its own keys on screen, and its call sits in this corner.
			return bNew && !(Player() && Player()->IsAtLamp()) ? PlayingVisibility() : EVisibility::Collapsed;
		});
	for (int32 Index = 0; Index < HudHintRows; ++Index)
	{
		auto Hint = [this, Index]() -> const FHudHint&
		{
			return (State() && State()->IsNight() ? NightHints : DayHints)[Index];
		};
		Rows->AddSlot().AutoHeight().HAlign(HAlign_Right).Padding(0.f, 2.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 3.f, 12.f, 0.f)
			[
				Label(Title(14.f, 150), Amber, [Hint] { return FString(Hint().Key); })
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(96.f)
				[
					Label(Body(19.f), Ivory, [Hint] { return FString(Hint().Does); })
				]
			]
		];
	}
	return Rows;
}

TSharedRef<SWidget> SKeeperHud::MakeRadio()
{
	return SNew(SBox)
		.MaxDesiredWidth(980.f)
		.Visibility_Lambda([this]
		{
			const AKeeperGameState* Game = State();
			return Game && Game->HasStarted() && Game->GetSpeechLeft() > 0.f && !Owner->IsMenuOpen()
				&& Game->GetOutcome() != EKeeperOutcome::Lost ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
		})
		[
			SNew(SBorder)
			.BorderImage(White())
			.BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.45f))
			.Padding(FMargin(28.f, 12.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
				[
					SNew(STextBlock).Font(Title(13.f, 300)).ColorAndOpacity(Amber)
					.Visibility_Lambda([this]
					{
						return State() && !State()->GetSpeaker().IsEmpty() ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
					})
					.Text_Lambda([this] { return State() ? ::Text(State()->GetSpeaker()) : FText::GetEmpty(); })
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
				[
					SNew(STextBlock).Font(Voice(23.f)).ColorAndOpacity(Ivory)
					.Justification(ETextJustify::Center)
					.WrapTextAt(900.f)
					.Text_Lambda([this] { return State() ? ::Text(State()->GetSpeech()) : FText::GetEmpty(); })
				]
			]
		];
}

TSharedRef<SWidget> SKeeperHud::MakeOffer()
{
	TSharedRef<SVerticalBox> Rows = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)
		[
			SNew(STextBlock).Font(Title(16.f, 300)).ColorAndOpacity(Amber).Text_Lambda([this]
			{
				// At night the only thing that offers a choice is the sea chest.
				return State() && State()->IsNight() ? INVTEXT("FROM THE SEA CHEST  -  TAKE ONE") : INVTEXT("WASHED UP AT DAWN  -  TAKE ONE");
			})
		];
	for (int32 Index = 0; Index < KeeperUpgradeRules::Choices; ++Index)
	{
		auto Offered = [this, Index](const TCHAR* (*Words)(EKeeperUpgrade))
		{
			const AKeeperCharacter* Keeper = Player();
			return Keeper && Keeper->GetOffer().IsValidIndex(Index) ? FString(Words(Keeper->GetOffer()[Index])) : FString();
		};
		Rows->AddSlot().AutoHeight().Padding(0.f, 6.f)
		[
			SNew(SVerticalBox)
			.Visibility_Lambda([this, Index]
			{
				return Player() && Player()->GetOffer().IsValidIndex(Index) ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
			})
			+ SVerticalBox::Slot().AutoHeight()
			[
				Label(Title(20.f, 150), Ivory, [Offered, Index]
				{
					return FString::Printf(TEXT("[%d]   %s"), Index + 1, *Offered(&KeeperUpgradeRules::Name));
				})
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)
			[
				Label(Body(19.f), Dim, [Offered] { return Offered(&KeeperUpgradeRules::Effect); })
			]
		];
	}
	return SNew(SBorder)
		.BorderImage(White())
		.BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.6f))
		.Padding(FMargin(24.f, 18.f))
		.Visibility_Lambda([this]
		{
			return PlayingVisibility() != EVisibility::Collapsed && Player() && Player()->GetOffer().Num() > 0
				? EVisibility::HitTestInvisible : EVisibility::Collapsed;
		})
		[ Rows ];
}

TSharedRef<SWidget> SKeeperHud::MakeEnding()
{
	return SNew(SBorder)
		.BorderImage(White())
		.BorderBackgroundColor_Lambda([this]
		{
			const float Age = Owner.IsValid() ? Owner->GetEndingAge() : 0.f;
			const bool bWon = State() && State()->GetOutcome() == EKeeperOutcome::Won;
			return FSlateColor(FLinearColor(0.f, 0.f, 0.f, FMath::Clamp(Age / 4.f, 0.f, bWon ? 0.3f : 0.78f)));
		})
		.Visibility(this, &SKeeperHud::EndingVisibility)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
			[
				Label(Title(58.f, 200), Ivory, [this]
				{
					const AKeeperGameState* Game = State();
					if (!Game)
					{
						return FString();
					}
					if (Game->GetOutcome() == EKeeperOutcome::Won)
					{
						return FString(TEXT("THE LIGHT HELD"));
					}
					return FString(Game->GetLoss() == EKeeperLoss::Wreck ? TEXT("THE SHIP IS LOST") : TEXT("TAKEN BY THE SEA"));
				})
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 18.f)
			[
				Label(Voice(27.f), Ivory, [this]
				{
					const AKeeperGameState* Game = State();
					if (!Game)
					{
						return FString();
					}
					if (Game->GetOutcome() == EKeeperOutcome::Won)
					{
						return FString(TEXT("The Marigold passed the rocks at dawn with forty-one souls aboard."));
					}
					return Game->GetLoss() == EKeeperLoss::Wreck
						? FString(TEXT("The lamp stayed dark too long. She struck on the skerries."))
						: FString(TEXT("In the morning they found the lamp cold and the door open."));
				})
			]
			// What it cost them.
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 22.f, 0.f, 0.f)
			[
				Label(Title(18.f, 200), Amber, [this]
				{
					const AKeeperGameMode* Mode = Owner.IsValid() ? Owner->GetWorld()->GetAuthGameMode<AKeeperGameMode>() : nullptr;
					const AKeeperCharacter* Keeper = Player();
					return Mode && Keeper ? FString::Printf(TEXT("DROWNED BURNED  %d          FLARES FIRED  %d          KEGS BLOWN  %d"),
						Mode->GetBurned(), Keeper->GetFlaresFired(), Mode->GetKegsBlown()) : FString();
				})
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 46.f, 0.f, 0.f)
			[
				Label(Title(18.f, 200), Dim, [] { return FString(TEXT("R  TRY AGAIN          ESC  MENU")); })
			]
		];
}
