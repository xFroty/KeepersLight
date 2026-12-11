#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "Styling/SlateBrush.h"
#include "KeeperHUD.generated.h"

class ACameraActor;
class AKeeperCharacter;
class AKeeperGenerator;
class AKeeperLamp;
class SWidget;
class UTexture2D;
enum class EKeeperMenuPage : uint8;

/** One line of the list of things to see to. */
struct FKeeperTask
{
	FString Text;
	bool bDone = false;
};

/** Puts the HUD and the menus on screen and moves between the title, the run, the pause and the ending. */
UCLASS()
class AKeeperHUD : public AHUD
{
	GENERATED_BODY()

public:
	AKeeperHUD();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;
	/** Markers for the places that need the keeper. */
	virtual void DrawHUD() override;

	void Begin();
	void OpenPauseMenu();
	void Resume();
	void Restart();
	void ToTitle();
	void QuitGame();
	/** The screen goes black and clears again, as time passes. */
	void FadeFromBlack() { Fade = 1.f; }
	/** Puts a menu page up without pausing; the screenshot tour looks at each. */
	void ShowPage(EKeeperMenuPage Page) { OpenMenu(Page); }

	bool IsMenuOpen() const { return Menu.IsValid(); }
	/** Night, and the great lamp is not burning. */
	bool IsLampDark() const;
	/** Black over the screen, 1 to 0, as a run begins. */
	float GetFade() const { return Fade; }
	/** Seconds since the run was won or lost. */
	float GetEndingAge() const { return EndingAge; }
	const TArray<FKeeperTask>& GetTasks() const { return Tasks; }
	const FSlateBrush* GetVignette() const { return &Vignette; }
	/** Opaque on the left, clear on the right: the shade behind the menus. */
	const FSlateBrush* GetShade() const { return &Shade; }

private:
	void OpenMenu(EKeeperMenuPage Page);
	void CloseMenu();
	void ShowTitle();
	void MoveTitleCamera(float DeltaSeconds);
	/** Leaves the keeper's eyes to watch what became of the ship. */
	void FilmEnding(float DeltaSeconds);
	/** Switching to another window pauses the run. */
	void OnFocusChanged(const bool bFocused);
	void UpdateTasks();
	/** Marks round the crosshair: burning, a kill and where a blow came from. */
	void DrawFight(const AKeeperCharacter& Player, float UI);
	/** The two gradients the interface is shaded with. */
	void MakeShading();
	/** Wraps a widget so it keeps its proportions at any resolution. Size shrinks or grows it. */
	TSharedRef<SWidget> Scaled(const TSharedRef<SWidget>& Content, float Size = 1.f) const;

	TSharedPtr<SWidget> Overlay;
	/** The vessels and the great lamp; see SKeeperLampHud. */
	TSharedPtr<SWidget> LampOverlay;
	TSharedPtr<SWidget> Menu;
	FSlateBrush Vignette;
	FSlateBrush Shade;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> VignetteTexture;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> ShadeTexture;

	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> TitleCamera;

	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> EndingCamera;

	TWeakObjectPtr<AKeeperGenerator> Generator;
	TArray<TWeakObjectPtr<AKeeperLamp>> Lamps;
	TArray<FKeeperTask> Tasks;
	FDelegateHandle FocusHandle;
	float Fade = 1.f;
	float EndingAge = 0.f;
	float TitleAngle = 196.f;
};
