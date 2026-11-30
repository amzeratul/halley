#include <utility>
#include "halley/tools/project/project_properties.h"
#include "halley/tools/file/filesystem.h"
#include "halley/file_formats/yaml_convert.h"
#include "halley/maths/uuid.h"
#include "halley/support/logger.h"
using namespace Halley;

ProjectProperties::ProjectProperties(Path propertiesFile)
	: propertiesFile(std::move(propertiesFile))
{
	load();
}

const UUIDv4& ProjectProperties::getUUID() const
{
	return uuid;
}

const String& ProjectProperties::getName() const
{
	return name;
}

void ProjectProperties::setName(String n)
{
	name = std::move(n);
	dirty = true;
}

const String& ProjectProperties::getAssetPackManifest() const
{
	return assetPackManifest;
}

void ProjectProperties::setAssetPackManifest(String manifest)
{
	assetPackManifest = std::move(manifest);
	dirty = true;
}

const Vector<String>& ProjectProperties::getPlatforms() const
{
	return platforms;
}

void ProjectProperties::setPlatforms(Vector<String> platforms)
{
	this->platforms = std::move(platforms);
	dirty = true;
}

const String& ProjectProperties::getBinName() const
{
	return binName;
}

void ProjectProperties::setBinName(String binName)
{
	this->binName = std::move(binName);
	dirty = true;
}

bool ProjectProperties::getImportByExtension() const
{
	return importByExtension;
}

void ProjectProperties::setImportByExtension(bool enabled)
{
	importByExtension = enabled;
	dirty = true;
}

void ProjectProperties::setDefaultZoom(float zoom)
{
	defaultZoom = zoom;
	dirty = true;
}

float ProjectProperties::getDefaultZoom() const
{
	return defaultZoom;
}

const I18NLanguage& ProjectProperties::getOriginalLanguage() const
{
	return originalLanguage;
}

const Vector<I18NLanguage>& ProjectProperties::getLanguages() const
{
	return languages;
}

std::optional<std::pair<float, String>> ProjectProperties::getLanguageCost(const I18NLanguage& language) const
{
	if (const auto iter = languageCosts.find(language.getISOCode()); iter != languageCosts.end()) {
		auto split = iter->second.split(' ');
		return std::pair{ split[0].toFloat(), split.size() >= 2 ? split[1] : "" };
	}
	return std::nullopt;
}

const String& ProjectProperties::getLocalisationServer() const
{
	return localisationServer;
}

bool ProjectProperties::isDevEnvironment() const
{
	return devEnviromnent;
}

int ProjectProperties::getSteamAppId() const
{
	return steamAppId;
}

const String& ProjectProperties::getSteamBinPath() const
{
	return steamBinPath;
}

const LocalisationFilterRules& ProjectProperties::getLocFilterRules() const
{
	return locFilterRules;
}

void ProjectProperties::loadDefaults()
{
	uuid = UUIDv4::generate();
	name = "Halley Project";
	assetPackManifest = "halley_project/asset_manifest.yaml";
	binName = "";
	importByExtension = false;
	defaultZoom = 1.0f;
	platforms = {"pc"};
	originalLanguage = I18NLanguage("en");
	languages.clear();
	languages.push_back(originalLanguage);
	localisationServer = {};
	devEnviromnent = true;
	steamAppId = 0;
	steamBinPath = "";
	locFilterRules = {};
}

void ProjectProperties::load()
{
	loadDefaults();
	
	const auto data = Path::readFile(propertiesFile);
	if (!data.empty()) {
		auto file = YAMLConvert::parseConfig(data);
		const auto& node = file.getRoot();

		if (node.hasKey("uuid")) {
			uuid = UUIDv4(node["uuid"].asString());
		}
		if (node.hasKey("name")) {
			name = node["name"].asString();
		}
		if (node.hasKey("assetPackManifest")) {
			assetPackManifest = node["assetPackManifest"].asString();
		}
		if (node.hasKey("binName")) {
			binName = node["binName"].asString();
		}
		if (node.hasKey("importByExtension")) {
			importByExtension = node["importByExtension"].asBool();
		}
		if (node.hasKey("defaultZoom")) {
			defaultZoom = node["defaultZoom"].asFloat();
		}
		if (node.hasKey("platforms")) {
			platforms = node["platforms"].asVector<String>();
		}
		if (node.hasKey("originalLanguage")) {
			originalLanguage = node["originalLanguage"];
		}
		if (node.hasKey("languages")) {
			languages = node["languages"].asVector<I18NLanguage>();
		}
		if (node.hasKey("languageCosts")) {
			languageCosts = node["languageCosts"].asHashMap<String, String>();
		}
		if (node.hasKey("localisationServer")) {
			localisationServer = node["localisationServer"].asString();
		}
		if (node.hasKey("devEnvironment")) {
			devEnviromnent = node["devEnvironment"].asBool(true);
		}
		if (node.hasKey("steamAppId")) {
			steamAppId = node["steamAppId"].asInt(0);
		}
		if (node.hasKey("steamBinPath")) {
			steamBinPath = node["steamBinPath"].asString();
		}
		if (node.hasKey("locFilterRules")) {
			locFilterRules = LocalisationFilterRules(node["locFilterRules"]);
		}
	}
}

void ProjectProperties::save()
{
	ConfigNode node = ConfigNode::MapType();

	node["uuid"] = uuid.toString();
	node["name"] = name;
	node["assetPackManifest"] = assetPackManifest;
	node["binName"] = binName;
	node["importByExtension"] = importByExtension;
	node["defaultZoom"] = defaultZoom;
	node["platforms"] = platforms;
	node["originalLanguage"] = originalLanguage;
	node["languages"] = languages;

	const auto curFile = Path::readFile(propertiesFile);
	const auto yaml = YAMLConvert::generateYAML(node, YAMLConvert::EmitOptions());

	try {
		const auto newBytes = gsl::as_bytes(gsl::span<const char>(yaml.c_str(), yaml.length()));
		const auto oldBytes = gsl::as_bytes(gsl::span<const Byte>(curFile));
		if (!std::equal(newBytes.begin(), newBytes.end(), oldBytes.begin(), oldBytes.end())) {
			Path::writeFile(propertiesFile, yaml);
		}
		dirty = false;
	} catch (...) {
		Logger::logError("Unable to save preferences file.");
	}
}
