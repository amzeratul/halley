#include "halley/data_structures/config_node.h"
#include "halley/bytes/byte_serializer.h"
#include "halley/file_formats/config_file.h"
#include "halley/support/exception.h"
#include "../file_formats/config_file_serialization_state.h"
#include "halley/entity/world.h"
#include "halley/maths/ops.h"
#include "halley/utils/hash.h"
using namespace Halley;

ConfigNode::ConfigNode()
{
}

ConfigNode::ConfigNode(const ConfigNode& other)
{
	operator=(other);
}

ConfigNode::ConfigNode(const ConfigNode& other, ReferenceTag)
{
	type = ConfigNodeType::Reference;
	rawPtrData = &other;
}

ConfigNode::ConfigNode(ConfigNode&& other) noexcept
{
	*this = std::move(other);
}

ConfigNode::ConfigNode(MapType entryMap)
{
	operator=(std::move(entryMap));
}

ConfigNode::ConfigNode(SequenceType entryList)
{
	operator=(std::move(entryList));
}

ConfigNode::ConfigNode(String value)
{
	operator=(std::move(value));
}

ConfigNode::ConfigNode(const std::string_view& value)
{
	operator=(value);
}

ConfigNode::ConfigNode(const char* value)
{
	operator=(value);
}

ConfigNode::ConfigNode(const char* value, RawStringTag)
{
	reset();
	type = ConfigNodeType::RawString;
	rawStrData = value;
}

ConfigNode::ConfigNode(bool value)
{
	operator=(value);
}

ConfigNode::ConfigNode(int value)
{
	operator=(value);
}

ConfigNode::ConfigNode(uint32_t value)
{
	operator=(value);
}

ConfigNode::ConfigNode(int64_t value)
{
	operator=(value);
}

ConfigNode::ConfigNode(EntityId value)
{
	operator=(value);
}

ConfigNode::ConfigNode(float value)
{
	operator=(value);
}

ConfigNode::ConfigNode(Vector2i value)
{
	operator=(value);
}

ConfigNode::ConfigNode(Vector2f value)
{
	operator=(value);
}

ConfigNode::ConfigNode(Vector3i value)
{
	operator=(value);
}

ConfigNode::ConfigNode(Vector3f value)
{
	operator=(value);
}

ConfigNode::ConfigNode(Vector4i value)
{
	operator=(value);
}

ConfigNode::ConfigNode(Vector4f value)
{
	operator=(value);
}

ConfigNode::ConfigNode(Rect4i value)
{
	operator=(value);
}

ConfigNode::ConfigNode(Rect4f value)
{
	operator=(value);
}

ConfigNode::ConfigNode(Bytes value)
{
	operator=(std::move(value));
}

ConfigNode::ConfigNode(NoopType value)
{
	operator=(value);
}

ConfigNode::ConfigNode(DelType value)
{
	operator=(value);
}

ConfigNode::ConfigNode(IdxType value)
{
	operator=(value);
}

ConfigNode::ConfigNode(Range<float> value)
{
	operator=(value);
}

ConfigNode::ConfigNode(Range<int> value)
{
	operator=(value);
}

bool ConfigNode::removeKey(const PrehashedStringView& key, bool unsetMapIfEmpty)
{
	if (type == ConfigNodeType::Map || type == ConfigNodeType::DeltaMap) {
		auto& map = asMap();
		const auto iter = map.find(key.str, key.hash);
		const bool hadKey = iter != map.end();
		if (hadKey) {
			map.erase(iter);
		}

		if (unsetMapIfEmpty && map.empty()) {
			*this = ConfigNode();
		}

		return hadKey;
	}
	return false;
}

ConfigNode::~ConfigNode()
{
	reset();
}

ConfigNode& ConfigNode::operator=(const ConfigNode& other)
{
	const auto otherType = other.type;
	const auto otherAuxData = other.auxData;
	const auto otherPtr = other.rawPtrData;

	switch (other.type) {
		case ConfigNodeType::String:
			if (type == ConfigNodeType::String) {
				*strData = *other.strData;
			} else {
				*this = *other.strData;
			}
			break;
		case ConfigNodeType::Sequence:
		case ConfigNodeType::DeltaSequence:
			*this = other.asSequence();
			break;
		case ConfigNodeType::Map:
		case ConfigNodeType::DeltaMap:
			*this = other.asMap();
			break;
		case ConfigNodeType::Int:
			*this = other.asInt();
			break;
		case ConfigNodeType::Int64:
			*this = other.asInt64();
			break;
		case ConfigNodeType::Bool:
			*this = other.asBool();
			break;
		case ConfigNodeType::EntityId:
			*this = other.asEntityId();
			break;
		case ConfigNodeType::Float:
			*this = other.asFloat();
			break;
		case ConfigNodeType::Int2:
		case ConfigNodeType::Idx:
			*this = other.asVector2i();
			break;
		case ConfigNodeType::Float2:
			*this = other.asVector2f();
			break;
		case ConfigNodeType::Bytes:
			if (type == ConfigNodeType::Bytes) {
				*bytesData = *other.bytesData;
			} else {
				*this = other.asBytes();
			}
			break;
		case ConfigNodeType::MapRef:
		case ConfigNodeType::RawString:
		case ConfigNodeType::Reference:
			reset();
			rawPtrData = otherPtr;
			break;
		case ConfigNodeType::Undefined:
		case ConfigNodeType::Noop:
		case ConfigNodeType::Del:
			reset();
			break;
		default:
			throw Exception("Unknown configuration node type.", HalleyExceptions::Resources);
	}

	type = otherType;
	auxData = otherAuxData;

	return *this;
}

ConfigNode& ConfigNode::operator=(ConfigNode&& other) noexcept
{
	const auto otherType = other.type;
	const auto otherPtr = other.rawPtrData;
	const auto otherAuxData = other.auxData;
#if defined(STORE_CONFIG_NODE_PARENTING)
	auto otherParent = std::move(other.parent);
#endif
	other.type = ConfigNodeType::Undefined;
	other.rawPtrData = nullptr;

	reset();

	type = otherType;
	rawPtrData = otherPtr;
	auxData = otherAuxData;
#if defined(STORE_CONFIG_NODE_PARENTING)
	parent = std::move(otherParent);
#endif

	return *this;
}

ConfigNode& ConfigNode::operator=(bool value)
{
	reset();
	type = ConfigNodeType::Bool;
	intData = value ? 1 : 0;
	return *this;
}

ConfigNode& ConfigNode::operator=(int value)
{
	reset();
	type = ConfigNodeType::Int;
	intData = value;
	return *this;
}

ConfigNode& ConfigNode::operator=(uint32_t value)
{
	reset();
	type = ConfigNodeType::Int;
	intData = value;
	return *this;
}

ConfigNode& ConfigNode::operator=(int64_t value)
{
	reset();
	type = ConfigNodeType::Int64;
	int64Data = value;
	return *this;
}

ConfigNode& ConfigNode::operator=(EntityId value)
{
	reset();
	type = ConfigNodeType::EntityId;
	int64Data = value.value;
	return *this;
}

ConfigNode& ConfigNode::operator=(float value)
{
	reset();
	type = ConfigNodeType::Float;
	floatData = value;
	return *this;
}

ConfigNode& ConfigNode::operator=(Vector2i value)
{
	reset();
	type = ConfigNodeType::Int2;
	vec2iData = value;
	return *this;
}

ConfigNode& ConfigNode::operator=(Vector2f value)
{
	reset();
	type = ConfigNodeType::Float2;
	vec2fData = value;
	return *this;
}

ConfigNode& ConfigNode::operator=(Vector3i value)
{
	SequenceType seq;
	seq.reserve(3);
	seq += ConfigNode(value.x);
	seq += ConfigNode(value.y);
	seq += ConfigNode(value.z);
	return *this = std::move(seq);
}

ConfigNode& ConfigNode::operator=(Vector3f value)
{
	SequenceType seq;
	seq.reserve(3);
	seq += ConfigNode(value.x);
	seq += ConfigNode(value.y);
	seq += ConfigNode(value.z);
	return *this = std::move(seq);
}

ConfigNode& ConfigNode::operator=(Vector4i value)
{
	SequenceType seq;
	seq.reserve(4);
	seq += ConfigNode(value.x);
	seq += ConfigNode(value.y);
	seq += ConfigNode(value.z);
	seq += ConfigNode(value.w);
	return *this = std::move(seq);
}

ConfigNode& ConfigNode::operator=(Vector4f value)
{
	SequenceType seq;
	seq.reserve(4);
	seq += ConfigNode(value.x);
	seq += ConfigNode(value.y);
	seq += ConfigNode(value.z);
	seq += ConfigNode(value.w);
	return *this = std::move(seq);
}

ConfigNode& ConfigNode::operator=(Rect4i value)
{
	SequenceType seq;
	seq.reserve(4);
	seq += ConfigNode(value.getP1().x);
	seq += ConfigNode(value.getP1().y);
	seq += ConfigNode(value.getP2().x);
	seq += ConfigNode(value.getP2().y);
	return *this = std::move(seq);
}

ConfigNode& ConfigNode::operator=(Rect4f value)
{
	SequenceType seq;
	seq.reserve(4);
	seq += ConfigNode(value.getP1().x);
	seq += ConfigNode(value.getP1().y);
	seq += ConfigNode(value.getP2().x);
	seq += ConfigNode(value.getP2().y);
	return *this = std::move(seq);
}

ConfigNode& ConfigNode::operator=(Range<float> value)
{
	reset();
	type = ConfigNodeType::Float2;
	vec2fData = Vector2f(value.start, value.end);
	return *this;
}

ConfigNode& ConfigNode::operator=(Range<int> value)
{
	reset();
	type = ConfigNodeType::Int2;
	vec2iData = Vector2i(value.start, value.end);
	return *this;
}

