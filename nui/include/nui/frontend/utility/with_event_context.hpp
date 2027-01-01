#pragma once

#include <nui/event_system/event_context.hpp>
#include <nui/event_system/rendered_context.hpp>
#include <nui/frontend/dom/element.hpp>
#include <nui/frontend/element_renderer.hpp>

#include <memory>
#include <utility>
#include <vector>

namespace Nui
{
    /**
     * @brief Makes the content a part of the page that has its own event context.
     *
     * Event handlers inside of the part update exactly the given contexts after each call, in their order. This also
     * applies to content that is rendered later because a range or an observed value changed. Give the
     * globalEventContext as well when handlers can change values of the page, for example because they call functions
     * of the user of a component. Without it such a change is not shown until something else updates the page.
     *
     * The content can show values of its own context, which is the first one besides the globalEventContext, and of the
     * globalEventContext. Others are an error, debug builds report most of them. Each value is shown by an update of
     * its own context. An update of the globalEventContext does not include the part. Whoever changes a value updates
     * its context, so a component with its own context should keep its values private and offer functions that change
     * them and then update.
     *
     * A value that decides whether the content is shown should belong to the first context. Otherwise the content can
     * be rendered once more after the value changed, and before it is removed. Content that is shown by a value of
     * another context therefore must not rely on that value, but on what its renderer was called with.
     *
     * Parts can contain other parts, the innermost one counts. Pass the globalEventContext to leave a part again.
     *
     * Content that is rendered outside of its place in the page, which is that of a BodyPortal, a Delocalized and a
     * standalone element, belongs to the globalEventContext unless it is wrapped itself. A StableElement belongs to the
     * part that rendered it first.
     *
     * @param contexts At least one. The content keeps copies, which share their events. Only observed values need the
     * original objects.
     * @param content What to render.
     */
    inline ElementRenderer withEventContext(std::vector<EventContext> contexts, ElementRenderer content)
    {
        return [contexts = Detail::RenderedContext{std::move(contexts)}, content = std::move(content)](
                   Dom::Element& parentElement, Renderer const& gen) -> std::shared_ptr<Dom::Element> {
            const Detail::RenderedContextScope scope{contexts};
            return content(parentElement, gen);
        };
    }

    /// @brief Makes the content a part of the page whose event handlers update only the given context.
    inline ElementRenderer withEventContext(EventContext const& context, ElementRenderer content)
    {
        return withEventContext(std::vector<EventContext>{context}, std::move(content));
    }
}
