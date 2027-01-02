#pragma once

#include <nui/event_system/observed_value.hpp>
#include <nui/frontend/element_renderer.hpp>

// elements
#include <nui/frontend/elements/input.hpp>

// attributes
#include <nui/frontend/attributes/type.hpp>
#include <nui/frontend/attributes/value.hpp>
#include <nui/frontend/attributes/on_input.hpp>

namespace Nui::Components
{
    /**
     * @brief This component can be used like this TextInput(attributes...)(children...) instead of the C{}() syntax.
     *
     * @param model The value model (Observed<T>).
     * @param attributes Other attributes to forward.
     */
    template <typename T, typename... Attributes>
    constexpr auto TextInput(Observed<T>& model, Attributes&&... attributes)
    {
        return [&model, ... attributes = std::forward<Attributes>(attributes)]<typename... Children>(
                   Children&&... children) mutable {
            using Nui::Elements::input;
            namespace attr = Nui::Attributes;
            using attr::type;
            using attr::value;
            using attr::onInput;
            using namespace attr::Literals;

            return input{
                std::move(attributes)...,
                type = "text",
                // Once the user typed, only the property changes what is shown. A form reset shows the attribute.
                value = model,
                "value"_prop = model,
                onInput =
                    [&model](auto const& event) {
                        model = event["target"]["value"].template as<std::string>();
                    },
            }(std::forward<Children>(children)...);
        };
    }
}