ConfigNode& ConfigNode::operator=(const std::string_view& value)
{
	*this = String(value);
	return *this;
}

namespace {
	template<MathRelOp op>
	struct Cmp {
		template<typename T>
		bool compare(const T& a, const T& b) const
		{
			return MathOps::compare<op, T>(a, b);
		}

		template<typename T>
		bool compareEq(const T& a, const T& b) const
		{
			if constexpr (op == MathRelOp::Equal || op == MathRelOp::Different) {
				return MathOps::compareEq<op, T>(a, b);
			} else {
				throw Exception("Unsupported comparison for this type", HalleyExceptions::Utils);
			}
		}
	};

	template<MathRelOp op>
	bool compareStrictOrder(const ConfigNode& a, const ConfigNode& b)
	{
		Cmp<op> cmp;

		const auto aType = a.getType();
		const auto bType = b.getType();
		HalleyAssertDebug(aType < bType);

		if (aType == ConfigNodeType::Int && bType == ConfigNodeType::Float) {
			return cmp.compare(a.asFloat(), b.asFloat());
		}
		if (aType == ConfigNodeType::Int && bType == ConfigNodeType::Int64) {
			return cmp.compare(a.asInt64(), b.asInt64());
		}
		if (aType == ConfigNodeType::Float && bType == ConfigNodeType::Int64) {
			return cmp.compare(a.asFloat(), b.asFloat());
		}
		if (aType == ConfigNodeType::Int && bType == ConfigNodeType::Bool) {
			return cmp.compare(a.asInt(), b.asInt());
		}
		if (aType == ConfigNodeType::Sequence && bType == ConfigNodeType::Int2 && a.asSequence().size() >= 2) {
			return cmp.compare(a.asVector2i(), b.asVector2i());
		}
		if (aType == ConfigNodeType::Sequence && bType == ConfigNodeType::Float2 && a.asSequence().size() >= 2) {
			return cmp.compare(a.asVector2f(), b.asVector2f());
		}
		if (aType == ConfigNodeType::Sequence && (bType == ConfigNodeType::Float || bType == ConfigNodeType::Int) && a.asSequence().size() == 2) {
			return cmp.compare(a.asVector2f().length(), b.asFloat());
		}
		if ((aType == ConfigNodeType::Float || aType == ConfigNodeType::Int) && (bType == ConfigNodeType::Float2 || bType == ConfigNodeType::Int2)) {
			return cmp.compare(a.asFloat(), b.asVector2f().length());
		}
		if (aType == ConfigNodeType::String && bType == ConfigNodeType::RawString) {
			return cmp.compare(a.asStringView(), b.asStringView());
		}
		if (aType == ConfigNodeType::Map && bType == ConfigNodeType::MapRef) {
			return cmp.compareEq(a.asMap(), b.asMap());
		}

		return cmp.compare(0, 1);
	}

	template<MathRelOp op>
	bool compare(const ConfigNode& a, const ConfigNode& b)
	{
		if (a.getType() == b.getType()) {
			Cmp<op> cmp;
			switch (a.getType()) {
				case ConfigNodeType::String:
				case ConfigNodeType::RawString:
					return cmp.compare(a.asStringView(), b.asStringView());
				case ConfigNodeType::Sequence:
				case ConfigNodeType::DeltaSequence:
					return cmp.compare(a.asSequence(), b.asSequence());
				case ConfigNodeType::Map:
				case ConfigNodeType::DeltaMap:
				case ConfigNodeType::MapRef:
					return cmp.compareEq(a.asMap(), b.asMap());
				case ConfigNodeType::Int:
					return cmp.compare(a.asInt(), b.asInt());
				case ConfigNodeType::Bool:
					return cmp.compare(a.asBool(), b.asBool());
				case ConfigNodeType::Int64:
					return cmp.compare(a.asInt64(), b.asInt64());
				case ConfigNodeType::EntityId:
					return cmp.compare(a.asEntityId(), b.asEntityId());
				case ConfigNodeType::Float:
					return cmp.compare(a.asFloat(), b.asFloat());
				case ConfigNodeType::Int2:
				case ConfigNodeType::Idx:
					return cmp.compare(a.asVector2i(), b.asVector2i());
				case ConfigNodeType::Float2:
					return cmp.compare(a.asVector2f(), b.asVector2f());
				case ConfigNodeType::Bytes:
					return cmp.compare(a.asBytes(), b.asBytes());
				default:
					return cmp.compare(0, 0);
			}
		} else if (a.getType() < b.getType()) {
			return compareStrictOrder<op>(a, b);
		} else {
			return compareStrictOrder<MathOps::getFlipArguments<op>()>(b, a);
		}
	}
}

bool ConfigNode::operator==(const ConfigNode& other) const
{
	return compare<MathRelOp::Equal>(*this, other);
}

bool ConfigNode::operator!=(const ConfigNode& other) const
{
	return compare<MathRelOp::Different>(*this, other);
}

bool ConfigNode::operator>(const ConfigNode& other) const
{
	return compare<MathRelOp::Greater>(*this, other);
}

bool ConfigNode::operator<(const ConfigNode& other) const
{
	return compare<MathRelOp::Less>(*this, other);
}

bool ConfigNode::operator>=(const ConfigNode& other) const
{
	return compare<MathRelOp::GreaterOrEqual>(*this, other);
}

bool ConfigNode::operator<=(const ConfigNode& other) const
{
	return compare<MathRelOp::LessOrEqual>(*this, other);
}

bool ConfigNode::compareTo(MathRelOp op, const ConfigNode& other) const
{
	switch (op) {
	case MathRelOp::Equal:
		return compare<MathRelOp::Equal>(*this, other);
	case MathRelOp::Different:
		return compare<MathRelOp::Different>(*this, other);
	case MathRelOp::Less:
		return compare<MathRelOp::Less>(*this, other);
	case MathRelOp::LessOrEqual:
		return compare<MathRelOp::LessOrEqual>(*this, other);
	case MathRelOp::Greater:
		return compare<MathRelOp::Greater>(*this, other);
	case MathRelOp::GreaterOrEqual:
		return compare<MathRelOp::GreaterOrEqual>(*this, other);
	}
	return false;
}

bool ConfigNode::operator==(std::string_view str) const
{
	const auto t = getType();
	if (t == ConfigNodeType::String || t == ConfigNodeType::RawString) {
		return asStringView() == str;
	} else if (t == ConfigNodeType::Undefined) {
		return false;
	} else {
		return asString() == str;
	}
}

bool ConfigNode::operator!=(std::string_view str) const
{
	const auto t = getType();
	if (t == ConfigNodeType::String || t == ConfigNodeType::RawString) {
		return asStringView() != str;
	} else if (t == ConfigNodeType::Undefined) {
		return true;
	} else {
		return asString() != str;
	}
}

ConfigNode& ConfigNode::operator=(Bytes value)
{
	if (type == ConfigNodeType::Bytes) {
		*bytesData = std::move(value);
	} else {
		reset();
		type = ConfigNodeType::Bytes;
		bytesData = new Bytes(std::move(value));
	}
	return *this;
}

ConfigNode& ConfigNode::operator=(gsl::span<const std::byte> bytes)
{
	if (type == ConfigNodeType::Bytes) {
		bytesData->resize(bytes.size_bytes());
		memcpy(bytesData->data(), bytes.data(), bytes.size_bytes());
	} else {
		reset();
		type = ConfigNodeType::Bytes;
		auto b = new Bytes(bytes.size_bytes());
		memcpy(b->data(), bytes.data(), bytes.size_bytes());
		bytesData = b;
	}
	return *this;
}

ConfigNode& ConfigNode::operator=(MapType entry) 
{
	if (type == ConfigNodeType::Map) {
		*mapData = std::move(entry);
	} else {
		reset();
		type = ConfigNodeType::Map;
		mapData = new MapType(std::move(entry));
	}
	return *this;
}

ConfigNode& ConfigNode::operator=(SequenceType entry) 
{
	if (type == ConfigNodeType::Sequence) {
		*sequenceData = std::move(entry);
	} else {
		reset();
		type = ConfigNodeType::Sequence;
		sequenceData = new SequenceType(std::move(entry));
	}
	return *this;
}

ConfigNode& ConfigNode::operator=(const char* value)
{
	if (type == ConfigNodeType::String) {
		*strData = value;
	} else {
		reset();
		type = ConfigNodeType::String;
		strData = new String(value);
	}
	return *this;
}

ConfigNode& ConfigNode::operator=(String entry) 
{
	if (type == ConfigNodeType::String) {
		*strData = std::move(entry);
	} else {
		reset();
		type = ConfigNodeType::String;
		strData = new String(std::move(entry));
	}
	return *this;
}

ConfigNode& ConfigNode::operator=(NoopType value)
{
	reset();
	type = ConfigNodeType::Noop;
	return *this;
}

ConfigNode& ConfigNode::operator=(DelType value)
{
	reset();
	type = ConfigNodeType::Del;
	return *this;
}

ConfigNode& ConfigNode::operator=(IdxType value)
{
	reset();
	type = ConfigNodeType::Idx;
	vec2iData = Vector2i(value.start, value.len);
	return *this;
}

const ConfigNode& ConfigNode::dereference() const
{
	if (type == ConfigNodeType::Reference) {
		return *static_cast<const ConfigNode*>(rawPtrData);
	}
	throw Exception("Cannot dereference a non-reference ConfigNode", HalleyExceptions::Utils);
}

