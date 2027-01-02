#pragma once

#include <gtest/gtest.h>

#include "common_test_fixture.hpp"
#include "engine/global_object.hpp"
#include "engine/document.hpp"
#include "engine/object.hpp"

#include <nui/frontend/elements.hpp>
#include <nui/frontend/attributes.hpp>

namespace Nui::Tests
{
    using namespace Engine;
    using namespace std::string_literals;

    class TestAttributes : public CommonTestFixture
    {};

    TEST_F(TestAttributes, AttributeIsSetOnElement)
    {
        using Nui::Elements::div;
        using Nui::Attributes::class_;

        render(div{class_ = "asdf"}());

        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["class"].as<std::string>(), "asdf");
    }

    TEST_F(TestAttributes, MultipleAttributesAreSet)
    {
        using Nui::Elements::div;
        using Nui::Attributes::class_;
        using Nui::Attributes::id;

        render(div{class_ = "asdf", id = "qwer"}());

        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"].as<Object const&>().size(), 2);
        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["class"].as<std::string>(), "asdf");
        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["id"].as<std::string>(), "qwer");
    }

    TEST_F(TestAttributes, AttributeIsSetOnElementWithChildren)
    {
        using Nui::Elements::div;
        using Nui::Attributes::class_;

        render(div{class_ = "asdf"}(div{}()));

        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"].as<Object const&>().size(), 1);
        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["class"].as<std::string>(), "asdf");
    }

    TEST_F(TestAttributes, AttributeIsSetOnChild)
    {
        using Nui::Elements::div;
        using Nui::Attributes::class_;

        render(div{}(div{class_ = "asdf"}()));

        EXPECT_FALSE(Nui::val::global("document")["body"].hasOwnProperty("attributes"));
        EXPECT_EQ(Nui::val::global("document")["body"]["children"][0]["attributes"].as<Object const&>().size(), 1);
        EXPECT_EQ(Nui::val::global("document")["body"]["children"][0]["attributes"]["class"].as<std::string>(), "asdf");
    }

    TEST_F(TestAttributes, MultipleAttributesAreSetOnChild)
    {
        using Nui::Elements::div;
        using Nui::Attributes::class_;
        using Nui::Attributes::id;

        render(div{}(div{class_ = "asdf", id = "qwer"}()));

        EXPECT_FALSE(Nui::val::global("document")["body"].hasOwnProperty("attributes"));
        EXPECT_EQ(Nui::val::global("document")["body"]["children"][0]["attributes"].as<Object const&>().size(), 2);
        EXPECT_EQ(Nui::val::global("document")["body"]["children"][0]["attributes"]["class"].as<std::string>(), "asdf");
        EXPECT_EQ(Nui::val::global("document")["body"]["children"][0]["attributes"]["id"].as<std::string>(), "qwer");
    }

    TEST_F(TestAttributes, CanSetObservedAttribute)
    {
        using Nui::Elements::div;
        using Nui::Attributes::class_;

        Observed<std::string> observedClass{"asdf"};

        render(div{class_ = observedClass}());

        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["class"].as<std::string>(), "asdf");
    }

    TEST_F(TestAttributes, CanSetObservedAttributeOnChild)
    {
        using Nui::Elements::div;
        using Nui::Attributes::class_;

        Observed<std::string> observedClass{"asdf"};

        render(div{}(div{class_ = observedClass}()));

        EXPECT_FALSE(Nui::val::global("document")["body"].hasOwnProperty("attributes"));
        EXPECT_EQ(Nui::val::global("document")["body"]["children"][0]["attributes"].as<Object const&>().size(), 1);
    }

    TEST_F(TestAttributes, ChangingObservedValueChangesTheDomWhenEventsAreProcessed)
    {
        using Nui::Elements::div;
        using Nui::Attributes::class_;

        Observed<std::string> observedClass{"asdf"};

        render(div{class_ = observedClass}());

        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["class"].as<std::string>(), "asdf");

        observedClass = "qwer";
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["class"].as<std::string>(), "qwer");
    }

    TEST_F(TestAttributes, ChangingObservedValuesDoesNotChangeTheDomWhenEventsAreNotProcessed)
    {
        using Nui::Elements::div;
        using Nui::Attributes::class_;

        Observed<std::string> observedClass{"asdf"};

        render(div{class_ = observedClass}());

        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["class"].as<std::string>(), "asdf");
        observedClass = "qwer";
        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["class"].as<std::string>(), "asdf");
    }

    TEST_F(TestAttributes, CanSetMixedAttributes)
    {
        using Nui::Elements::div;
        using Nui::Attributes::class_;
        using Nui::Attributes::id;

        Observed<std::string> observedClass{"asdf"};

        render(div{class_ = observedClass, id = "qwer"}());

        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["class"].as<std::string>(), "asdf");
        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["id"].as<std::string>(), "qwer");
    }

    TEST_F(TestAttributes, ChangeInObservedValueOnlyChangesRelatedAttribute)
    {
        using Nui::Elements::div;
        using Nui::Attributes::class_;
        using Nui::Attributes::id;

        Observed<std::string> observedClass{"asdf"};
        Observed<std::string> observedId{"qwer"};

        render(div{class_ = observedClass, id = observedId}());

        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["class"].as<std::string>(), "asdf");
        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["id"].as<std::string>(), "qwer");
        observedClass = "zxcv";
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["class"].as<std::string>(), "zxcv");
        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["id"].as<std::string>(), "qwer");
    }

    TEST_F(TestAttributes, ChangeInObservedValueOnlyChangesRelatedAttributeInHierarchy)
    {
        using Nui::Elements::div;
        using Nui::Attributes::class_;

        Observed<std::string> observedClass{"asdf"};
        Observed<std::string> observedClassNested{"qwer"};

        render(div{class_ = observedClass}(div{class_ = observedClassNested}()));

        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["class"].as<std::string>(), "asdf");
        EXPECT_EQ(Nui::val::global("document")["body"]["children"][0]["attributes"]["class"].as<std::string>(), "qwer");
        observedClass = "zxcv";
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["class"].as<std::string>(), "zxcv");
    }

    TEST_F(TestAttributes, AttributeGeneratorUpdatesDomOnObservedValueChange)
    {
        using Nui::Elements::div;
        using Nui::Attributes::class_;

        Observed<int> observedClass{0};

        render(div{class_ = observe(observedClass).generate([&observedClass]() {
            return "C"s + std::to_string(observedClass.value());
        })}());

        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["class"].as<std::string>(), "C0");
        observedClass = 1;
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["class"].as<std::string>(), "C1");
    }

    TEST_F(TestAttributes, GeneratorCanUpdateOnMultipleObservedValues)
    {
        using Nui::Elements::div;
        using namespace Nui::Attributes;

        Nui::val ref;
        Observed<int> number{0};
        Observed<std::string> text{"asdf"};

        render(div{reference = ref, class_ = observe(number, text).generate([&number, &text]() {
                       return text.value() + std::to_string(number.value());
                   })}());

        EXPECT_EQ(ref["attributes"]["class"].as<std::string>(), "asdf0");

        number = 1;
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(ref["attributes"]["class"].as<std::string>(), "asdf1");

        text = "qwer";
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(ref["attributes"]["class"].as<std::string>(), "qwer1");
    }

    TEST_F(TestAttributes, StyleAttributeCanBeString)
    {
        using Nui::Elements::div;
        using Nui::Attributes::style;

        render(div{style = "color: red"}());

        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["style"].as<std::string>(), "color: red");
    }

    TEST_F(TestAttributes, StyleAttributeCanBeObservedString)
    {
        using Nui::Elements::div;
        using Nui::Attributes::style;

        Observed<std::string> observedStyle{"color: red"};
        render(div{style = observedStyle}());

        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["style"].as<std::string>(), "color: red");
    }

    TEST_F(TestAttributes, StyleAttributeCanBeObservedStringAndChangesWhenObservedValueChanges)
    {
        using Nui::Elements::div;
        using Nui::Attributes::style;

        Observed<std::string> observedStyle{"color: red"};
        render(div{style = observedStyle}());

        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["style"].as<std::string>(), "color: red");
        observedStyle = "color: blue";
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["style"].as<std::string>(), "color: blue");
    }

    TEST_F(TestAttributes, StyleAttributeCanUseGenerator)
    {
        using Nui::Elements::div;
        using Nui::Attributes::style;

        Observed<std::string> divColor{"red"};
        render(div{style = observe(divColor).generate([&divColor]() {
            return "color: "s + divColor.value();
        })}());

        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["style"].as<std::string>(), "color: red");
        divColor = "blue";
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["style"].as<std::string>(), "color: blue");
    }

    TEST_F(TestAttributes, EventIsCallable)
    {
        using Nui::Elements::div;
        using Nui::Attributes::onClick;

        bool clicked = false;
        render(div{onClick = [&clicked]() {
            clicked = true;
        }}());

        Nui::val::global("document")["body"]["onclick"](Nui::val{});
        EXPECT_TRUE(clicked);
    }

    TEST_F(TestAttributes, EventIsCallableWithEvent)
    {
        using Nui::Elements::div;
        using Nui::Attributes::onClick;

        std::optional<long long> prop = 0;
        render(div{onClick = [&prop](const Nui::val& event) {
            prop = event["prop"].as<long long>();
        }}());

        Object event;
        event["prop"] = 2;
        Nui::val::global("document")["body"]["onclick"](Nui::val{createValue(event)});
        EXPECT_EQ(prop, 2);
    }

    TEST_F(TestAttributes, EventAutomaticallyUpdatesObservedChanges)
    {
        using Nui::Elements::div;
        using Nui::Attributes::id;
        using Nui::Attributes::onClick;

        Observed<bool> clicked{false};
        render(
            div{onClick =
                    [&clicked]() {
                        clicked = true;
                    },
                id = observe(clicked).generate([&clicked]() {
                    return clicked.value() ? "clicked" : "not clicked";
                })}());

        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["id"].as<std::string>(), "not clicked");
        Nui::val::global("document")["body"]["onclick"](Nui::val{});
        EXPECT_TRUE(clicked.value());
        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["id"].as<std::string>(), "clicked");
    }

    TEST_F(TestAttributes, CanGetReferenceToElement)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using Nui::Attributes::id;
        using Nui::Attributes::reference;

        std::weak_ptr<Dom::BasicElement> ref;

        render(body{id = "A", reference = ref}("Hello World"));

        ASSERT_FALSE(ref.expired());
        EXPECT_EQ(ref.lock()->val()["attributes"]["id"].as<std::string>(), "A");
    }

    TEST_F(TestAttributes, CanGetReferenceToElementUsingFunction)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using Nui::Attributes::id;
        using Nui::Attributes::reference;

        std::weak_ptr<Dom::BasicElement> ref;

        render(body{id = "A", reference = [&](auto&& weak) {
                        ref = std::move(weak);
                    }}("Hello World"));

        ASSERT_FALSE(ref.expired());
        EXPECT_EQ(ref.lock()->val()["attributes"]["id"].as<std::string>(), "A");
    }

    TEST_F(TestAttributes, CanGetReferenceToElementWithChildren)
    {
        using Nui::Elements::div;
        using Nui::Elements::body;
        using Nui::Attributes::id;
        using Nui::Attributes::reference;

        std::weak_ptr<Dom::BasicElement> ref;

        render(body{id = "A", reference = ref}(div{id = "B"}()));

        ASSERT_FALSE(ref.expired());
        EXPECT_EQ(ref.lock()->val()["attributes"]["id"].as<std::string>(), "A");
    }

    TEST_F(TestAttributes, ModificationProxyCausesUpdates)
    {
        using Nui::Elements::div;
        using Nui::Attributes::id;

        Observed<std::string> idValue{"A"};

        render(div{id = idValue}());

        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["id"].as<std::string>(), "A");
        {
            auto proxy = idValue.modify();
            *proxy = "B";
        }
        globalEventContext.executeActiveEventsImmediately();
        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["id"].as<std::string>(), "B");
    }

    TEST_F(TestAttributes, AttributeCanBeVariant1)
    {
        using Nui::Elements::div;
        using Nui::Attributes::id;

        std::variant<std::string, int> idValue{"A"};

        render(div{id = idValue}());
        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["id"].as<std::string>(), "A");
    }

    TEST_F(TestAttributes, AttributeCanBeVariant2)
    {
        using Nui::Elements::div;
        using Nui::Attributes::id;

        std::variant<std::string, int> idValue{2};

        render(div{id = idValue}());
        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["id"].as<long long>(), 2);
    }

    TEST_F(TestAttributes, AttributeCanBeObservedVariant)
    {
        using Nui::Elements::div;
        using Nui::Attributes::id;

        Observed<std::variant<std::string, int>> idValue{"A"};

        render(div{id = idValue}());
        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["id"].as<std::string>(), "A");

        idValue = 2;
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["id"].as<long long>(), 2);
    }

    TEST_F(TestAttributes, CanUseAttributeLiteral)
    {
        using Nui::Elements::div;
        using Nui::Attributes::id;
        using namespace Nui::Attributes::Literals;

        render(div{"id"_attr = "A"}());

        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["id"].as<std::string>(), "A");
    }

    TEST_F(TestAttributes, OptionalIsUnsetByObserved)
    {
        using Nui::Elements::div;
        using Nui::Attributes::id;

        Observed<std::optional<std::string>> idValue{std::string{"A"}};

        render(div{id = idValue}());
        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["id"].as<std::string>(), "A");

        idValue = std::nullopt;
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_FALSE(Nui::val::global("document")["body"]["attributes"].hasOwnProperty("id"));
    }

    TEST_F(TestAttributes, CanSetDeferredAttribute)
    {
        using Nui::Elements::div;
        using Nui::Attributes::id;

        render(div{!id = "hi"}());

        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["id"].as<std::string>(), "hi");
    }

    TEST_F(TestAttributes, CanSetDeferredAttribute2)
    {
        using Nui::Elements::div;
        using Nui::Attributes::id;

        render(div{!(id) = "hi"}());

        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["id"].as<std::string>(), "hi");
    }

    TEST_F(TestAttributes, RowWithDeferredAttributesCanBeReplacedByOneWithFewerAttributes)
    {
        using Nui::Elements::body;
        using Nui::Elements::div;
        using Nui::Attributes::class_;
        using Nui::Attributes::id;

        Observed<std::vector<std::string>> rows{{"deferred", "deferred"}};
        render(body{}(range(rows), [](long long, std::string const& row) -> Nui::ElementRenderer {
            if (row == "deferred")
                return div{id = row, !class_ = "x"}();
            return div{id = row}();
        }));

        rows[1] = "plain"s;
        globalEventContext.executeActiveEventsImmediately();

        const auto replaced = Nui::val::global("document")["body"]["children"][1]["attributes"];
        EXPECT_EQ(replaced["id"].as<std::string>(), "plain");
        EXPECT_FALSE(replaced.hasOwnProperty("class"));
    }

    TEST_F(TestAttributes, AttributesAreSetOnceWhenTheReplacedElementHadDeferredOnes)
    {
        using Nui::Elements::body;
        using Nui::Attributes::id;
        using Nui::Attributes::reference;

        int timesSet = 0;
        render(body{!id = "hi"}());
        render(body{reference = [&timesSet](std::weak_ptr<Dom::BasicElement>&&) {
            ++timesSet;
        }}());

        EXPECT_EQ(timesSet, 1);
    }

    TEST_F(TestAttributes, CanUseSharedPointerObserved)
    {
        using Nui::Elements::div;
        using Nui::Attributes::id;

        auto idValue = std::make_shared<Observed<std::string>>("A");

        render(div{id = idValue}());

        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["id"].as<std::string>(), "A");

        *idValue = "B";
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["id"].as<std::string>(), "B");
    }

    TEST_F(TestAttributes, CanUseWeakPointerObserved)
    {
        using Nui::Elements::div;
        using Nui::Attributes::id;

        auto idValue = std::make_shared<Observed<std::string>>("A");
        auto weakIdValue = std::weak_ptr{idValue};

        render(div{id = weakIdValue}());

        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["id"].as<std::string>(), "A");

        *idValue = "B";
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["id"].as<std::string>(), "B");
    }

    TEST_F(TestAttributes, CanUseSharedPointerObservedWithDeferred)
    {
        using Nui::Elements::div;
        using Nui::Attributes::id;

        auto idValue = std::make_shared<Observed<std::string>>("A");

        render(div{!id = idValue}());

        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["id"].as<std::string>(), "A");

        *idValue = "B";
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["id"].as<std::string>(), "B");
    }

    TEST_F(TestAttributes, CanUseWeakPointerObservedWithDeferred)
    {
        using Nui::Elements::div;
        using Nui::Attributes::id;

        auto idValue = std::make_shared<Observed<std::string>>("A");
        auto weakIdValue = std::weak_ptr{idValue};

        render(div{!id = weakIdValue}());

        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["id"].as<std::string>(), "A");

        *idValue = "B";
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["id"].as<std::string>(), "B");
    }

    TEST_F(TestAttributes, WeakPointerAttributeDoesNotFailOnExpired)
    {
        using Nui::Elements::div;
        using Nui::Attributes::id;

        auto idValue = std::make_shared<Observed<std::string>>("A");
        auto weakIdValue = std::weak_ptr{idValue};

        render(div{id = weakIdValue}());

        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["id"].as<std::string>(), "A");

        {
            *idValue = "B";
        }
        idValue = nullptr;
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["id"].as<std::string>(), "A");
    }

    TEST_F(TestAttributes, SharedPointerAttributeDoesNotFailOnExpired)
    {
        using Nui::Elements::div;
        using Nui::Attributes::id;

        auto idValue = std::make_shared<Observed<std::string>>("A");

        render(div{id = idValue}());

        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["id"].as<std::string>(), "A");

        {
            *idValue = "B";
        }
        idValue = nullptr;
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["id"].as<std::string>(), "A");
    }

    TEST_F(TestAttributes, SharedPointerMayExpireBeforeDetach)
    {
        using Nui::Elements::div;
        using Nui::Attributes::id;

        Nui::Observed<bool> other{true};
        auto idValue = std::make_shared<Observed<std::string>>("A");

        render(div{}(observe(other), [&idValue]() -> Nui::ElementRenderer {
            return div{id = idValue}();
        }));

        EXPECT_EQ(Nui::val::global("document")["body"]["children"][0]["attributes"]["id"].as<std::string>(), "A");

        other = false;
        EXPECT_NO_FATAL_FAILURE(globalEventContext.executeActiveEventsImmediately());
    }

    TEST_F(TestAttributes, WeakPointerMayExpireBeforeDetach)
    {
        using Nui::Elements::div;
        using Nui::Attributes::id;

        Nui::Observed<bool> other{true};
        auto idValue = std::make_shared<Observed<std::string>>("A");
        auto weakIdValue = std::weak_ptr{idValue};

        render(div{}(observe(other), [&weakIdValue]() -> Nui::ElementRenderer {
            return div{id = weakIdValue}();
        }));

        EXPECT_EQ(Nui::val::global("document")["body"]["children"][0]["attributes"]["id"].as<std::string>(), "A");

        other = false;
        EXPECT_NO_FATAL_FAILURE(globalEventContext.executeActiveEventsImmediately());
    }

    TEST_F(TestAttributes, CanUseLvalueLambdaForGenerate)
    {
        using Nui::Elements::body;
        using Nui::Attributes::class_;

        auto lambda = [this]() -> std::string {
            (void)this;
            return "Hello";
        };
        Observed<bool> bla{true};

        render(body{class_ = observe(bla).generate(lambda)}());

        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["class"].as<std::string>(), "Hello");
    }

    TEST_F(TestAttributes, GeneratorCanTakeObservedValuesAsArguments)
    {
        using Nui::Elements::div;
        using Nui::Attributes::class_;

        Observed<std::string> classPart1{"Hello"};
        Observed<std::string> classPart2{"World"};

        render(
            div{class_ = observe(classPart1, classPart2)
                             .generate([](std::string const& part1, std::string const& part2) -> std::string {
                                 return part1 + " " + part2;
                             })}());

        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["class"].as<std::string>(), "Hello World");

        classPart1 = "Goodbye";
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["class"].as<std::string>(), "Goodbye World");
    }

    TEST_F(TestAttributes, GeneratorCanTakeSharedObservedValuesAsArguments)
    {
        using Nui::Elements::div;
        using Nui::Attributes::class_;

        std::shared_ptr<Observed<std::string>> classPart1 = std::make_shared<Observed<std::string>>("Hello");
        std::shared_ptr<Observed<std::string>> classPart2 = std::make_shared<Observed<std::string>>("World");

        render(
            div{class_ = observe(classPart1, classPart2)
                             .generate([](std::string const& part1, std::string const& part2) -> std::string {
                                 return part1 + " " + part2;
                             })}());

        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["class"].as<std::string>(), "Hello World");

        *classPart1 = "Goodbye";
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["class"].as<std::string>(), "Goodbye World");
    }

    TEST_F(TestAttributes, GeneratorCanTakeWeakObservedValuesAsArguments)
    {
        using Nui::Elements::div;
        using Nui::Attributes::class_;

        std::shared_ptr<Observed<std::string>> classPart1 = std::make_shared<Observed<std::string>>("Hello");
        std::shared_ptr<Observed<std::string>> classPart2 = std::make_shared<Observed<std::string>>("World");

        auto weak1 = std::weak_ptr{classPart1};
        auto weak2 = std::weak_ptr{classPart2};

        render(
            div{class_ = observe(weak1, weak2)
                             .generate([](std::string const& part1, std::string const& part2) -> std::string {
                                 return part1 + " " + part2;
                             })}());

        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["class"].as<std::string>(), "Hello World");

        *classPart1 = "Goodbye";
        globalEventContext.executeActiveEventsImmediately();

        EXPECT_EQ(Nui::val::global("document")["body"]["attributes"]["class"].as<std::string>(), "Goodbye World");
    }
}