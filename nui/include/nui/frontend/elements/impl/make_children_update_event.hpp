#pragma once

#include <nui/event_system/event_context.hpp>
#include <nui/event_system/rendered_context.hpp>
#include <nui/frontend/dom/element_fwd.hpp>

#include <functional>
#include <memory>

namespace Nui::Detail
{
    /// The event only holds a pointer to this. With more it would need another allocation.
    struct ChildrenRefabricator
    {
        /// Renders the children and returns whether the event stays.
        std::function<bool()> render{};
        RenderedContext context{renderedContext};
    };

    inline Event makeChildrenEvent(
        std::shared_ptr<ChildrenRefabricator> const& childrenRefabricator,
        std::weak_ptr<Dom::Element> const& element)
    {
        return Event{
            [childrenRefabricator](int) -> bool {
                const RenderedContextScope scope{childrenRefabricator->context};
                return childrenRefabricator->render();
            },
            [element]() {
                return !element.expired();
            }};
    }

    [[nodiscard]] inline EventContext::EventIdType
    makeChildrenUpdateEvent(auto& observedValues, auto& childrenRefabricator, auto& createdSelfWeak)
    {
        const auto eventId = globalEventContext.registerEvent(makeChildrenEvent(childrenRefabricator, createdSelfWeak));
        observedValues.attachOneshotEvent(eventId);
        return eventId;
    }

    /// Registers events that stay when they rendered the children, in the contexts of the observed values. They are
    /// removed together with the element.
    void attachLastingChildrenEvents(auto const& observedValues, auto const& childrenRefabricator, auto const& element)
    {
        observedValues.attachEventInEachContext([&](EventContext& context) {
            const auto eventId = context.registerEvent(makeChildrenEvent(childrenRefabricator, element));
            element->addChildrenEvent(context, eventId);
            return eventId;
        });
    }
}