void ConfigNode::serialize(Serializer& s) const
{
	if (type == ConfigNodeType::Reference) [[unlikely]] {
		dereference().serialize(s);
		return;
	}

	if (type == ConfigNodeType::RawString) [[unlikely]] {
		s << ConfigNodeType::String;
	} else if (type == ConfigNodeType::MapRef) [[unlikely]] {
		s << ConfigNodeType::Map;
	} else {
		s << type;
	}

	switch (type) {
		case ConfigNodeType::String:
		case ConfigNodeType::RawString:
			s << asStringView();
			break;
		case ConfigNodeType::Sequence:
			s << asSequence();
			break;
		case ConfigNodeType::Map:
		case ConfigNodeType::MapRef:
			s << asMap();
			break;
		case ConfigNodeType::Bool:
			s << asBool();
			break;
		case ConfigNodeType::Int:
			s << asInt();
			break;
		case ConfigNodeType::Int64:
			s << asInt64();
			break;
		case ConfigNodeType::EntityId:
			if (s.getOptions().world) {
				if (auto entityId = asEntityId(); entityId.isValid()) {
					if (auto entity = s.getOptions().world->tryGetRawEntity(entityId)) {
						s << entity->getInstanceUUID();
					} else {
						s << UUIDv4();
					}
				} else {
					s << UUIDv4();
				}
			} else {
				s << asEntityId().value;
			}
			break;
		case ConfigNodeType::Float:
			s << asFloat();
			break;
		case ConfigNodeType::Int2:
		case ConfigNodeType::Idx:
			s << asVector2i();
			break;
		case ConfigNodeType::Float2:
			s << asVector2f();
			break;
		case ConfigNodeType::Bytes:
			s << asBytes();
			break;
		case ConfigNodeType::DeltaMap:
			s << asMap();
			s << auxData;
			break;
		case ConfigNodeType::DeltaSequence:
			s << asSequence();
			s << auxData;
			break;
		case ConfigNodeType::Undefined:
		case ConfigNodeType::Del:
		case ConfigNodeType::Noop:
		{
			break;
		}
		default:
			throw Exception("Unknown configuration node type: " + toString(type), HalleyExceptions::Resources);
	}

	const auto* state = s.getState<ConfigFileSerializationState>();
	if (state && state->storeFilePosition) {
#if defined(STORE_CONFIG_NODE_PARENTING)
		if (parent) {
			s << parent->line;
			s << parent->column;
		} else {
			s << 0 << 0;
		}
#else
		s << 0 << 0;
#endif
	}
}

void ConfigNode::deserialize(Deserializer& s)
{
	ConfigNodeType incomingType;
	s >> incomingType;

	switch (incomingType) {
		case ConfigNodeType::String:
			deserializeContents<String>(s);
			break;
		case ConfigNodeType::Sequence:
			deserializeContents<SequenceType>(s);
			break;
		case ConfigNodeType::Map:
			deserializeContents<MapType>(s);
			break;
		case ConfigNodeType::Bool:
			deserializeContents<bool>(s);
			break;
		case ConfigNodeType::Int:
			deserializeContents<int>(s);
			break;
		case ConfigNodeType::Int64:
			deserializeContents<int64_t>(s);
			break;
		case ConfigNodeType::EntityId:
			if (s.getOptions().world != nullptr) {
				UUIDv4 uuid;
				s >> uuid;
				if (auto entity = s.getOptions().world->findEntity(uuid)) {
					*this = entity->getEntityId();
				} else {
					*this = EntityId();
				}
			} else {
				EntityId result;
				s >> result.value;
				*this = result;
			}
			break;
		case ConfigNodeType::Float:
			deserializeContents<float>(s);
			break;
		case ConfigNodeType::Int2:
		case ConfigNodeType::Idx:
			deserializeContents<Vector2i>(s);
			break;
		case ConfigNodeType::Float2:
			deserializeContents<Vector2f>(s);
			break;
		case ConfigNodeType::Bytes:
			deserializeContents<Bytes>(s);
			break;
		case ConfigNodeType::DeltaMap:
			deserializeContents<MapType>(s);
			s >> auxData;
			break;
		case ConfigNodeType::DeltaSequence:
			deserializeContents<SequenceType>(s);
			s >> auxData;
			break;
		case ConfigNodeType::Noop:
		case ConfigNodeType::Del:
		case ConfigNodeType::Undefined:
		{
			reset();
			break;
		}
		default:
			throw Exception("Unknown configuration node type: " + toString(int(incomingType)), HalleyExceptions::Resources);
	}

	type = incomingType;

	const auto state = s.getState<ConfigFileSerializationState>();
	if (state && state->storeFilePosition) {
		[[maybe_unused]] int line;
		[[maybe_unused]] int column;
		s >> line >> column;

#if defined(STORE_CONFIG_NODE_PARENTING)
		// setOriginalPosition(line, column);
		if (parent) {
			parent->line = line;
			parent->column = column;
		}
#endif
	}
}

int ConfigNode::asInt() const
{
	if (type == ConfigNodeType::Int) {
		return intData;
	} else if (type == ConfigNodeType::Float) {
		return int(floatData);
	} else if (type == ConfigNodeType::String || type == ConfigNodeType::RawString) {
		return String::toInteger(asStringView());
	} else if (type == ConfigNodeType::Int64) {
		return int(int64Data);
	} else if (type == ConfigNodeType::EntityId && int64Data == -1) {
		return -1;
	} else if (type == ConfigNodeType::Bool) {
		return intData;
	} else if (type == ConfigNodeType::Reference) {
		return dereference().asInt();
	} else {
		throw Exception(getNodeDebugId() + " cannot be converted to int.", HalleyExceptions::Resources);
	}
}

int64_t ConfigNode::asInt64() const
{
	if (type == ConfigNodeType::Int64 || type == ConfigNodeType::EntityId) {
		return int64Data;
	} else if (type == ConfigNodeType::Int) {
		return intData;
	} else if (type == ConfigNodeType::Float) {
		return int64_t(floatData);
	} else if (type == ConfigNodeType::Bool) {
		return intData;
	} else if (type == ConfigNodeType::String || type == ConfigNodeType::RawString) {
		return String::toInteger64(asStringView());
	} else if (type == ConfigNodeType::Reference) {
		return dereference().asInt64();
	} else {
		throw Exception(getNodeDebugId() + " cannot be converted to int64.", HalleyExceptions::Resources);
	}
}

EntityId ConfigNode::asEntityId() const
{
	if (type == ConfigNodeType::EntityId || type == ConfigNodeType::Int64) {
		return EntityId{ int64Data };
	} else if (type == ConfigNodeType::Int && intData == -1) {
		return EntityId{};
	} else if (type == ConfigNodeType::Float && std::abs(floatData + 1.0f) < 0.0001f) {
		return EntityId{};
	} else if (type == ConfigNodeType::Reference) {
		return dereference().asEntityId();
	} else {
		throw Exception(getNodeDebugId() + " cannot be converted to EntityId.", HalleyExceptions::Resources);
	}
}

float ConfigNode::asFloat() const
{
	if (type == ConfigNodeType::Int) {
		return float(intData);
	} else if (type == ConfigNodeType::Float) {
		return floatData;
	} else if (type == ConfigNodeType::Int64) {
		return float(int64Data);
	} else if (type == ConfigNodeType::Bool) {
		return float(intData);
	} else if (type == ConfigNodeType::String || type == ConfigNodeType::RawString) {
		return String::toFloat(asStringView());
	} else if (type == ConfigNodeType::EntityId && int64Data == -1) {
		return -1.0f;
	} else if (type == ConfigNodeType::Reference) {
		return dereference().asFloat();
	} else {
		throw Exception(getNodeDebugId() + " cannot be converted to float.", HalleyExceptions::Resources);
	}
}

bool ConfigNode::asBool() const
{
	if (type == ConfigNodeType::Int || type == ConfigNodeType::Bool) {
		return intData != 0;
	} else if (type == ConfigNodeType::Float) {
		return floatData != 0;
	} else if (type == ConfigNodeType::Int64) {
		return int64Data != 0;
	} else if (type == ConfigNodeType::String || type == ConfigNodeType::RawString) {
		const auto& str = asStringView();
		if (str == "true") {
			return true;
		} else if (str == "false" || str == "0") {
			return false;
		}
		return !str.empty();
	} else if (type == ConfigNodeType::EntityId) {
		return int64Data != -1;
	} else if (type == ConfigNodeType::Reference) {
		return dereference().asBool();
	}
	return type != ConfigNodeType::Undefined;
}

Vector2i ConfigNode::asVector2i() const
{
	return doAsVector2i(false);
}

Vector2i ConfigNode::doAsVector2i(bool expandScalar) const
{
	if (type == ConfigNodeType::Int2 || type == ConfigNodeType::Idx) {
		return vec2iData;
	} else if (type == ConfigNodeType::Float2) {
		return Vector2i(vec2fData);
	} else if (type == ConfigNodeType::Int || type == ConfigNodeType::Float) {
		return Vector2i(asInt(), expandScalar ? asInt() : 0);
	} else if (type == ConfigNodeType::Sequence) {
		const auto& seq = asSequence().const_span();
		if (seq.size() >= 2) [[likely]] {
			return Vector2i(seq[0].asInt(), seq[1].asInt());
		} else if (seq.size() >= 1) {
			return Vector2i(seq[0].asInt(), 0);
		} else {
			return {};
		}
	} else if (type == ConfigNodeType::Reference) {
		return dereference().doAsVector2i(expandScalar);
	} else {
		throw Exception(getNodeDebugId() + " is not a vector2 type", HalleyExceptions::Resources);
	}
}

Vector2f ConfigNode::asVector2f() const
{
	return doAsVector2f(false);
}

Vector2f ConfigNode::doAsVector2f(bool expandScalar) const
{
	if (type == ConfigNodeType::Int2) {
		return Vector2f(vec2iData);
	} else if (type == ConfigNodeType::Float2) {
		return vec2fData;
	} else if (type == ConfigNodeType::Int || type == ConfigNodeType::Float) {
		return Vector2f(asFloat(), expandScalar ? asFloat() : 0);
	} else if (type == ConfigNodeType::Sequence) {
		const auto& seq = asSequence().const_span();
		if (seq.size() >= 2) [[likely]] {
			return Vector2f(seq[0].asFloat(), seq[1].asFloat());
		} else if (seq.size() >= 1) {
			return Vector2f(seq[0].asFloat(), 0);
		} else {
			return {};
		}
	} else if (type == ConfigNodeType::Reference) {
		return dereference().doAsVector2f(expandScalar);
	} else {
		throw Exception(getNodeDebugId() + " is not a vector2 type", HalleyExceptions::Resources);
	}
}

