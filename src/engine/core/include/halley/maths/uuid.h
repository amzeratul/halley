#pragma once

#include "halley/text/halleystring.h"
#include "halley/utils/utils.h"
#include <gsl/gsl>
#include <array>
#include <optional>

#include "halley/data_structures/hash_map.h"
#include "halley/bytes/config_node_serializer_base.h"

namespace Halley {
	class ConfigNode;
	class Deserializer;
	class Serializer;

	class UUIDv4 {
    public:

		constexpr UUIDv4()
		{
			qwords[0] = 0;
			qwords[1] = 0;
		}

		UUIDv4(std::array<Byte, 16> b)
		{
			memcpy(qwords.data(), b.data(), 16);
		}

		UUIDv4(gsl::span<const std::byte> b)
		{
			if (b.size_bytes() < 16) [[unlikely]] {
				qwords[0] = 0;
				qwords[1] = 0;
				memcpy(qwords.data(), b.data(), std::min(b.size_bytes(), size_t(16)));
			} else {
				memcpy(qwords.data(), b.data(), 16);
			}
		}

		UUIDv4(const Bytes& b)
		{
			if (b.size() < 16) [[unlikely]] {
				qwords[0] = 0;
				qwords[1] = 0;
				memcpy(qwords.data(), b.data(), std::min(b.size(), size_t(16)));
			} else {
				memcpy(qwords.data(), b.data(), 16);
			}
		}

        explicit UUIDv4(std::string_view str);
        explicit UUIDv4(const ConfigNode& node);

        [[nodiscard]] static bool isUUID(std::string_view str);
        [[nodiscard]] static std::optional<UUIDv4> tryParse(std::string_view str);

		[[nodiscard]] constexpr bool operator==(const UUIDv4& other) const
		{
			return qwords == other.qwords;
		}

		[[nodiscard]] constexpr bool operator!=(const UUIDv4& other) const
		{
			return qwords != other.qwords;
		}

		[[nodiscard]] constexpr bool operator<(const UUIDv4& other) const
		{
			return qwords < other.qwords;
		}

		[[nodiscard]] UUIDv4 operator^(const UUIDv4& other) const
		{
			return xorUUIDs(*this, other);
		}

		String toString() const;
        ConfigNode toConfigNode() const;

        [[nodiscard]] static UUIDv4 generate();

		[[nodiscard]] static UUIDv4 xorUUIDs(const UUIDv4& one, const UUIDv4& two)
		{
			UUIDv4 result;
			for (size_t i = 0; i < result.qwords.size(); i++) {
				result.qwords[i] = one.qwords[i] ^ two.qwords[i];
			}
			result.setVersionBits();
			return result;
		}

		[[nodiscard]] constexpr bool isValid() const
		{
			for (size_t i = 0; i < qwords.size(); ++i) {
				if (qwords[i] != 0) {
					return true;
				}
			}
			return false;
		}

        gsl::span<const std::byte> getBytes() const { return gsl::as_bytes(gsl::span<const uint64_t>(qwords)); }
		gsl::span<std::byte> getWriteableBytes() { return gsl::as_writable_bytes(gsl::span<uint64_t>(qwords)); }
        constexpr const std::array<uint64_t, 2>& getQwords() const { return qwords; }

    	void serialize(Serializer& s) const;
		void deserialize(Deserializer& s);

    private:
        std::array<uint64_t, 2> qwords;

		void setVersionBits()
		{
			auto* bs = reinterpret_cast<unsigned char*>(qwords.data());

			bs[6] = (bs[6] & 0b00001111) | (4 << 4); // Version 4
			bs[8] = (bs[8] & 0b00111111) | (0b10 << 6); // Variant 1
		}
	};

    template <>
    class ConfigNodeSerializer<UUIDv4> {
    public:
        ConfigNode serialize(UUIDv4 id, const EntitySerializationContext& context);
        UUIDv4 deserialize(const EntitySerializationContext& context, const ConfigNode& node);
    };
}

template<>
struct std::hash<Halley::UUIDv4>
{
    constexpr std::size_t operator() (const Halley::UUIDv4& uuid) const noexcept
    {
		const auto& vs = uuid.getQwords();
		return vs[0] ^ vs[1];
    }
};

namespace natvis {
    struct x4lo {
    	uint8_t v: 4;
    	uint8_t _: 4;
    };
    struct x4hi {
	    uint8_t _ : 4;
    	uint8_t v : 4;
    };
    struct x8 {
	    uint8_t _;
    };
	struct x16 {
	    uint16_t _;
    };
    struct x32 {
	    uint32_t _;
    };
	struct x48 {
	    uint32_t b0;
		uint16_t b1;
    };
}
