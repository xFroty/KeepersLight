#include "Game/KeeperGameMode.h"

#include "Game/KeeperGameState.h"
#include "Player/KeeperCharacter.h"
#include "Player/KeeperHUD.h"

AKeeperGameMode::AKeeperGameMode()
{
	DefaultPawnClass = AKeeperCharacter::StaticClass();
	GameStateClass = AKeeperGameState::StaticClass();
	HUDClass = AKeeperHUD::StaticClass();
}
