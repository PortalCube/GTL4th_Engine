#include <fstream>
#include <memory>

#include "LevelLoader.h"

LevelLoader::LevelLoader(ResourceManager& resourceManager)
	: m_resourceManager(resourceManager)
{
}

std::vector<std::shared_ptr<Platform>> LevelLoader::GetPlatformsFromJson(const json& jsonObject)
{
	json platformsJson = jsonObject["platforms"];
	if (platformsJson.is_null())
	{
		throw std::invalid_argument("Platforms object not found in JSON.");
	}

	if (!platformsJson.is_array())
	{
		throw std::invalid_argument("Invalid JSON format for platforms. Expected an array.");
	}

	std::vector<std::shared_ptr<Platform>> platforms;

	for (const auto& jsonObject : platformsJson)
	{
		if (jsonObject["type"].empty())
		{
			continue; // Skip if 'type' is missing
		}

		PlatformType platformType = static_cast<PlatformType>(jsonObject["type"].get<int>());

		switch (platformType)
		{
		case PT_Fixed:
			platforms.push_back(CreateFixedPlatformFromJson(jsonObject));
			break;
		case PT_Moving:
			platforms.push_back(CreateMovingPlatformFromJson(jsonObject));
			break;
		case PT_Fading:
			platforms.push_back(CreateFadingPlatformFromJson(jsonObject));
			break;
		case PT_Switch:
			platforms.push_back(CreateSwitchPlatformFromJson(jsonObject));
			break;
		default:
			break;
		}
	}

	return platforms;
}

std::vector<std::shared_ptr<Platform>> LevelLoader::GetPlatformsFromJsonFile(const std::string& filePath)
{
	if (m_cachedFilePath == filePath && m_jsonCache)
	{
		return GetPlatformsFromJson(*m_jsonCache);
	}

	m_jsonCache = LoadJsonFromFile(filePath);
	m_cachedFilePath = filePath;

	return GetPlatformsFromJson(*m_jsonCache);
}

std::vector<std::shared_ptr<Deadzone>> LevelLoader::GetDeadzonesFromJson(const json& jsonObject)
{
	json deadzonesJson = jsonObject["deadzones"];
	if (deadzonesJson.is_null())
	{
		throw std::invalid_argument("Deadzones object not found in JSON.");
	}
	if (!deadzonesJson.is_array())
	{
		throw std::invalid_argument("Invalid JSON format for deadzones. Expected an array.");
	}
	std::vector<std::shared_ptr<Deadzone>> deadzones;
	for (const auto& jsonObject : deadzonesJson)
	{
		Vec3f location = GetVecFromJson(jsonObject["location"]);
		Vec3f scale = GetVecFromJson(jsonObject["scale"]);
		deadzones.push_back(std::make_shared<Deadzone>(location, scale));
	}
	return deadzones;
}

std::vector<std::shared_ptr<Deadzone>> LevelLoader::GetDeadzonesFromJsonFile(const std::string& filePath)
{
	if (m_cachedFilePath == filePath && m_jsonCache)
	{
		return GetDeadzonesFromJson(*m_jsonCache);
	}
	m_jsonCache = LoadJsonFromFile(filePath);
	m_cachedFilePath = filePath;
	return GetDeadzonesFromJson(*m_jsonCache);
}

std::shared_ptr<Platform> LevelLoader::CreateFixedPlatformFromJson(const json& jsonObject)
{
	Vec3f location = GetVecFromJson(jsonObject["location"]);
	Vec3f scale = GetVecFromJson(jsonObject["scale"]);
	Color4f color = GetColorFromJson(jsonObject["color"]);
	std::string texKey = jsonObject["textureKey"].get<std::string>();

	return std::make_shared<FixedPlatform>(
		m_resourceManager, 
		location, scale, color, 
		texKey);
}

std::shared_ptr<Platform> LevelLoader::CreateMovingPlatformFromJson(const json& jsonObject)
{
	Vec3f location = GetVecFromJson(jsonObject["location"]);
	Vec3f scale = GetVecFromJson(jsonObject["scale"]);
	Color4f color = GetColorFromJson(jsonObject["color"]);

	Vec3f locationA = GetVecFromJson(jsonObject["locationA"]);
	Vec3f locationB = GetVecFromJson(jsonObject["locationB"]);
	float speed = jsonObject["speed"].get<float>();
	float  waitDelay = jsonObject["waitDelay"].get<float>();
	std::string texKey = jsonObject["textureKey"].get<std::string>();

	return std::make_shared<MovingPlatform>(
		m_resourceManager, 
		location, scale, color, locationA, locationB, speed, waitDelay, 
		texKey);
}

