#pragma once

#include <nui/event_system/range.hpp>
#include <nui/frontend/elements/impl/html_element_incl.hpp>
#include <nui/utility/assert.hpp>

#include <concepts>
#include <functional>
#include <memory>
#include <type_traits>
#include <utility>

namespace Nui::Elements
{
    namespace Detail
    {
        template <typename T>
        constexpr bool isRange = std::derived_from<T, BasicObservedRange<T>>;
        template <typename RangeT, typename GeneratorT>
        constexpr bool isRange<std::pair<RangeT, GeneratorT>> = isRange<RangeT>;
    }

    /**
     * @brief A fragment is a collection of elements that can be inserted into a parent without an enclosing tag.
     *
     * It can also show observed values, fragment(observe(value), function), and the function can return a fragment.
     * A fragment cannot be a row of a range or be placed before or after one, and it cannot contain a range. Give
     * these an element of their own.
     *
     * @tparam ChildrenT
     */
    template <typename... ParametersT>
    constexpr auto fragment(ParametersT&&... params)
    {
        static_assert(
            !(Detail::isRange<std::decay_t<ParametersT>> || ...),
            "A fragment cannot contain a range, give the range an element of its own.");

        // Elements that stay until the parent is gone are simply children of the parent.
        constexpr bool hasOnlyElements =
            (std::convertible_to<
                 ParametersT,
                 std::function<std::shared_ptr<Dom::Element>(Dom::Element&, Renderer const&)>> &&
             ...);

        return [type = hasOnlyElements ? RendererType::Inplace : RendererType::Append,
                generator = HtmlElement{"", &FragmentElementBridge}(std::forward<ParametersT>(params)...)](
                   auto& parentElement, [[maybe_unused]] Renderer const& gen) {
            NUI_ASSERT(
                !gen.isInRange, "A fragment (or switch_) cannot be a row of a range or be placed before or after one.");
            return generator(parentElement, Renderer{.type = type});
        };
    }
}
