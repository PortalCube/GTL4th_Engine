#include <fstream>
#include <stdexcept>

#include "LevelEditor.h"
#include "Platform.h"
#include "Deadzone.h"

LevelEditor::LevelEditor(ResourceManager& resourceManager)
	: m_resourceManager(resourceManager), m_temporaryJson(std::make_unique<json>())
{
}

json LevelEditor::GetJsonFromPlatforms(
	const std::vector<std::shared_ptr<Platform>>& platforms
)
{
	json jsonArray = json::array();
	for (const auto& platform : platforms)
	{
		jsonArray.push_back(platform->GetJson());
	}
	return jsonArray;
}

json LevelEditor::GetJsonFromDeadzones(
	const std::vector<std::shared_ptr<Deadzone>>& deadzones
)
{
	json jsonArray = json::array();
	for (const auto& deadzone : deadzones)
	{
		jsonArray.push_back(deadzone->GetJson());
	}
	return jsonArray;
}

void LevelEditor::ExportJsonFile(const std::string& filePath)
{
	std::ofstream file(filePath);
	if (!file.is_open())
	{
		throw std::runtime_error("Could not open file: " + filePath);
	}
	file << m_temporaryJson->dump(2); // Pretty print with 2 spaces indentation
	file.close();

	m_temporaryJson = std::make_unique<json>(); // Clear the temporary JSON after exporting
}

void LevelEditor::StagePlatforms(const std::vector<std::shared_ptr<Platform>>& platforms)
{
	(*m_temporaryJson)["platforms"] = GetJsonFromPlatforms(platforms);
}

void LevelEditor::StageDeadzones(const std::vector<std::shared_ptr<Deadzone>>& deadzones)
{
	(*m_temporaryJson)["deadzones"] = GetJsonFromDeadzones(deadzones);
}

void LevelEditor::StagePlayer(const Vec3f& location)
{
	json PlayerJson = {
		{ "location", { location.x, location.y, location.z } }
	};
	(*m_temporaryJson)["player"] = PlayerJson;
}

void LevelEditor::StageGoal(const Vec3f& location, const Vec3f& scale)
{
	json GoalJson = {
		{ "location", { location.x, location.y, location.z } },
		{ "scale", { scale.x, scale.y, scale.z } }
	};
	(*m_temporaryJson)["goal"] = GoalJson;
}

void LevelEditor::AddFixedPlatform(std::vector<std::shared_ptr<Platform>>& platforms,
	const Vec3f& location, const Vec3f& scale, const Color4f& color,
	const std::string& textureKey)
{
	platforms.push_back(std::make_shared<FixedPlatform>(
		m_resourceManager,
		location, scale, color,
		textureKey));
}

void LevelEditor::AddMovingPlatform(std::vector<std::shared_ptr<Platform>>& platforms,
	const Vec3f& location, const Vec3f& scale, const Color4f& color,
	const Vec3f& locationA, const Vec3f& locationB, float speed, float waitDelay,
	const std::string& textureKey)
{
	platforms.push_back(std::make_shared<MovingPlatform>(
		m_resourceManager,
		location, scale, color, locationA, locationB, speed, waitDelay,
		textureKey));
}

void LevelEditor::AddFadingPlatform(std::vector<std::shared_ptr<Platform>>& platforms,
	const Vec3f& location, const Vec3f& scale, const Color4f& color,
	const Color4f& targetColor, float fadeDuration, float fadeDelay,
	const std::string& textureKey)
{
	platforms.push_back(std::make_shared<FadingPlatform>(
		m_resourceManager,
		location, scale, color, targetColor, fadeDuration, fadeDelay,
		textureKey));
}

void LevelEditor::AddSwitchPlatform(std::vector<std::shared_ptr<Platform>>& platforms,
	const Vec3f& location, const Vec3f& scale, const Color4f& color,
	const Color4f& targetColor, bool isTurnedOn, const std::string& textureKey)
{
	platforms.push_back(std::make_shared<SwitchPlatform>(
		m_resourceManager,
		location, scale, color, targetColor, isTurnedOn,
		textureKey));
}

void LevelEditor::AddDeadzone(std::vector<std::shared_ptr<Deadzone>>& deadzones,
	const Vec3f& location, const Vec3f& scale)
{
	deadzones.push_back(std::make_shared<Deadzone>(
		location, scale));
}