Vector3i ConfigNode::asVector3i() const
{
	return doAsVector3i(false);
}

Vector3i ConfigNode::doAsVector3i(bool expandScalar) const
{
	if (type == ConfigNodeType::Sequence) {
		const auto& seq = asSequence();
		return Vector3i(seq.at(0).asInt(), seq.size() >= 2 ? seq.at(1).asInt() : 0, seq.size() >= 3 ? seq.at(2).asInt() : 0);
	} else if (type == ConfigNodeType::Float2 || type == ConfigNodeType::Int2) {
		return Vector3i(asVector2i(), 0);
	} else if (type == ConfigNodeType::Int || type == ConfigNodeType::Float) {
		const auto v0 = asInt();
		const auto v1 = expandScalar ? v0 : 0;
		return Vector3i(v0, v1, v1);
	} else if (type == ConfigNodeType::Reference) {
		return dereference().doAsVector3i(expandScalar);
	} else {
		throw Exception(getNodeDebugId() + " is not a vector3 type", HalleyExceptions::Resources);
	}
}

Vector3f ConfigNode::asVector3f() const
{
	return doAsVector3f(false);
}

Vector3f ConfigNode::doAsVector3f(bool expandScalar) const
{
	if (type == ConfigNodeType::Sequence) {
		const auto& seq = asSequence();
		return Vector3f(seq.at(0).asFloat(), seq.size() >= 2 ? seq.at(1).asFloat() : 0.0f, seq.size() >= 3 ? seq.at(2).asFloat() : 0.0f);
	} else if (type == ConfigNodeType::Float2 || type == ConfigNodeType::Int2) {
		return Vector3f(asVector2f(), 0);
	} else if (type == ConfigNodeType::Int || type == ConfigNodeType::Float) {
		const auto v0 = asFloat();
		const auto v1 = expandScalar ? v0 : 0;
		return Vector3f(v0, v1, v1);
	} else if (type == ConfigNodeType::Reference) {
		return dereference().doAsVector3f(expandScalar);
	} else {
		throw Exception(getNodeDebugId() + " is not a vector3 type", HalleyExceptions::Resources);
	}
}

Vector4i ConfigNode::asVector4i() const
{
	return doAsVector4i(false);
}

Vector4i ConfigNode::doAsVector4i(bool expandScalar) const
{
	if (type == ConfigNodeType::Sequence) {
		const auto& seq = asSequence();
		return Vector4i(seq.at(0).asInt(), seq.at(1).asInt(), seq.at(2).asInt(), seq.at(3).asInt());
	} else if (type == ConfigNodeType::Int || type == ConfigNodeType::Float) {
		const auto v0 = asInt();
		const auto v1 = expandScalar ? v0 : 0;
		return Vector4i(v0, v1, v1, v1);
	} else if (type == ConfigNodeType::Reference) {
		return dereference().doAsVector4i(expandScalar);
	} else {
		throw Exception(getNodeDebugId() + " is not a vector4 type", HalleyExceptions::Resources);
	}
}

Vector4f ConfigNode::asVector4f() const
{
	return doAsVector4f(false);
}

Vector4f ConfigNode::doAsVector4f(bool expandScalar) const
{
	if (type == ConfigNodeType::Sequence) {
		const auto& seq = asSequence();
		return Vector4f(seq.at(0).asFloat(), seq.at(1).asFloat(), seq.at(2).asFloat(), seq.at(3).asFloat());
	} else if (type == ConfigNodeType::Int || type == ConfigNodeType::Float) {
		const auto v0 = asFloat();
		const auto v1 = expandScalar ? v0 : 0;
		return Vector4f(v0, v1, v1, v1);
	} else if (type == ConfigNodeType::Reference) {
		return dereference().doAsVector4f(expandScalar);
	} else {
		throw Exception(getNodeDebugId() + " is not a vector4 type", HalleyExceptions::Resources);
	}
}

Rect4i ConfigNode::asRect4i() const
{
	if (type == ConfigNodeType::Sequence) {
		const auto& seq = asSequence();
		return Rect4i(Vector2i(seq.at(0).asInt(), seq.at(1).asInt()), Vector2i(seq.at(2).asInt(), seq.at(3).asInt()));
	} else if (type == ConfigNodeType::Reference) {
		return dereference().asRect4i();
	} else {
		throw Exception(getNodeDebugId() + " is not a rect4 type", HalleyExceptions::Resources);
	}
}

Rect4f ConfigNode::asRect4f() const
{
	if (type == ConfigNodeType::Sequence) {
		const auto& seq = asSequence();
		return Rect4f(Vector2f(seq.at(0).asFloat(), seq.at(1).asFloat()), Vector2f(seq.at(2).asFloat(), seq.at(3).asFloat()));
	} else if (type == ConfigNodeType::Reference) {
		return dereference().asRect4f();
	} else {
		throw Exception(getNodeDebugId() + " is not a rect4 type", HalleyExceptions::Resources);
	}
}

Range<int> ConfigNode::asIntRange() const
{
	if (type == ConfigNodeType::Int2) {
		return Range<int>(vec2iData.x, vec2iData.y);
	} else if (type == ConfigNodeType::Float2) {
		return Range<int>(int(vec2fData.x), int(vec2fData.y));
	} else if (type == ConfigNodeType::Sequence) {
		const auto& seq = asSequence();
		return Range<int>(seq.at(0).asInt(), seq.at(1).asInt());
	} else if (type == ConfigNodeType::Int || type == ConfigNodeType::Float) {
		const auto v = asInt();
		return Range<int>(v, v);
	} else if (type == ConfigNodeType::Reference) {
		return dereference().asIntRange();
	} else {
		throw Exception(getNodeDebugId() + " is not a range type", HalleyExceptions::Resources);
	}
}

Range<float> ConfigNode::asFloatRange() const
{
	if (type == ConfigNodeType::Int2) {
		return Range<float>(static_cast<float>(vec2iData.x), static_cast<float>(vec2iData.y));
	} else if (type == ConfigNodeType::Float2) {
		return Range<float>(vec2fData.x, vec2fData.y);
	} else if (type == ConfigNodeType::Sequence) {
		const auto& seq = asSequence();
		return Range<float>(seq.at(0).asFloat(), seq.at(1).asFloat());
	} else if (type == ConfigNodeType::Int || type == ConfigNodeType::Float) {
		const auto v = asFloat();
		return Range<float>(v, v);
	} else if (type == ConfigNodeType::Reference) {
		return dereference().asFloatRange();
	} else {
		throw Exception(getNodeDebugId() + " is not a range type", HalleyExceptions::Resources);
	}
}

const Bytes& ConfigNode::asBytes() const
{
	if (type == ConfigNodeType::Bytes) {
		return *bytesData;
	} else if (type == ConfigNodeType::Reference) {
		return dereference().asBytes();
	} else {
		throw Exception(getNodeDebugId() + " is not a byte sequence type", HalleyExceptions::Resources);
	}
}

Vector2i ConfigNode::asVector2i(Vector2i defaultValue, bool expandScalar) const
{
	if (getType() == ConfigNodeType::Undefined) {
		return defaultValue;
	} else {
		return doAsVector2i(expandScalar);
	}
}

Vector2f ConfigNode::asVector2f(Vector2f defaultValue, bool expandScalar) const
{
	if (getType() == ConfigNodeType::Undefined) {
		return defaultValue;
	} else {
		return doAsVector2f(expandScalar);
	}
}

Vector3i ConfigNode::asVector3i(Vector3i defaultValue, bool expandScalar) const
{
	if (getType() == ConfigNodeType::Undefined) {
		return defaultValue;
	} else {
		return doAsVector3i(expandScalar);
	}
}

Vector3f ConfigNode::asVector3f(Vector3f defaultValue, bool expandScalar) const
{
	if (getType() == ConfigNodeType::Undefined) {
		return defaultValue;
	} else {
		return doAsVector3f(expandScalar);
	}
}

Vector4i ConfigNode::asVector4i(Vector4i defaultValue, bool expandScalar) const
{
	if (getType() == ConfigNodeType::Undefined) {
		return defaultValue;
	} else {
		return doAsVector4i(expandScalar);
	}
}

Vector4f ConfigNode::asVector4f(Vector4f defaultValue, bool expandScalar) const
{
	if (getType() == ConfigNodeType::Undefined) {
		return defaultValue;
	} else {
		return doAsVector4f(expandScalar);
	}
}

Rect4i ConfigNode::asRect4i(Rect4i defaultValue) const
{
	if (getType() == ConfigNodeType::Undefined) {
		return defaultValue;
	} else {
		return asRect4i();
	}
}

Rect4f ConfigNode::asRect4f(Rect4f defaultValue) const
{
	if (getType() == ConfigNodeType::Undefined) {
		return defaultValue;
	} else {
		return asRect4f();
	}
}

Range<float> ConfigNode::asFloatRange(Range<float> defaultValue) const
{
	if (getType() == ConfigNodeType::Undefined) {
		return defaultValue;
	} else {
		return asFloatRange();
	}
}

Range<int> ConfigNode::asIntRange(Range<int> defaultValue) const
{
	if (getType() == ConfigNodeType::Undefined) {
		return defaultValue;
	} else {
		return asIntRange();
	}
}

Bytes ConfigNode::asBytes(Bytes defaultValue) const
{
	if (getType() == ConfigNodeType::Undefined) {
		return std::move(defaultValue);
	} else {
		return asBytes();
	}
}

