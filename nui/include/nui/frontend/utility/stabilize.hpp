#pragma once

#include <nui/frontend/elements/impl/html_element.hpp>
#include <nui/frontend/element_renderer.hpp>
#include <nui/frontend/dom/element.hpp>

#include <memory>

namespace Nui
{
    /// Copies show the same element, until one of them is reset or destroyed. That one then gets an element of its own.
    class StableElement
    {
      public:
        /// Resets the stable element, so that it is re-rendered on the next render.
        void reset();

        /// Destroys the stable element directly, which will make it also disappear from the page. Unless a copy still
        /// holds it.
        void destroy();

        friend ElementRenderer stabilize(StableElement& stableElement, ElementRenderer const& encapsulatedRenderer);

        Dom::Element& stableElement();

        Dom::Element const& stableElement() const;

      private:
        struct Stabilized
        {
            std::shared_ptr<Dom::Element> element;
            /// Can show something else by now, see shownBy().
            std::weak_ptr<Dom::Element> slot{};

            explicit Stabilized(std::shared_ptr<Dom::Element> element);
            ~Stabilized();
            Stabilized(Stabilized const&) = delete;
            Stabilized(Stabilized&&) = delete;
            Stabilized& operator=(Stabilized const&) = delete;
            Stabilized& operator=(Stabilized&&) = delete;

            /// What shows the element, or nullptr.
            std::shared_ptr<Dom::Element> shownBy() const;
        };

      private:
        std::shared_ptr<Stabilized> stabilized_{};
        bool reset_{false};
    };

    /**
     * @brief Stabilizes an element, so that it is not re-rendered on every render. It leaves the page when something
     * else is rendered instead, and the same element is put back when it is rendered again. A stabilized element inside
     * of it belongs to it and can not be rendered anywhere else.
     *
     * @param stableElement A stable element handle held by the caller. Must not be destroyed before the associated ui.
     * @param encapsulatedRenderer The renderer that should be rendered once and then stabilized.
     * @return ElementRenderer A renderer that renders the encapsulated renderer once and then stabilizes it.
     */
    ElementRenderer stabilize(StableElement& stableElement, ElementRenderer const& encapsulatedRenderer);
}