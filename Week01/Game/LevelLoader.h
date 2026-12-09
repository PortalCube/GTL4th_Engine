#pragma once

#include <json.hpp>
#include <vector>

#include "Platform.h"
#include "Deadzone.h"

class ResourceManager;

using json = nlohmann::json;

class LevelLoader
{
public:
	LevelLoader(ResourceManager& resourceManager);

	std::vector<std::shared_ptr<Platform>> GetPlatformsFromJsonFile(const std::string& filePath);
	std::vector<std::shared_ptr<Deadzone>> GetDeadzonesFromJsonFile(const std::string& filePath);
	Vec3f GetPlayerLocationFromJsonFile(const std::string& filePath);
	Vec3f GetGoalLocationFromJsonFile(const std::string& filePath);
	Vec3f GetGoalScaleFromJsonFile(const std::string& filePath);

	void ClearCache() {
		m_jsonCache.reset();
		m_cachedFilePath.clear();
	}

private:
	ResourceManager& m_resourceManager;

	std::unique_ptr<json> m_jsonCache;
	std::string m_cachedFilePath;

	std::vector<std::shared_ptr<Platform>> GetPlatformsFromJson(const json& jsonObject);
	std::vector<std::shared_ptr<Deadzone>> GetDeadzonesFromJson(const json& jsonObject);
	std::shared_ptr<Platform> CreateFixedPlatformFromJson(const json& jsonObject);
	std::shared_ptr<Platform> CreateMovingPlatformFromJson(const json& jsonObject);
	std::shared_ptr<Platform> CreateFadingPlatformFromJson(const json& jsonObject);
	std::shared_ptr<Platform> CreateSwitchPlatformFromJson(const json& jsonObject);

	Vec3f GetPlayerLocationFromJson(const json& jsonObject);
	Vec3f GetGoalLocationFromJson(const json& jsonObject);
	Vec3f GetGoalScaleFromJson(const json& jsonObject);

};

std::unique_ptr<json> LoadJsonFromFile(const std::string& filePath);
Vec3f GetVecFromJson(const json& jsonObject);
Color4f GetColorFromJson(const json& jsonObject);