String ConfigNode::asString() const
{
	if (type == ConfigNodeType::String) {
		return *strData;
	} else if (type == ConfigNodeType::RawString) {
		return String(rawStrData);
	} else if (type == ConfigNodeType::Int) {
		return toString(asInt());
	} else if (type == ConfigNodeType::Int64) {
		return toString(asInt64());
	} else if (type == ConfigNodeType::Bool) {
		return asBool() ? "true" : "false";
	} else if (type == ConfigNodeType::EntityId) {
		return toString(asEntityId());
	} else if (type == ConfigNodeType::Float) {
		return toString(asFloat());
	} else if (type == ConfigNodeType::Sequence || type == ConfigNodeType::DeltaSequence) {
		String result = "[";
		bool first = true;
		for (auto& e: asSequence()) {
			if (!first) {
				result += ", ";
			}
			first = false;
			result += e.asString("null");
		}
		result += "]";
		return result;
	} else if (type == ConfigNodeType::Float2) {
		auto v = asVector2f();
		return "(" + toString(v.x) + ", " + toString(v.y) + ")";
	} else if (type == ConfigNodeType::Int2) {
		auto v = asVector2i();
		return "(" + toString(v.x) + ", " + toString(v.y) + ")";
	} else if (type == ConfigNodeType::Map || type == ConfigNodeType::DeltaMap || type == ConfigNodeType::MapRef) {
		String result = "{";
		bool first = true;
		for (auto& [k, v] : asMap()) {
			if (!first) {
				result += ", ";
			}
			first = false;
			result += k + ": " + v.asString("null");
		}
		result += "}";
		return result;
	} else if (type == ConfigNodeType::Reference) {
		return dereference().asString();
	} else if (false && type == ConfigNodeType::Undefined) {
		// Warning: this is a dangerous branch
		// This makes undefined values in YAML load as "null", which is typically not checked against.
		return "null";
	} else if (type == ConfigNodeType::Del) {
		return "<del>";
	} else if (type == ConfigNodeType::Noop) {
		return "<noop>";
	} else if (type == ConfigNodeType::Bytes) {
		return Encode::encodeBase16(asBytes().const_byte_span());
	} else {
		throw Exception("Can't convert " + getNodeDebugId() + " from " + toString(getType()) + " to String.", HalleyExceptions::Resources);
	}
}

String ConfigNode::asStringNoUndefined() const
{
	if (type == ConfigNodeType::Undefined) {
		throw Exception("Can't convert " + getNodeDebugId() + " from " + toString(getType()) + " to String.", HalleyExceptions::Resources);
	} else {
		return asString();
	}
}

std::string_view ConfigNode::asStringView(String* buffer) const
{
	if (type == ConfigNodeType::String) {
		return std::string_view(*strData);
	} else if (type == ConfigNodeType::RawString) {
		return std::string_view(rawStrData);
	} else if (type == ConfigNodeType::Reference) {
		return dereference().asStringView(buffer);
	} else {
		if (buffer) {
			*buffer = asString();
			return *buffer;
		}
		throw Exception("Can't convert " + getNodeDebugId() + " from " + toString(getType()) + " to StringView.", HalleyExceptions::Resources);
	}
}

int ConfigNode::asInt(int defaultValue) const
{
	if (getType() == ConfigNodeType::Undefined) {
		return defaultValue;
	} else {
		return asInt();
	}
}

int64_t ConfigNode::asInt64(int64_t defaultValue) const
{
	if (getType() == ConfigNodeType::Undefined) {
		return defaultValue;
	} else {
		return asInt64();
	}
}

EntityId ConfigNode::asEntityId(EntityId defaultValue) const
{
	if (getType() == ConfigNodeType::Undefined) {
		return defaultValue;
	} else {
		return asEntityId();
	}
}

float ConfigNode::asFloat(float defaultValue) const
{
	if (getType() == ConfigNodeType::Undefined) {
		return defaultValue;
	} else {
		return asFloat();
	}
}

bool ConfigNode::asBool(bool defaultValue) const
{
	if (getType() == ConfigNodeType::Undefined) {
		return defaultValue;
	} else {
		return asBool();
	}
}

String ConfigNode::asString(const std::string_view& defaultValue) const
{
	if (getType() == ConfigNodeType::Undefined) {
		return defaultValue;
	} else {
		return asString();
	}
}

std::string_view ConfigNode::asStringView(const std::string_view& defaultValue, String* buffer) const
{
	if (getType() == ConfigNodeType::Undefined) {
		return defaultValue;
	} else {
		return asStringView(buffer);
	}
}

const ConfigNode::SequenceType& ConfigNode::asSequence() const
{
	if (type == ConfigNodeType::Sequence || type == ConfigNodeType::DeltaSequence) [[likely]] {
		return *sequenceData;
	} else if (type == ConfigNodeType::Reference) {
		return dereference().asSequence();
	} else {
		throw Exception(getNodeDebugId() + " is not a sequence type", HalleyExceptions::Resources);
	}
}

const ConfigNode::MapType& ConfigNode::asMap() const
{
	if (type == ConfigNodeType::Map || type == ConfigNodeType::DeltaMap || type == ConfigNodeType::MapRef) [[likely]] {
		return *mapData;
	} else if (type == ConfigNodeType::Reference) {
		return dereference().asMap();
	} else {
		throw Exception(getNodeDebugId() + " is not a map type", HalleyExceptions::Resources);
	}
}

ConfigNode::SequenceType& ConfigNode::asSequence()
{
	if (type == ConfigNodeType::Sequence || type == ConfigNodeType::DeltaSequence) [[likely]] {
		return *sequenceData;
	} else if (type == ConfigNodeType::Undefined) {
		*this = SequenceType();
		return *sequenceData;
	} else {
		throw Exception(getNodeDebugId() + " is not a sequence type", HalleyExceptions::Resources);
	}
}

ConfigNode::MapType& ConfigNode::asMap()
{
	if (type == ConfigNodeType::Map || type == ConfigNodeType::DeltaMap || type == ConfigNodeType::MapRef) [[likely]] {
		return *mapData;
	} else if (type == ConfigNodeType::Undefined) {
		*this = MapType();
		return *mapData;
	} else {
		throw Exception(getNodeDebugId() + " is not a map type", HalleyExceptions::Resources);
	}
}

size_t ConfigNode::getSequenceSize(size_t defaultValue) const
{
	if (type == ConfigNodeType::Sequence || type == ConfigNodeType::DeltaSequence) [[likely]] {
		return asSequence().size();
	} else if (type == ConfigNodeType::Reference) {
		return dereference().getSequenceSize(defaultValue);
	} else {
		return defaultValue;
	}
}

void ConfigNode::ensureType(ConfigNodeType t)
{
	if (type != t) {
		switch (t) {
		case ConfigNodeType::Int:
			*this = 0;
			break;
		case ConfigNodeType::Int2:
			*this = Vector2i();
			break;
		case ConfigNodeType::Int64:
			*this = int64_t(0);
			break;
		case ConfigNodeType::Bool:
			*this = false;
			break;
		case ConfigNodeType::EntityId:
			*this = EntityId();
			break;
		case ConfigNodeType::Float:
			*this = 0.0f;
			break;
		case ConfigNodeType::Float2:
			*this = Vector2f();
			break;
		case ConfigNodeType::Sequence:
			*this = SequenceType();
			break;
		case ConfigNodeType::Map:
			if (type != ConfigNodeType::DeltaMap) {
				*this = MapType();
			}
			type = ConfigNodeType::Map;
			break;
		case ConfigNodeType::DeltaMap:
			if (type != ConfigNodeType::Map) {
				*this = MapType();
			}
			type = ConfigNodeType::DeltaMap;
			break;
		case ConfigNodeType::Bytes:
			*this = Bytes();
			break;
		case ConfigNodeType::String:
			*this = String();
			break;
		case ConfigNodeType::Undefined:
			reset();
			type = ConfigNodeType::Undefined;
			break;
		default:
			throw Exception("Unable to ensure type: " + toString(t), HalleyExceptions::Utils);
		}
	}
}

bool ConfigNode::hasKey(const PrehashedStringView& key) const
{
	const auto t = getType();
	if (t == ConfigNodeType::Map || t == ConfigNodeType::DeltaMap || t == ConfigNodeType::MapRef) {
		auto& map = asMap();
		auto iter = map.find(key.str, key.hash);
		return iter != map.end() && iter->second.getType() != ConfigNodeType::Undefined;
	} else {
		return false;
	}
}

ConfigNode& ConfigNode::operator[](const PrehashedStringView& key)
{
	return asMap().get_with_hash(key.str, key.hash);
}

ConfigNode& ConfigNode::operator[](size_t idx)
{
	return asSequence().at(idx);
}

void ConfigNode::push_back(ConfigNode node)
{
	asSequence().push_back(std::move(node));
}

const ConfigNode& ConfigNode::operator[](const PrehashedStringView& key) const
{
	if (getType() == ConfigNodeType::Undefined) {
		return getUndefinedConfigNode();
	}

	const auto& map = asMap();
	const auto iter = map.find(key.str, key.hash);
	if (iter != map.end()) {
		return iter->second;
	} else {
		return getUndefinedConfigNode();
	}
}

const ConfigNode& ConfigNode::at(const PrehashedStringView& key) const
{
	const auto& map = asMap();
	const auto iter = map.find(key.str, key.hash);
	if (iter != map.end()) {
		return iter->second;
	} else {
		return getUndefinedConfigNode();
	}	
}

const ConfigNode& ConfigNode::getUndefinedConfigNode() const
{
#if defined(STORE_CONFIG_NODE_PARENTING)
	undefinedConfigNode.setParent(this, -1);
	undefinedConfigNode.parent->file = parent ? parent->file : nullptr;
#endif
	//undefinedConfigNodeName = key;
	return undefinedConfigNode;
}

