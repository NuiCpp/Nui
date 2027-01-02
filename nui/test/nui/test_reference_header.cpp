// Has to stay the first include, this file only compiles if the header does not need another one before it.
#include <nui/frontend/attributes/reference.hpp>

#include "engine/document.hpp"
#include "engine/global_object.hpp"

#include <gtest/gtest.h>

#include <memory>

namespace Nui::Tests
{
    TEST(TestReferenceHeader, ReferenceWorksWithoutAnotherInclude)
    {
        Engine::resetGlobals();
        Engine::Document document;

        const auto element = std::make_shared<Dom::ChildlessElement>(document.document()["body"]);

        std::weak_ptr<Dom::BasicElement> weak;
        (Attributes::reference = weak).setOn(*element);
        EXPECT_EQ(weak.lock(), element);

        int materialized = 0;
        Attributes::reference
            .onMaterialize([&materialized](Nui::val) {
                ++materialized;
            })
            .setOn(*element);
        EXPECT_EQ(materialized, 1);
    }
}
