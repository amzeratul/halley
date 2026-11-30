#include "halley/ui/ui_definition.h"

#include "halley/bytes/byte_serializer.h"
#include "halley/file_formats/yaml_convert.h"
#include "halley/maths/uuid.h"
#include "halley/resources/resource_data.h"

using namespace Halley;

UIDefinition::UIDefinition() = default;

UIDefinition::UIDefinition(ConfigNode node)
	: data(std::move(node))
{
	assignIds(data.getRoot());
}

UIDefinition::UIDefinition(ConfigFile file)
	: data(std::move(file))
{
	assignIds(data.getRoot());
}

std::unique_ptr<UIDefinition> UIDefinition::loadResource(ResourceLoader& loader)
{
	auto bytes = loader.getStatic(false);
	if (!bytes) {
		return {};
	}
	
	auto ui = std::make_unique<UIDefinition>();
	Deserializer s(bytes->getSpan());
	s >> *ui;

	return ui;
}

void UIDefinition::reload(Resource&& resource)
{
	auto& other = dynamic_cast<UIDefinition&>(resource);
	data = std::move(other.data);
}

void UIDefinition::serialize(Serializer& s) const
{
	s << data;
}

void UIDefinition::deserialize(Deserializer& s)
{
	s >> data;
	assignIds(getRoot());
}

const ConfigNode& UIDefinition::getRoot() const
{
	return data.getRoot();
}

ConfigNode& UIDefinition::getRoot()
{
	return data.getRoot();
}

UIDefinition::FindResult UIDefinition::findUUID(const String& id)
{
	if (id.isEmpty()) {
		return FindResult{ nullptr, nullptr, -1 };
	}
	return findUUID(nullptr, -1, data.getRoot(), id);
}

UIDefinition::FindResult UIDefinition::findUUID(ConfigNode* parent, int childIdx, ConfigNode& node, const String& id)
{
	if (node["uuid"].asString() == id) {
		return FindResult{ &node, parent, childIdx };
	}

	if (node.hasKey("children")) {
		auto& children = node["children"].asSequence();
		for (size_t i = 0; i < children.size(); ++i) {
			if (auto r = findUUID(&node, static_cast<int>(i), children[i], id); r.result != nullptr) {
				return r;
			}
		}
	}

	return FindResult{ nullptr, nullptr, -1 };
}

void UIDefinition::assignIds(ConfigNode& node)
{
	if (!node.hasKey("uuid") || node["uuid"].getType() == ConfigNodeType::Undefined) {
		node["uuid"] = UUIDv4::generate().toString();
	}
	if (node.hasKey("children")) {
		for (auto& c: node["children"].asSequence()) {
			assignIds(c);
		}
	}
}

void UIDefinition::parseYAML(gsl::span<const std::byte> yaml)
{
	YAMLConvert::parseConfig(data, yaml);
}

String UIDefinition::toYAML() const
{
	YAMLConvert::EmitOptions options;
	options.mapKeyOrder = {{ "uuid", "proportion", "border", "sizer", "widget", "behaviours", "children" }};
	return YAMLConvert::generateYAML(data.getRoot(), options);
}

void UIDefinition::makeDefault()
{
	ConfigNode widget = ConfigNode::MapType();
	widget["class"] = "widget";
	ConfigNode node = ConfigNode::MapType();
	node["widget"] = std::move(widget);
	assignIds(node);
	data.getRoot() = std::move(node);
}

ResourceMemoryUsage UIDefinition::getMemoryUsage() const
{
	return ResourceMemoryUsage{ data.getSizeBytes(), 0 };
}