const ConfigNode& ConfigNode::operator[](size_t idx) const
{
	return asSequence().at(idx);
}

Vector<ConfigNode>::iterator ConfigNode::begin()
{
	return asSequence().begin();
}

Vector<ConfigNode>::iterator ConfigNode::end()
{
	return asSequence().end();
}

Vector<ConfigNode>::const_iterator ConfigNode::begin() const
{
	return asSequence().begin();
}

Vector<ConfigNode>::const_iterator ConfigNode::end() const
{
	return asSequence().end();
}

void ConfigNode::reset()
{
	if (type == ConfigNodeType::Map || type == ConfigNodeType::DeltaMap) {
		delete mapData;
	} else if (type == ConfigNodeType::Sequence || type == ConfigNodeType::DeltaSequence) {
		delete sequenceData;
	} else if (type == ConfigNodeType::Bytes) {
		delete bytesData;
	} else if (type == ConfigNodeType::String) {
		delete strData;
	}
	rawPtrData = nullptr;
	type = ConfigNodeType::Undefined;
}

std::pair<int, int> ConfigNode::getOriginalPosition() const
{
#if defined(STORE_CONFIG_NODE_PARENTING)
	if (parent) {
		return { parent->line, parent->column };
	}
#endif
	return { 0, 0 };
}

void ConfigNode::setOriginalPosition(int l, int c)
{
#if defined(STORE_CONFIG_NODE_PARENTING)
	if (!parent) {
		parent = std::make_unique<ParentingInfo>();
	}
	parent->line = l;
	parent->column = c;
#endif
}

void ConfigNode::setParent(const ConfigNode* p, int idx)
{
#if defined(STORE_CONFIG_NODE_PARENTING)
	if (!parent) {
		parent = std::make_unique<ParentingInfo>();
	}
	parent->node = p;
	parent->idx = idx;
#endif
}

void ConfigNode::propagateParentingInformation(const ConfigFile* file)
{
#if defined(STORE_CONFIG_NODE_PARENTING)
	if (!parent) {
		parent = std::make_unique<ParentingInfo>();
	}
	parent->file = file;
	if (type == ConfigNodeType::Sequence) {
		int i = 0;
		for (auto& e: asSequence()) {
			e.setParent(this, i++);
			e.propagateParentingInformation(file);
		}
	} else if (type == ConfigNodeType::Map) {
		int i = 0;
		for (auto& e: asMap()) {
			e.second.setParent(this, i++);
			e.second.propagateParentingInformation(file);
		}
	}
#endif
}

String ConfigNode::getNodeDebugId() const
{
	String value;
	switch (type) {
		case ConfigNodeType::String:
		case ConfigNodeType::RawString:
			value = "\"" + asString() + "\"";
			break;
		case ConfigNodeType::Sequence:
			value = "Sequence[" + toString(asSequence().size()) + "]";
			break;
		case ConfigNodeType::Map:
			value = "Map";
			break;
		case ConfigNodeType::Int:
			value = toString(asInt());
			break;
		case ConfigNodeType::Bool:
			value = asBool() ? "true" : "false";
			break;
		case ConfigNodeType::Float:
			value = toString(asFloat());
			break;
		case ConfigNodeType::Int2:
			{
				auto v = asVector2i();
				value = "Vector2i(" + toString(v.x) + ", " + toString(v.y) + ")";
			}
			break;
		case ConfigNodeType::Float2:
			{
				auto v = asVector2f();
				value = "Vector2f(" + toString(v.x) + ", " + toString(v.y) + ")";
			}
			break;
		case ConfigNodeType::Bytes:
			value = "Bytes (" + String::prettySize(asBytes().size()) + ")";
			break;
		case ConfigNodeType::Undefined:
			value = "null";
			break;
		case ConfigNodeType::Reference:
			value = dereference().getNodeDebugId();
			break;
		default:
			value = toString(type);
	}

#if defined(STORE_CONFIG_NODE_PARENTING)
	if (parent) {
		String assetId = "unknown";
		if (parent->file) {
			assetId = parent->file->getAssetId();
		}
		return "Node \"" + backTrackFullNodeName() + "\" (" + value + ") at \"" + assetId + "(" + toString(parent->line + 1) + ":" + toString(parent->column + 1) + ")\"";
	}
#endif
	
	return "Node (" + value + ")";
}

String ConfigNode::backTrackFullNodeName() const
{
#if defined(STORE_CONFIG_NODE_PARENTING)
	if (parent && parent->node) {
		if (parent->node->type == ConfigNodeType::Sequence) {
			return parent->node->backTrackFullNodeName() + "[" + toString(parent->idx) + "]";
		} else if (parent->node->type == ConfigNodeType::Map) {
			auto& parentMap = parent->node->asMap();
			int i = 0;
			String name = "?";
			if (parent->idx == -1) {
				name = ConfigNode::undefinedConfigNodeName;
			} else {
				for (auto& e: parentMap) {
					if (i++ == parent->idx) {
						name = e.first;
						break;
					}
				}
			}
			return parent->node->backTrackFullNodeName() + "." + name;
		} else {
			return "?";
		}
	} else {
		return "~";
	}
#else
	return "";
#endif
}

int ConfigNode::convertTo(Tag<int> tag) const
{
	return asInt(0);
}

int64_t ConfigNode::convertTo(Tag<int64_t> tag) const
{
	return asInt64(0);
}

EntityId ConfigNode::convertTo(Tag<EntityId> tag) const
{
	return asEntityId({});
}

float ConfigNode::convertTo(Tag<float> tag) const
{
	return asFloat(0);
}

bool ConfigNode::convertTo(Tag<bool> tag) const
{
	return asBool(false);
}

uint8_t ConfigNode::convertTo(Tag<uint8_t> tag) const
{
	return asInt(0);
}

uint16_t ConfigNode::convertTo(Tag<uint16_t> tag) const
{
	return asInt(0);
}

uint32_t ConfigNode::convertTo(Tag<uint32_t> tag) const
{
	return asInt(0);
}

uint64_t ConfigNode::convertTo(Tag<uint64_t> tag) const
{
	return asInt64(0);
}

Vector2i ConfigNode::convertTo(Tag<Vector2i> tag) const
{
	return asVector2i({});
}

Vector2f ConfigNode::convertTo(Tag<Vector2f> tag) const
{
	return asVector2f({});
}

Vector3i ConfigNode::convertTo(Tag<Vector3i> tag) const
{
	return asVector3i({});
}

Vector3f ConfigNode::convertTo(Tag<Vector3f> tag) const
{
	return asVector3f({});
}

Vector4i ConfigNode::convertTo(Tag<Vector4i> tag) const
{
	return asVector4i({});
}

Vector4f ConfigNode::convertTo(Tag<Vector4f> tag) const
{
	return asVector4f({});
}

Rect4i ConfigNode::convertTo(Tag<Rect4i> tag) const
{
	return asRect4i({});
}

Rect4f ConfigNode::convertTo(Tag<Rect4f> tag) const
{
	return asRect4f({});
}

Range<int> ConfigNode::convertTo(Tag<Range<int>> tag) const
{
	return asIntRange({});
}

Range<float> ConfigNode::convertTo(Tag<Range<float>> tag) const
{
	return asFloatRange({});
}

String ConfigNode::convertTo(Tag<String> tag) const
{
	return asString({});
}

const Bytes& ConfigNode::convertTo(Tag<Bytes> tag) const
{
	return asBytes();
}

bool ConfigNode::isNullOrEmpty() const
{
	switch (type) {
	case ConfigNodeType::Undefined:
		return true;
	case ConfigNodeType::Map:
	case ConfigNodeType::DeltaMap:
	case ConfigNodeType::MapRef:
		return asMap().empty();
	case ConfigNodeType::Sequence:
	case ConfigNodeType::DeltaSequence:
		return asSequence().empty();
	case ConfigNodeType::Reference:
		return dereference().isNullOrEmpty();
	default:
		return false;
	}
}

bool ConfigNode::BreadCrumb::hasKeyAt(std::string_view key, int depth) const
{
	if (depth == 0) {
		return this->key == key;
	} else if (prev) {
		return prev->hasKeyAt(key, depth - 1);
	} else {
		return false;
	}
}

bool ConfigNode::BreadCrumb::hasIndexAt(int idx, int depth) const
{
	if (depth == 0) {
		return this->idx == idx;
	} else if (prev) {
		return prev->hasIndexAt(idx, depth - 1);
	} else {
		return false;
	}	
}

ConfigNode ConfigNode::createDelta(const ConfigNode& from, const ConfigNode& to, const IDeltaCodeHints* hints)
{
	if (from.getType() == ConfigNodeType::Map && to.getType() == ConfigNodeType::DeltaMap) {
		// Deltas need a special algorithm
		if (hints) {
			// Old path, slow but supports hints
			ConfigNode to2 = ConfigNode(from);
			to2.applyMapDelta(to);
			return doCreateDelta(from, std::move(to2), BreadCrumb(), hints);
		} else {
			// This path is faster, but doesn't support hints
			return createDeltaFromMapDelta(from, to);
		}
	}

	return doCreateDelta(from, to, BreadCrumb(), hints);
}

ConfigNode ConfigNode::createDelta(const ConfigNode& from, ConfigNode&& to, const IDeltaCodeHints* hints)
{
	if (from.getType() == ConfigNodeType::Map && to.getType() == ConfigNodeType::DeltaMap) {
		// Deltas need a special algorithm
		if (hints) {
			// Old path, slow but supports hints
			ConfigNode to2 = ConfigNode(from);
			to2.applyMapDelta(to);
			return doCreateDelta(from, std::move(to2), BreadCrumb(), hints);
		} else {
			// This path is faster, but doesn't support hints
			return createDeltaFromMapDelta(from, std::move(to));
		}
	}

	return doCreateDelta(from, std::move(to), BreadCrumb(), hints);
}

