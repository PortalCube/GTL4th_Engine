#pragma once

#include "Player.h"
#include "Platform.h"
#include "Goal.h"
#include "ResourceManager.h"
#include "Deadzone.h"

struct GameWorld {
	Player player;
	std::vector<std::shared_ptr<Platform>> platforms;
	std::vector<std::shared_ptr<Deadzone>> deadzones;

	inline void Initialize(ResourceManager& resourceManager)
	{
		player.Initialize(*this, resourceManager);
	}
};