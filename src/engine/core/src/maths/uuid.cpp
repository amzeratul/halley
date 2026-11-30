#include "halley/maths/uuid.h"
#include "halley/text/string_converter.h"
#include "halley/text/encode.h"
#include "halley/maths/random.h"
#include "halley/bytes/byte_serializer.h"
#include <cstring> // needed for memset and memcmp
#include "halley/data_structures/config_node.h"

using namespace Halley;

UUIDv4::UUIDv4(std::string_view strView)
{
	if (strView.length() != 36) {
		throw Exception("Invalid UUID format", HalleyExceptions::Utils);
	}
	const auto span = getWriteableBytes();
	Encode::decodeBase16(strView.substr(0, 8), span.subspan(0, 4));
	Encode::decodeBase16(strView.substr(9, 4), span.subspan(4, 2));
	Encode::decodeBase16(strView.substr(14, 4), span.subspan(6, 2));
	Encode::decodeBase16(strView.substr(19, 4), span.subspan(8, 2));
	Encode::decodeBase16(strView.substr(24, 12), span.subspan(10, 6));
}

UUIDv4::UUIDv4(const ConfigNode& node)
	: UUIDv4()
{
	if (node.getType() == ConfigNodeType::String) {
		if (auto value = tryParse(node.asString())) {
			*this = *value;
		}
	} else if (node.getType() == ConfigNodeType::Bytes) {
		*this = UUIDv4(node.asBytes());
	}
}

bool UUIDv4::isUUID(std::string_view strView)
{
	if (strView.length() != 36) {
		return false;
	}
	if (strView[8] != '-' || strView[13] != '-' || strView[18] != '-' || strView[23] != '-') {
		return false;
	}
	for (auto c: strView) {
		if (!(c >= '0' && c <= '9') && !(c >= 'a' && c <= 'f') && !(c >= 'A' && c <= 'F') && c != '-') {
			return false;
		}
	}
	return true;
}

std::optional<UUIDv4> UUIDv4::tryParse(std::string_view strView)
{
	if (!isUUID(strView)) {
		return {};
	}
	return UUIDv4(strView);
}

String UUIDv4::toString() const
{
	using namespace Encode;
	const auto span = getBytes();
    String result("........-....-....-....-............");
    auto resultSpan = result.asSpan();
    encodeBase16(span.subspan(0, 4), resultSpan.subspan(0, 8));
    encodeBase16(span.subspan(4, 2), resultSpan.subspan(9, 4));
    encodeBase16(span.subspan(6, 2), resultSpan.subspan(14, 4));
    encodeBase16(span.subspan(8, 2), resultSpan.subspan(19, 4));
    encodeBase16(span.subspan(10, 6), resultSpan.subspan(24, 12));
    return result;
}

ConfigNode UUIDv4::toConfigNode() const
{
	return ConfigNode(toString());
}

UUIDv4 UUIDv4::generate()
{
	UUIDv4 result;
	auto bs = result.getWriteableBytes();
	Random::getGlobal().getBytes(bs);
	result.setVersionBits();
	return result;
}

void UUIDv4::serialize(Serializer& s) const
{
	s << getBytes();
}

void UUIDv4::deserialize(Deserializer& s)
{
	s >> getWriteableBytes();
}

ConfigNode ConfigNodeSerializer<UUIDv4>::serialize(UUIDv4 id, const EntitySerializationContext& context)
{
	auto bytes = id.getBytes();
	Bytes result;
	result.resize(16);
	memcpy(result.data(), bytes.data(), 16);
	return ConfigNode(std::move(result));
}

UUIDv4 ConfigNodeSerializer<UUIDv4>::deserialize(const EntitySerializationContext& context, const ConfigNode& node)
{
	return UUIDv4(node.asBytes());
}