ConfigNode ConfigNode::applyDelta(const ConfigNode& from, const ConfigNode& delta)
{
	auto result = ConfigNode(from);
	result.applyDelta(delta);
	return result;
}

template <typename To>
ConfigNode ConfigNode::doCreateDelta(const ConfigNode& from, To&& to, const BreadCrumb& breadCrumb, const IDeltaCodeHints* hints)
{
	// This allows things (e.g. ConfigNodeSerializer) to return Noop for fields that should skip the delta, for example when a field is not relevant to save data
	if (to.getType() == ConfigNodeType::Noop) {
		return ConfigNode(NoopType());
	}
	
	if (from.getType() == to.getType()) {
		if (hints && hints->shouldBypass(breadCrumb)) {
			return ConfigNode(NoopType());
		}

		if (from.getType() == ConfigNodeType::Map || from.getType() == ConfigNodeType::DeltaMap) {
			auto delta = createMapDelta(from, forwardLike<To>(to), breadCrumb, hints);
			delta.auxData = breadCrumb.idx.value_or(0);
			return delta;
		}

		if (from.getType() == ConfigNodeType::Sequence) {
			auto delta = createSequenceDelta(from, forwardLike<To>(to), breadCrumb, hints);
			delta.auxData = breadCrumb.idx.value_or(0);
			return delta;
		}
	}

	// Can compare equals even if the types are different (e.g. float 12.0 and int 12)
	if (from == to) {
		// No change
		return ConfigNode(NoopType());
	}

	// If one is undefined, consider no change if the other is a sequence/map that is empty
	if ((from.getType() == ConfigNodeType::Undefined && to.isNullOrEmpty()) || (to.getType() == ConfigNodeType::Undefined && from.isNullOrEmpty())) {
		if (hints && hints->areNullAndEmptyEquivalent(breadCrumb)) {
			return ConfigNode(NoopType());
		}
	}

	// No delta coding available, return the outcome
	return ConfigNode(forwardLike<To>(to));
}

template <typename To>
ConfigNode ConfigNode::createMapDelta(const ConfigNode& from, To&& to, const BreadCrumb& breadCrumb, const IDeltaCodeHints* hints)
{
	const auto& fromMap = from.asMap();
	auto& toMap = to.asMap();

	// Trivial delta
	const auto isNoop = [](const auto& e) { return e.second.getType() == ConfigNodeType::Noop; };
	if (fromMap.empty() && !toMap.empty() && std::none_of(toMap.begin(), toMap.end(), isNoop)) {
		auto result = ConfigNode(forwardLike<To>(to));
		result.type = ConfigNodeType::DeltaMap;
		return result;
	}
	
	// Lazy initialise
	ConfigNode _result;
	bool resultAllocated = false;
	auto getResult = [&] () -> ConfigNode&
	{
		if (!resultAllocated) {
			resultAllocated = true;
			_result = ConfigNode(MapType());
			_result.type = ConfigNodeType::DeltaMap;
		}
		return _result;
	};
			
	// Store the new keys if there's a change
	size_t matchingKeys = 0;
	for (auto& e: toMap) {
		const auto& k = e.first;
		auto& v = e.second;

		if (v.getType() != ConfigNodeType::Noop) {
			const auto origIter = fromMap.find(k);

			if (origIter != fromMap.end()) {
				// Was present before, delta compress and store if it's different
				auto delta = doCreateDelta(origIter->second, forwardLike<To>(v), BreadCrumb(breadCrumb, k), hints);
				if (delta.getType() != ConfigNodeType::Noop) {
					getResult()[k] = std::move(delta);
				}
				++matchingKeys;
			} else {
				// Is new, store all of it
				getResult()[k] = ConfigNode(forwardLike<To>(v));
			}			
		}
	}

	// Remove old keys if they're deleted
	if (matchingKeys != fromMap.size()) {
		if (!hints || hints->canDeleteAnyKey()) {
			for (const auto& [k, v]: fromMap) {
				const auto newIter = toMap.find(k);
				if (newIter == toMap.end()) {
					// Key deleted
					if (!hints || hints->canDeleteKey(k, breadCrumb)) {
						getResult()[k] = ConfigNode(DelType());
					}
				}
			}
		}
	}

	// If it doesn't change the original map, just return noop
	if (!resultAllocated) {
		return ConfigNode(NoopType());
	}

	// TODO: if it replaces ALL of the original map, just return the new map?
	
	return _result;
}

template <typename To>
ConfigNode ConfigNode::createDeltaFromMapDelta(const ConfigNode& from, To&& delta)
{
	const auto& fromMap = from.asMap();

	ConfigNode result;
	bool resultAllocated = false;
	auto getResult = [&] () -> ConfigNode&
	{
		if (!resultAllocated) {
			resultAllocated = true;
			result = ConfigNode(MapType());
			result.type = ConfigNodeType::DeltaMap;
		}
		return result;
	};

	for (auto& e: delta.asMap()) {
		const auto& k = e.first;
		auto& v = e.second;

		const auto deltaType = v.getType();
		if (deltaType == ConfigNodeType::Noop) {
			continue;
		}

		const auto iter = fromMap.find(k);
		if (deltaType == ConfigNodeType::Del) {
			if (iter != fromMap.end()) {
				getResult()[k] = ConfigNode(DelType());
			}
		} else if (iter == fromMap.end()) {
			getResult()[k] = ConfigNode(forwardLike<To>(v));
		} else {
			const auto& fromValue = iter->second;
			const auto fromType = fromValue.getType();

			ConfigNode fieldDelta;
			if ((fromType == ConfigNodeType::Map || fromType == ConfigNodeType::DeltaMap) && deltaType == ConfigNodeType::DeltaMap) {
				fieldDelta = createDeltaFromMapDelta(fromValue, forwardLike<To>(v));
			} else if (fromType == ConfigNodeType::Sequence && deltaType == ConfigNodeType::DeltaSequence) {
				fieldDelta = doCreateDelta(fromValue, applyDelta(fromValue, v), BreadCrumb(), nullptr);
			} else if (deltaType == ConfigNodeType::Idx) {
				throw Exception("Invalid ConfigNode delta type at this position", HalleyExceptions::Utils);
			} else {
				fieldDelta = doCreateDelta(fromValue, forwardLike<To>(v), BreadCrumb(), nullptr);
			}

			if (fieldDelta.getType() != ConfigNodeType::Noop) {
				getResult()[k] = std::move(fieldDelta);
			}
		}
	}

	return resultAllocated ? std::move(result) : ConfigNode(NoopType());
}

template <typename To>
ConfigNode ConfigNode::createSequenceDelta(const ConfigNode& from, To&& to, const BreadCrumb& breadCrumb, const IDeltaCodeHints* hints)
{
	auto tryExtend = [] (Vector<ConfigNode>& seq, int idx) -> bool
	{
		if (seq.empty() || seq.back().getType() != ConfigNodeType::Idx) {
			return false;
		}
		const auto prev = seq.back().asVector2i();
		if (prev.x + prev.y == idx) {
			seq.back() = IdxType(prev.x, idx - prev.x + 1);
			return true;
		}
		return false;
	};
	
	auto result = ConfigNode(SequenceType());
	result.type = ConfigNodeType::DeltaSequence;
	
	const auto& fromSeq = from.asSequence();
	const auto& toSeq = to.asSequence();

	if (fromSeq == toSeq) {
		return ConfigNode(NoopType());
	}
	if (!hints) {
		return ConfigNode(forwardLike<To>(to));
	}

    auto& resultSeq = result.asSequence();

	bool hasNewData = false;
	size_t refCount = 0;

	for (size_t curIdx = 0; curIdx != toSeq.size(); ++curIdx) {
		const auto& curVal = toSeq[curIdx];
		
		// Ask the hints for the best element to compare with
		std::optional<size_t> matchIdx;
		matchIdx = hints->getSequenceMatch(fromSeq, curVal, curIdx, breadCrumb);

		if (matchIdx) {
			// Found a match, delta code to that
			auto delta = result.doCreateDelta(fromSeq.at(matchIdx.value()), curVal, BreadCrumb(breadCrumb, static_cast<int>(curIdx)), hints);
			if (delta.getType() == ConfigNodeType::Noop) {
				// Nothing to encode, store a reference
				const int startIdx = static_cast<int>(matchIdx.value());
				++refCount;

				// Check if the last value can simply be extended
				if (!tryExtend(resultSeq, startIdx)) {
					resultSeq.emplace_back(ConfigNode(IdxType(startIdx, 1)));
				}
			} else {
				// Store delta
				if (delta.getType() == ConfigNodeType::DeltaMap || delta.getType() == ConfigNodeType::DeltaSequence) {
					delta.auxData = static_cast<int>(matchIdx.value());
				}
				resultSeq.emplace_back(std::move(delta));
				hasNewData = true;
			}
		} else {
			// Just store original
			resultSeq.push_back(curVal);
			hasNewData = true;
		}
	}

	// Check if it's just a permutation of the old data
	if (!hasNewData && refCount == fromSeq.size()) {
		if (!hints->doesSequenceOrderMatter(breadCrumb)) {
			Vector<char> matches(fromSeq.size(), 0);
			for (const auto& e: resultSeq) {
				const auto range = e.asVector2i();
				for (int i = range.x; i < range.x + range.y; ++i) {
					++matches[i];
				}
			}
			bool redundant = true;
			for (auto& e: matches) {
				if (e != 1) {
					redundant = false;
					break;
				}
			}
			if (redundant) {
				return ConfigNode(NoopType());
			}
		}
	}

	if (resultSeq.size() == 1 && resultSeq.back().getType() == ConfigNodeType::Idx) {
		const auto idxData = resultSeq.back().asVector2i();
		if (idxData.x == 0 && idxData.y == static_cast<int>(fromSeq.size())) {
			return ConfigNode(NoopType());
		}
	}

	return result;
}

