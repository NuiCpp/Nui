#pragma once

#include <gtest/gtest.h>

#include <nui/base64/base64.hpp>

#include <cstddef>
#include <cstdint>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace Nui::Tests
{
    namespace
    {
        // Encodes bit by bit, independent of the table-driven implementation.
        std::string referenceBase64(std::string_view bytes)
        {
            constexpr std::string_view letters = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
            std::string result;
            std::uint32_t buffer = 0;
            std::size_t bufferedBits = 0;
            for (const auto byte : bytes)
            {
                buffer = (buffer << 8) | static_cast<unsigned char>(byte);
                bufferedBits += 8;
                while (bufferedBits >= 6)
                {
                    bufferedBits -= 6;
                    result.push_back(letters[(buffer >> bufferedBits) & 0x3F]);
                }
            }
            if (bufferedBits > 0)
                result.push_back(letters[(buffer << (6 - bufferedBits)) & 0x3F]);
            while (result.size() % 4 != 0)
                result.push_back('=');
            return result;
        }
    }

    TEST(Base64, Rfc4648Vectors)
    {
        const std::pair<std::string_view, std::string_view> vectors[] = {
            {"", ""},
            {"f", "Zg=="},
            {"fo", "Zm8="},
            {"foo", "Zm9v"},
            {"foob", "Zm9vYg=="},
            {"fooba", "Zm9vYmE="},
            {"foobar", "Zm9vYmFy"},
        };
        for (const auto& [bytes, text] : vectors)
        {
            EXPECT_EQ(base64Encode(bytes), text);
            EXPECT_EQ(base64Decode(text), bytes);
        }
    }

    TEST(Base64, RandomBytesOfEveryLengthMatchTheReference)
    {
        std::mt19937 generator{252};
        std::uniform_int_distribution<int> distribution{0, 255};
        for (std::size_t length = 0; length < 200; ++length)
        {
            std::string bytes(length, '\0');
            for (auto& byte : bytes)
                byte = static_cast<char>(distribution(generator));
            const auto text = base64Encode(bytes);
            ASSERT_EQ(text, referenceBase64(bytes)) << "length " << length;
            ASSERT_EQ(base64Decode(text), bytes) << "length " << length;
        }
    }

    TEST(Base64, DecodeKeepsTrailingEqualsSignsAndAddsNoBytes)
    {
        for (const std::string_view bytes : {"a=", "ab=", "==", "x\n="})
            EXPECT_EQ(base64Decode(base64Encode(bytes)), bytes);
        EXPECT_EQ(base64Decode("Zg==").size(), 1u);
    }

    TEST(Base64, DecodeAcceptsMissingPaddingAndIgnoresTrailingBits)
    {
        EXPECT_EQ(base64Decode("Zg"), "f");
        EXPECT_EQ(base64Decode("Zm8"), "fo");
        EXPECT_EQ(base64Decode("Zh=="), "f");
        EXPECT_EQ(base64Decode("Zm9="), "fo");
    }

    TEST(Base64, DecodeThrowsOnInvalidInput)
    {
        const std::string_view invalid[] = {
            "Z", "Zm9vY", "Zm-v", "Zm_v", "Zm9\n", "Zm9v Yg==", "====", "Z===", "=Zm9", "Zg=A", "Zg==Zm8=", "Zg=",
        };
        for (const auto text : invalid)
            EXPECT_THROW(base64Decode(text), std::invalid_argument) << text;
    }
}