std::shared_ptr<Platform> LevelLoader::CreateFadingPlatformFromJson(const json& jsonObject)
{
	Vec3f location = GetVecFromJson(jsonObject["location"]);
	Vec3f scale = GetVecFromJson(jsonObject["scale"]);
	Color4f color = GetColorFromJson(jsonObject["color"]);

	Color4f targetColor = GetColorFromJson(jsonObject["targetColor"]);
	float fadeDuration = jsonObject["fadeDuration"].get<float>();
	float fadeDelay = jsonObject["fadeDelay"].get<float>();
	std::string texKey = jsonObject["textureKey"].get<std::string>();

	return std::make_shared<FadingPlatform>(
		m_resourceManager, 
		location, scale, color, targetColor, fadeDuration, fadeDelay, 
		texKey);
}

std::shared_ptr<Platform> LevelLoader::CreateSwitchPlatformFromJson(const json& jsonObject)
{
	Vec3f location = GetVecFromJson(jsonObject["location"]);
	Vec3f scale = GetVecFromJson(jsonObject["scale"]);
	Color4f color = GetColorFromJson(jsonObject["color"]);

	Color4f targetColor = GetColorFromJson(jsonObject["targetColor"]);
	bool isTurnedOn = jsonObject["isTurnedOn"].get<bool>();
	std::string texKey = jsonObject["textureKey"].get<std::string>();

	return std::make_shared<SwitchPlatform>(
		m_resourceManager, 
		location, scale, color, targetColor, isTurnedOn, 
		texKey);
}

Vec3f LevelLoader::GetPlayerLocationFromJson(const json& jsonObject)
{
	json playerJson = jsonObject["player"];
	
	if (playerJson.is_null())
	{
		throw std::invalid_argument("Player object not found in JSON.");
	}
	return GetVecFromJson(playerJson["location"]);
}

Vec3f LevelLoader::GetPlayerLocationFromJsonFile(const std::string& filePath)
{
	if (m_cachedFilePath == filePath && m_jsonCache)
	{
		return GetPlayerLocationFromJson(*m_jsonCache);
	}

	m_jsonCache = LoadJsonFromFile(filePath);
	m_cachedFilePath = filePath;

	return GetPlayerLocationFromJson(*m_jsonCache);
}

Vec3f LevelLoader::GetGoalLocationFromJson(const json& jsonObject)
{
	json goalJson = jsonObject["goal"];
	if (goalJson.is_null())
	{
		throw std::invalid_argument("Goal object not found in JSON.");
	}
	return GetVecFromJson(goalJson["location"]);
}

Vec3f LevelLoader::GetGoalLocationFromJsonFile(const std::string& filePath)
{
	if (m_cachedFilePath == filePath && m_jsonCache)
	{
		return GetGoalLocationFromJson(*m_jsonCache);
	}

	m_jsonCache = LoadJsonFromFile(filePath);
	m_cachedFilePath = filePath;

	return GetGoalLocationFromJson(*m_jsonCache);
}

Vec3f LevelLoader::GetGoalScaleFromJson(const json& jsonObject)
{
	json goalJson = jsonObject["goal"];
	if (goalJson.is_null())
	{
		throw std::invalid_argument("Goal object not found in JSON.");
	}
	return GetVecFromJson(goalJson["scale"]);
}

Vec3f LevelLoader::GetGoalScaleFromJsonFile(const std::string& filePath)
{
	if (m_cachedFilePath == filePath && m_jsonCache)
	{
		return GetGoalScaleFromJson(*m_jsonCache);
	}

	m_jsonCache = LoadJsonFromFile(filePath);
	m_cachedFilePath = filePath;

	return GetGoalScaleFromJson(*m_jsonCache);
}

Vec3f GetVecFromJson(const json& jsonArray)
{
	if (!jsonArray.is_array() || jsonArray.size() != 3)
	{
		throw std::invalid_argument("Invalid JSON format for Vec3f. Expected an array of 3 elements.");
	}

	return Vec3f(jsonArray[0].get<float>(), jsonArray[1].get<float>(), jsonArray[2].get<float>());
}

Color4f GetColorFromJson(const json& jsonArray)
{
	if (!jsonArray.is_array() || jsonArray.size() != 4)
	{
		throw std::invalid_argument("Invalid JSON format for Color4f. Expected an array of 4 elements.");
	}
	return Color4f{ jsonArray[0].get<float>(), jsonArray[1].get<float>(), jsonArray[2].get<float>(), jsonArray[3].get<float>() };
}

std::unique_ptr<json> LoadJsonFromFile(const std::string& filePath)
{
	std::ifstream file(filePath);
	if (!file.is_open())
	{
		throw std::runtime_error("Could not open file: " + filePath);
	}
	return std::make_unique<json>(json::parse(file));
}