void ConfigNode::applyDelta(const ConfigNode& delta)
{
	if (delta.getType() == ConfigNodeType::Noop) {
		// Nothing to do
		return;
	}
	
	if ((getType() == ConfigNodeType::Map || getType() == ConfigNodeType::DeltaMap) && delta.getType() == ConfigNodeType::DeltaMap) {
		applyMapDelta(delta);
	} else if (getType() == ConfigNodeType::Sequence && delta.getType() == ConfigNodeType::DeltaSequence) {
		applySequenceDelta(delta);
	} else if (delta.getType() == ConfigNodeType::Idx || delta.getType() == ConfigNodeType::Del) {
		throw Exception("Invalid ConfigNode delta type at this position", HalleyExceptions::Utils);
	} else {
		*this = ConfigNode(delta);
	}
}

void ConfigNode::decayDeltaArtifacts()
{
	switch (type) {
	case ConfigNodeType::Map:
	case ConfigNodeType::DeltaMap:
		for (auto& [k, v]: asMap()) {
			v.decayDeltaArtifacts();
		}
		type = ConfigNodeType::Map;
		break;
	case ConfigNodeType::Sequence:
	case ConfigNodeType::DeltaSequence:
		for (auto& v: asSequence()) {
			v.decayDeltaArtifacts();
		}
		type = ConfigNodeType::Sequence;
		break;
	case ConfigNodeType::Idx:
	case ConfigNodeType::Noop:
	case ConfigNodeType::Del:
		reset();
		break;
	default:
		break;
	}
}

namespace {
	std::optional<ConfigNodeType> doGetPromotedType(ConfigNodeType a, ConfigNodeType b, bool promoteUndefined, MathOp op)
	{
		using T = ConfigNodeType;

		if (ConfigNode::isScalarType(a, promoteUndefined) && ConfigNode::isScalarType(b, promoteUndefined)) {
			// Promote scalars
			return (a == T::Float || b == T::Float) 
				? T::Float
				: ((a == T::Int64 || b == T::Int64)
					? T::Int64 
					: T::Int);
		}
		
		if (a == T::String || b == T::String) {
			// Promote strings
			return T::String;
		}
		
		// Vec2
		const bool aIsVec2 = ConfigNode::isVector2Type(a, promoteUndefined);
		const bool bIsVec2 = ConfigNode::isVector2Type(b, promoteUndefined);

		if (aIsVec2 && bIsVec2) {
			// Two vec2s
			return (a == T::Float2 || b == T::Float2)
				? T::Float2
				: T::Int2;
		} else if ((aIsVec2 || bIsVec2) && (a == T::Sequence || b == T::Sequence)) {
			// Convertible to vec2
			return T::Float2;
		} else if (aIsVec2 && (b == T::Int || b == T::Float) && (op == MathOp::Multiply || op == MathOp::Divide)) {
			// One vec2 and one scalar
			return a;
		} else if (bIsVec2 && (a == T::Int || a == T::Float) && (op == MathOp::Multiply || op == MathOp::Divide)) {
			// One vec2 and one scalar
			return b;
		}

		return std::nullopt;
	}
}

ConfigNodeType ConfigNode::getPromotedType(gsl::span<const ConfigNodeType> types, bool promoteUndefined, MathOp op)
{
	ConfigNodeType result = ConfigNodeType::Undefined;
	
	if (!types.empty()) {
		result = types[0];
		for (size_t i = 1; i < types.size(); ++i) {
			const auto a = result;
			const auto b = types[i];

			if (a != b) {
				if (auto r = doGetPromotedType(a, b, promoteUndefined, op)) {
					result = *r;
				} else {
					return ConfigNodeType::Undefined;
				}
			}
		}
	}

	return result;
}

bool ConfigNode::isScalarType(ConfigNodeType type, bool acceptUndefined)
{
	return type == ConfigNodeType::Int || type == ConfigNodeType::Float || type == ConfigNodeType::Int64 || type == ConfigNodeType::Bool || (acceptUndefined && type == ConfigNodeType::Undefined);
}

bool ConfigNode::isVector2Type(ConfigNodeType type, bool acceptUndefined)
{
	return type == ConfigNodeType::Int2 || type == ConfigNodeType::Float2 || (acceptUndefined && type == ConfigNodeType::Undefined);
}

void ConfigNode::feedToHash(Hash::Hasher& hasher, const EntitySerializationContext* context) const
{
	if (type == ConfigNodeType::Reference) {
		dereference().feedToHash(hasher, context);
		return;
	}

	hasher.feed(type);
	switch (type) {
	case ConfigNodeType::Int:
	case ConfigNodeType::Bool:
		hasher.feed(intData);
		break;
	case ConfigNodeType::Int2:
		hasher.feed(vec2iData);
		break;
	case ConfigNodeType::Int64:
		hasher.feed(int64Data);
		break;
	case ConfigNodeType::EntityId:
		if (context && context->entityContext) {
			hasher.feedBytes(context->entityContext->getUUIDFromEntityId(asEntityId()).getBytes());
		} else {
			hasher.feed(int64Data);
		}
		break;
	case ConfigNodeType::Float:
		hasher.feed(floatData);
		break;
	case ConfigNodeType::Float2:
		hasher.feed(vec2fData);
		break;
	case ConfigNodeType::Sequence:
	case ConfigNodeType::DeltaSequence:
		hasher.feed(asSequence().size());
		for (const auto& e: asSequence()) {
			e.feedToHash(hasher, context);
		}
		break;
	case ConfigNodeType::Map:
	case ConfigNodeType::DeltaMap:
	case ConfigNodeType::MapRef:
		for (const auto& [k, v]: asMap()) {
			if (v.getType() != ConfigNodeType::Undefined) {
				hasher.feed(k);
				v.feedToHash(hasher, context);
			}
		}
		break;
	case ConfigNodeType::Bytes:
		hasher.feedBytes(bytesData->byte_span());
		break;
	case ConfigNodeType::String:
		hasher.feed(*strData);
		break;
	case ConfigNodeType::RawString:
		hasher.feed(std::string_view(rawStrData));
		break;
	case ConfigNodeType::Idx:
		hasher.feed(vec2iData);
		break;
	case ConfigNodeType::Undefined:
	case ConfigNodeType::Noop:
	case ConfigNodeType::Del:
		break;
	default:
		throw Exception("Unable to type " + toString(type) + " to hash in ConfigNode", HalleyExceptions::Utils);
	}
}

const ConfigNode& ConfigNode::getUndefined()
{
	return undefinedConfigNode;
}

void ConfigNode::applyMapDelta(const ConfigNode& delta)
{
	auto& myMap = asMap();
	const auto& deltaMap = delta.asMap();

	for (const auto& [k, v]: deltaMap) {
		if (v.getType() == ConfigNodeType::Del) {
			// Erase existing
			myMap.erase(k);
		} else {
			const auto iter = myMap.find(k);
			if (iter != myMap.end()) {
				// Update existing
				iter->second.applyDelta(v);
			} else if (v.getType() != ConfigNodeType::Noop) {
				// Insert new
				myMap[k] = ConfigNode(v);
			}
		}
	}
}

void ConfigNode::applySequenceDelta(const ConfigNode& delta)
{
	const auto& mySeq = asSequence();
	const auto& deltaSeq = delta.asSequence();
	SequenceType result;

	for (const auto& v: deltaSeq) {
		if (v.getType() == ConfigNodeType::Idx) {
			// Simple index copying
			const auto indices = v.asVector2i();
			for (int i = indices.x; i < indices.x + indices.y; ++i) {
				result.emplace_back(mySeq.at(i));
			}
		} else if (v.getType() == ConfigNodeType::DeltaMap || v.getType() == ConfigNodeType::DeltaSequence) {
			// Apply delta
			auto value = ConfigNode(mySeq.at(v.auxData));
			value.applyDelta(v);
			result.emplace_back(std::move(value));
		} else {
			// New value
			HalleyAssertDev(v.getType() != ConfigNodeType::Noop);
			result.emplace_back(v);
		}
	}

	*this = std::move(result);
}

size_t ConfigNode::getSizeBytes() const
{
	size_t result = sizeof(ConfigNode);

	switch (type) {
	case ConfigNodeType::Bytes:
		result += sizeof(*bytesData) + bytesData->size_bytes();
		break;
	case ConfigNodeType::Map:
	case ConfigNodeType::DeltaMap:
		result += sizeof(MapType);
		for (auto& e: *mapData) {
			result += e.first.getSizeBytes();
			result += e.second.getSizeBytes();
		}
		break;
	case ConfigNodeType::DeltaSequence:
	case ConfigNodeType::Sequence:
		result += sizeof(*sequenceData) + sequenceData->size_bytes();
		for (auto& e: *sequenceData) {
			result += e.getSizeBytes() - sizeof(ConfigNode); // Double counting with size_bytes above
		}
		break;
	case ConfigNodeType::String:
		result += sizeof(String);
		result += strData->getSizeBytes();
		break;
	case ConfigNodeType::Reference:
		result += dereference().getSizeBytes();
		break;
	default:
		break;
	}

	return result;
}

ConfigNode ConfigNode::makeReference() const
{
	return ConfigNode(*this, ReferenceTag{});
}

ConfigNode ConfigNode::makeMapReference() const
{
	ConfigNode result;

	if (type == ConfigNodeType::Map) {
		result.type = ConfigNodeType::MapRef;
		result.mapData = mapData;
		result.auxData = auxData;
	} else {
		throw Exception("Invalid ConfigNode type(s)", HalleyExceptions::Utils);
	}

	return result;
}

ConfigNode ConfigNode::clone() const
{
	if (type == ConfigNodeType::Reference) {
		return dereference().clone();
	}
	return ConfigNode(*this);
}
