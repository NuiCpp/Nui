#include <nui/frontend/utility/stabilize.hpp>

#include <nui/frontend/elements/div.hpp>

#include <utility>

namespace Nui
{
    StableElement::Stabilized::Stabilized(std::shared_ptr<Dom::Element> element)
        : element{std::move(element)}
    {}

    StableElement::Stabilized::~Stabilized()
    {
        // The element is removed from the page, its place is not.
        if (auto slot = shownBy(); slot)
            slot->leaveSlot();
    }

    std::shared_ptr<Dom::Element> StableElement::Stabilized::shownBy() const
    {
        auto shown = slot.lock();
        return shown && shown->isSlotFor(*element) ? shown : nullptr;
    }

    void StableElement::reset()
    {
        reset_ = true;
    }

    void StableElement::destroy()
    {
        stabilized_.reset();
    }

    Dom::Element& StableElement::stableElement()
    {
        return *stabilized_->element;
    }

    Dom::Element const& StableElement::stableElement() const
    {
        return *stabilized_->element;
    }

    ElementRenderer stabilize(StableElement& stableElement, ElementRenderer const& encapsulatedRenderer)
    {
        return [encapsulatedRenderer,
                &stableElement](Dom::Element& actualParent, Renderer const& gen) -> std::shared_ptr<Dom::Element> {
            // Leaves its place before the new one is rendered, what is inside can be shown again.
            if (std::exchange(stableElement.reset_, false))
                stableElement.destroy();

            if (!stableElement.stabilized_)
            {
                // Needs to be valid element for replace and fragments:
                auto element = Dom::Element::makeElement(HtmlElement{"div", &RegularHtmlElementBridge});
                element->replaceElement(encapsulatedRenderer);
                stableElement.stabilized_ = std::make_shared<StableElement::Stabilized>(std::move(element));
            }
            else if (auto slot = stableElement.stabilized_->shownBy(); slot)
            {
                // A row that is replaced by the same element.
                if (slot.get() == &actualParent)
                    return slot;
                slot->leaveSlot();
            }

            const auto stabilized = stableElement.stabilized_;
            auto slot = HtmlElement{"stablerror_slot", &RegularHtmlElementBridge}()(actualParent, gen)
                            ->slotFor(stabilized->element);
            stabilized->slot = slot;
            return slot;
        };
    }
}
