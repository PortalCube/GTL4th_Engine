#pragma once

#include <json.hpp>
#include <vector>
#include <memory>
#include <string>

#include "../Core.h"

class Platform;
class Deadzone;
class ResourceManager;

using json = nlohmann::json;

class LevelEditor
{
public:
	LevelEditor(ResourceManager& resourceManager);

	json GetJsonFromPlatforms(
		const std::vector<std::shared_ptr<Platform>>& platforms
	);

	json GetJsonFromDeadzones(
		const std::vector<std::shared_ptr<Deadzone>>& deadzones
	);

	void ExportJsonFile(const std::string& filePath);

	void StagePlatforms(const std::vector<std::shared_ptr<Platform>>& platforms);
	void StageDeadzones(const std::vector<std::shared_ptr<Deadzone>>& deadzones);
	void StagePlayer(const Vec3f& location);
	void StageGoal(const Vec3f& location, const Vec3f& scale);

	void AddFixedPlatform(std::vector<std::shared_ptr<Platform>>& platforms,
		const Vec3f& location, const Vec3f& scale, const Color4f& color,
		const std::string& textureKey);

	void AddMovingPlatform(std::vector<std::shared_ptr<Platform>>& platforms,
		const Vec3f& location, const Vec3f& scale, const Color4f& color,
		const Vec3f& locationA, const Vec3f& locationB, float speed, float waitDelay,
		const std::string& textureKey);

	void AddFadingPlatform(std::vector<std::shared_ptr<Platform>>& platforms,
		const Vec3f& location, const Vec3f& scale, const Color4f& color,
		const Color4f& targetColor, float fadeDuration, float fadeDelay,
		const std::string& textureKey);

	void AddSwitchPlatform(std::vector<std::shared_ptr<Platform>>& platforms,
		const Vec3f& location, const Vec3f& scale, const Color4f& color,
		const Color4f& targetColor, bool isTurnedOn,
		const std::string& textureKey);

	void AddDeadzone(std::vector<std::shared_ptr<Deadzone>>& deadzones,
		const Vec3f& location, const Vec3f& scale);

private:
	ResourceManager& m_resourceManager;

	std::unique_ptr<json> m_temporaryJson; // Temporary storage for exporting level data to JSON
};