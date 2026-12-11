#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>

namespace Nui
{
    namespace Detail
    {
        inline constexpr std::string_view base64Alphabet =
            "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        inline constexpr std::uint8_t notInBase64Alphabet = 0xFF;

        inline constexpr std::array<std::uint8_t, 256> base64DecodeTable = []() {
            std::array<std::uint8_t, 256> table{};
            for (auto& entry : table)
                entry = notInBase64Alphabet;
            for (std::size_t index = 0; index < base64Alphabet.size(); ++index)
                table[static_cast<unsigned char>(base64Alphabet[index])] = static_cast<std::uint8_t>(index);
            return table;
        }();

        inline std::uint32_t base64Sextet(char character)
        {
            return base64DecodeTable[static_cast<unsigned char>(character)];
        }
    }

    /**
     * @brief Encodes bytes as standard base64 (RFC 4648 section 4) with padding.
     */
    inline std::string base64Encode(std::string_view input)
    {
        using Detail::base64Alphabet;

        std::string result((input.size() + 2) / 3 * 4, '=');
        const auto* bytes = reinterpret_cast<unsigned char const*>(input.data());
        char* output = result.data();
        for (std::size_t group = 0; group < input.size() / 3; ++group, bytes += 3, output += 4)
        {
            const auto value = (std::uint32_t{bytes[0]} << 16) | (std::uint32_t{bytes[1]} << 8) | bytes[2];
            output[0] = base64Alphabet[value >> 18];
            output[1] = base64Alphabet[(value >> 12) & 0x3F];
            output[2] = base64Alphabet[(value >> 6) & 0x3F];
            output[3] = base64Alphabet[value & 0x3F];
        }

        const auto rest = input.size() % 3;
        if (rest == 0)
            return result;
        const auto second = rest == 2 ? std::uint32_t{bytes[1]} : 0u;
        const auto value = (std::uint32_t{bytes[0]} << 16) | (second << 8);
        output[0] = base64Alphabet[value >> 18];
        output[1] = base64Alphabet[(value >> 12) & 0x3F];
        if (rest == 2)
            output[2] = base64Alphabet[(value >> 6) & 0x3F];
        return result;
    }

    /**
     * @brief Decodes standard base64. The padding may be left out, bits after the last byte are ignored.
     *
     * @throws std::invalid_argument for a character outside the standard alphabet (whitespace included), padding
     *         anywhere but at the end, or a length that no encoder writes.
     */
    inline std::string base64Decode(std::string_view input)
    {
        using Detail::base64Sextet;

        if (input.size() % 4 == 0 && input.ends_with("=="))
            input.remove_suffix(2);
        else if (input.size() % 4 == 0 && input.ends_with('='))
            input.remove_suffix(1);
        const auto rest = input.size() % 4;
        if (rest == 1)
            throw std::invalid_argument("base64Decode: invalid length");

        std::string result(input.size() / 4 * 3 + (rest == 0 ? 0 : rest - 1), '\0');
        const char* text = input.data();
        char* output = result.data();
        std::uint32_t seen = 0;
        for (std::size_t group = 0; group < input.size() / 4; ++group, text += 4, output += 3)
        {
            const auto first = base64Sextet(text[0]);
            const auto second = base64Sextet(text[1]);
            const auto third = base64Sextet(text[2]);
            const auto fourth = base64Sextet(text[3]);
            seen |= first | second | third | fourth;
            const auto value = (first << 18) | (second << 12) | (third << 6) | fourth;
            output[0] = static_cast<char>(value >> 16);
            output[1] = static_cast<char>(value >> 8);
            output[2] = static_cast<char>(value);
        }

        if (rest != 0)
        {
            const auto first = base64Sextet(text[0]);
            const auto second = base64Sextet(text[1]);
            const auto third = rest == 3 ? base64Sextet(text[2]) : 0u;
            seen |= first | second | third;
            const auto value = (first << 18) | (second << 12) | (third << 6);
            output[0] = static_cast<char>(value >> 16);
            if (rest == 3)
                output[1] = static_cast<char>(value >> 8);
        }

        if ((seen & ~0x3Fu) != 0)
            throw std::invalid_argument("base64Decode: character outside the base64 alphabet");
        return result;
    }
}
