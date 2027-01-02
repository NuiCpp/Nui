#pragma once

#include "common_test_fixture.hpp"

#include <nui/frontend/utility/val_conversion.hpp>

#include <gtest/gtest.h>

#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace Nui::Tests::ValConversion
{
    struct Inner
    {
        int number = 0;
        std::string text{};
    };
    BOOST_DESCRIBE_STRUCT(Inner, (), (number, text))

    struct Outer
    {
        Inner inner{};
        std::vector<Inner> list{};
        std::optional<int> maybe{};
    };
    BOOST_DESCRIBE_STRUCT(Outer, (), (inner, list, maybe))

    struct OnlyOptional
    {
        std::optional<int> maybe{};
    };
    BOOST_DESCRIBE_STRUCT(OnlyOptional, (), (maybe))

    struct Derived : Inner
    {
        int own = 0;
    };
    BOOST_DESCRIBE_STRUCT(Derived, (Inner), (own))

    struct Empty
    {};
    BOOST_DESCRIBE_STRUCT(Empty, (), ())

    class WithPrivateMember
    {
      public:
        int secret() const
        {
            return secret_;
        }
        void secret(int value)
        {
            secret_ = value;
        }

      private:
        int secret_ = 0;
        BOOST_DESCRIBE_CLASS(WithPrivateMember, (), (), (), (secret_))
    };

    struct WithStaticAndFunction
    {
        int member = 1;
        inline static int shared = 2;
        int function() const
        {
            return member;
        }
    };
    BOOST_DESCRIBE_STRUCT(WithStaticAndFunction, (), (member, shared, function))
}

namespace Nui::Tests
{
    class TestValConversion : public CommonTestFixture
    {};

    TEST_F(TestValConversion, DescribedStructBecomesAnObject)
    {
        const auto val = convertToVal(ValConversion::Inner{.number = 3, .text = "three"});
        EXPECT_EQ(val["number"].as<int>(), 3);
        EXPECT_EQ(val["text"].as<std::string>(), "three");
    }

    TEST_F(TestValConversion, NestedDescribedStructsAreConverted)
    {
        auto val = convertToVal(
            ValConversion::Outer{
                .inner = {.number = 1, .text = "a"},
                .list = {{.number = 2, .text = "b"}, {.number = 3, .text = "c"}},
                .maybe = 4,
            });
        EXPECT_EQ(val["inner"]["text"].as<std::string>(), "a");
        EXPECT_EQ(val["list"][1]["number"].as<int>(), 3);
        EXPECT_EQ(val["maybe"].as<int>(), 4);
    }

    TEST_F(TestValConversion, EmptyOptionalMemberIsUndefined)
    {
        const auto val = convertToVal(ValConversion::Outer{});
        EXPECT_TRUE(val["maybe"].isUndefined());
    }

    TEST_F(TestValConversion, StructWithoutMembersBecomesAnEmptyObject)
    {
        EXPECT_TRUE(convertToVal(ValConversion::Empty{}).isObject());
    }

    TEST_F(TestValConversion, ObjectIsReadIntoADescribedStruct)
    {
        auto val = Nui::val::object();
        val.set("number", 5);
        val.set("text", std::string{"five"});

        ValConversion::Inner result;
        convertFromVal(val, result);
        EXPECT_EQ(result.number, 5);
        EXPECT_EQ(result.text, "five");
    }

    TEST_F(TestValConversion, MembersOfDescribedBasesAreRead)
    {
        auto val = Nui::val::object();
        val.set("number", 5);
        val.set("text", std::string{"five"});
        val.set("own", 6);

        ValConversion::Derived result;
        convertFromVal(val, result);
        EXPECT_EQ(result.number, 5);
        EXPECT_EQ(result.text, "five");
        EXPECT_EQ(result.own, 6);
    }

    TEST_F(TestValConversion, MissingMemberThrows)
    {
        auto val = Nui::val::object();
        val.set("number", 5);

        ValConversion::Inner result;
        EXPECT_THROW(convertFromVal(val, result), std::invalid_argument);
    }

    TEST_F(TestValConversion, NullMemberThrows)
    {
        auto val = Nui::val::object();
        val.set("number", 5);
        val.set("text", Nui::val::null());

        ValConversion::Inner result;
        EXPECT_THROW(convertFromVal(val, result), std::invalid_argument);
    }

    TEST_F(TestValConversion, MissingOptionalMemberIsReset)
    {
        auto val = Nui::val::object();
        val.set("other", 1);

        ValConversion::OnlyOptional result{.maybe = 1};
        convertFromVal(val, result);
        EXPECT_FALSE(result.maybe.has_value());
    }

    TEST_F(TestValConversion, PrivateMembersAreConvertedInBothDirections)
    {
        ValConversion::WithPrivateMember source;
        source.secret(7);
        const auto val = convertToVal(source);
        EXPECT_EQ(val["secret_"].as<int>(), 7);

        ValConversion::WithPrivateMember result;
        convertFromVal(val, result);
        EXPECT_EQ(result.secret(), 7);
    }

    TEST_F(TestValConversion, StaticMembersAndFunctionsAreLeftOut)
    {
        const auto val = convertToVal(ValConversion::WithStaticAndFunction{});
        EXPECT_TRUE(val.hasOwnProperty("member"));
        EXPECT_FALSE(val.hasOwnProperty("shared"));
        EXPECT_FALSE(val.hasOwnProperty("function"));
    }
}
