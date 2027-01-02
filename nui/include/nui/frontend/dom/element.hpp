#pragma once

#include <nui/frontend/elements/impl/html_element.hpp>
#include <nui/frontend/elements/impl/html_element_bridges.hpp>
#include <nui/event_system/event_context.hpp>
#include <nui/event_system/rendered_context.hpp>
#include <nui/frontend/dom/browser.hpp>
#include <nui/frontend/dom/childless_element.hpp>
#include <nui/utility/tuple_for_each.hpp>

#include <nui/frontend/val.hpp>

#include <algorithm>
#include <concepts>
#include <iterator>
#include <string>
#include <vector>
#include <memory>
#include <functional>

namespace Nui::Dom
{
    namespace Detail
    {
        static void destroyByRemove(Nui::val& val)
        {
            val.call<void>("remove");
        }
        [[maybe_unused]] static void destroyByParentChildRemoval(Nui::val& val)
        {
            if (val.hasOwnProperty("parentNode"))
            {
                auto parent = val["parentNode"];
                if (!parent.isUndefined() && !parent.isNull())
                    parent.call<void>("removeChild", val);
                else
                    val.call<void>("remove");
            }
            else
                val.call<void>("remove");
        }
        inline void doNotDestroy(Nui::val&)
        {}
        /// For elements that show the node of a stabilized element.
        inline void removeStabilized(Nui::val& val)
        {
            val.call<void>("remove");
        }
    }

    class Element : public ChildlessElement
    {
      public:
        using collection_type = std::vector<std::shared_ptr<Element>>;
        using iterator = collection_type::iterator;
        using const_iterator = collection_type::const_iterator;
        using value_type = collection_type::value_type;

        explicit Element(HtmlElement const& elem)
            : ChildlessElement{elem}
            , children_{}
            , unsetup_{}
            , deferredSetup_{}
        {}

        /**
         * @brief This constructor takes ownership of a val.
         * This val must not be managed by any other element.
         *
         * @param val
         */
        explicit Element(Nui::val val)
            : ChildlessElement{std::move(val)}
            , children_{}
            , unsetup_{}
            , deferredSetup_{}
        {}

        explicit Element()
            : ChildlessElement{}
            , children_{}
            , unsetup_{}
            , deferredSetup_{}
        {}

        Element(Element const&) = delete;
        Element(Element&&) = delete;
        Element& operator=(Element const&) = delete;
        Element& operator=(Element&&) = delete;

        /// The nodes of the children leave the page together with the node of this element, unless they were moved
        /// somewhere else.
        ~Element() override
        {
            // Removing a focused node calls its blur handler, which may use everything that is destroyed below.
            destroy_(element_);
            if (isFragment_ && destroy_ != Detail::doNotDestroy)
                children_.clear();
            else
                dropChildren();
            clearEvents();
        }

        static std::shared_ptr<Element> makeElement(HtmlElement const& element)
        {
            auto elem = std::make_shared<Element>(element);
            elem->setup(element);
            return elem;
        }

        iterator begin()
        {
            return std::begin(children_);
        }
        iterator end()
        {
            return std::end(children_);
        }
        const_iterator begin() const
        {
            return std::begin(children_);
        }
        const_iterator end() const
        {
            return std::end(children_);
        }

        void appendElement(std::invocable<Element&, Renderer const&> auto&& fn)
        {
            fn(*this, Renderer{.type = RendererType::Append});
        }
        auto appendElement(HtmlElement const& element)
        {
            auto elem = makeElement(element);
            // Does nothing when the node of the fragment was removed from its parent.
            if (isFragment_)
                element_.call<void>("before", elem->element_);
            else
                Browser::appendChild(element_, elem->element_);
            if (elem->deferredSetup_)
                elem->deferredSetup_(element);
            return children_.emplace_back(std::move(elem));
        }
        /// Shows the node of the stabilized element in the place of this one. It leaves the page with this element.
        auto slotFor(value_type const& value)
        {
            clearChildren();
            clearEvents();

            Browser::replacePlaceholder(element_, value->val());
            element_ = value->val();
            destroy_ = Detail::removeStabilized;
            return shared_from_base<Element>();
        }
        bool isSlotFor(Element const& value) const
        {
            return destroy_ == Detail::removeStabilized && element_.strictlyEquals(value.element_);
        }
        /// For when the stabilized element is shown elsewhere or destroyed. A comment keeps the place of this one.
        void leaveSlot()
        {
            auto comment = Browser::document().call<Nui::val>("createComment", Nui::val{std::string{}});
            element_.call<void>("before", comment);
            element_ = std::move(comment);
            destroy_ = Detail::destroyByRemove;
        }
        void replaceElement(std::invocable<Element&, Renderer const&> auto&& fn)
        {
            fn(*this, Renderer{.type = RendererType::Replace});
        }
        auto replaceElement(HtmlElement const& element)
        {
            replaceElementImpl(element);
            return shared_from_base<Element>();
        }
        auto emplaceElement(HtmlElement const& element)
        {
            if (!element_.isUndefined())
                throw std::runtime_error("Element is not empty, cannot emplace");

            element_ = createElement(element);
            setup(element);
            if (deferredSetup_)
                deferredSetup_(element);
            return shared_from_base<Element>();
        }
        auto emplaceElement(std::invocable<Element&, Renderer const&> auto&& fn)
        {
            fn(*this, Renderer{.type = RendererType::Emplace});
            return shared_from_base<Element>();
        }

        void setTextContent(std::string_view text)
        {
            if (isFragment_)
                appendElement(HtmlElement{"", &TextElementBridge, Attribute{text, {}}});
            else
                Browser::setTextContent(element_, text);
        }

        void appendElements(
            std::vector<std::function<std::shared_ptr<Element>(Element&, Renderer const&)>> const& elements,
            Renderer const& renderer = {.type = RendererType::Append})
        {
            for (auto const& element : elements)
                element(*this, renderer);
        }

        auto insert(iterator where, HtmlElement const& element)
        {
            if (where == end())
                return appendElement(element);
            auto elem = makeElement(element);
            element_.call<Nui::val>("insertBefore", elem->element_, (*where)->element_);
            if (elem->deferredSetup_)
                elem->deferredSetup_(element);
            return *children_.insert(where, std::move(elem));
        }

        /**
         * @brief Relies on weak_from_this and cannot be used from the constructor
         */
        void setup(HtmlElement const& element)
        {
            isFragment_ = element.bridge()->isFragment;

            std::vector<std::function<void()>> eventClearers;
            eventClearers.reserve(element.attributes().size());
            std::vector<std::size_t> deferredIndices;

            for (std::size_t i = 0; i != element.attributes().size(); ++i)
            {
                auto const& attribute = element.attributes()[i];

                if (attribute.defer())
                {
                    deferredIndices.push_back(i);
                    continue;
                }
                if (attribute.isRegular())
                    attribute.setOn(*this);

                if (auto clear = attribute.createEvent(weak_from_base<Element>()); clear)
                    eventClearers.push_back(std::move(clear));
            }
            if (!eventClearers.empty())
            {
                eventClearers.shrink_to_fit();
                unsetup_ = [eventClearers = std::move(eventClearers)]() {
                    for (auto const& clear : eventClearers)
                        clear();
                };
            }
            else
            {
                unsetup_ = []() {};
            }

            if (!deferredIndices.empty())
            {
                deferredSetup_ = [this, deferredIndices = std::move(deferredIndices)](HtmlElement const& element) {
                    std::vector<std::function<void()>> eventClearers;
                    eventClearers.reserve(deferredIndices.size());

                    for (auto index : deferredIndices)
                    {
                        auto const& attribute = element.attributes()[index];

                        if (attribute.isRegular())
                            attribute.setOn(*this);

                        if (auto clear = attribute.createEvent(weak_from_base<Element>()); clear)
                            eventClearers.push_back(std::move(clear));
                    }
                    if (!eventClearers.empty())
                    {
                        eventClearers.shrink_to_fit();
                        unsetup_ = [unsetup1 = std::move(unsetup_), eventClearers = std::move(eventClearers)]() {
                            unsetup1();
                            for (auto const& clear : eventClearers)
                                clear();
                        };
                    }
                };
            }
        }

        auto insert(std::size_t where, HtmlElement const& element)
        {
            if (where >= children_.size())
                return appendElement(element);
            return insert(begin() + static_cast<decltype(children_)::difference_type>(where), element);
        }

        auto& operator[](std::size_t index)
        {
            return children_[index];
        }
        auto const& operator[](std::size_t index) const
        {
            return children_[index];
        }

        auto erase(iterator where)
        {
            return children_.erase(where);
        }
        auto erase(iterator first, iterator last)
        {
            if (first == begin() && last == end())
            {
                clearChildren();
                return end();
            }
            return children_.erase(first, last);
        }

        /// Moves a child and its node, nothing is rendered.
        /// @param to The index of the child after the move.
        void moveChild(std::size_t from, std::size_t to)
        {
            const auto at = [this](std::size_t index) {
                return children_.begin() + static_cast<collection_type::difference_type>(index);
            };
            if (from < to)
                std::rotate(at(from), at(from + 1), at(to + 1));
            else
                std::rotate(at(to), at(from), at(from + 1));
            Browser::moveBefore(
                element_,
                children_[to]->element_,
                to + 1 < children_.size() ? children_[to + 1]->element_ : Nui::val::null());
        }

        /// @return The places of stabilized elements. Those are in the page until the result is destroyed, a renderer
        /// that holds it until the new children are rendered can show them again without taking them out.
        collection_type clearChildren()
        {
            const auto isStabilized = [](auto const& child) {
                return child->destroy_ == Detail::removeStabilized;
            };
            // Almost always. Collecting nothing below can be measured when many small parts are rendered again.
            if (std::none_of(children_.begin(), children_.end(), isStabilized))
            {
                destroyChildren();
                return {};
            }
            collection_type stabilized;
            std::copy_if(children_.begin(), children_.end(), std::back_inserter(stabilized), isStabilized);
            std::erase_if(children_, isStabilized);
            destroyChildren();
            return stabilized;
        }

        /// @brief Sets the event that renders the children, it is removed together with this element.
        void setChildrenEvent(EventContext::EventIdType eventId)
        {
            childrenEvent_ = eventId;
        }

        /// @brief Adds an event that renders the children, it is removed together with this element.
        void addChildrenEvent(EventContext const& context, EventContext::EventIdType eventId)
        {
            Nui::Detail::assertUsableInRenderedPart(context);
            if (context == globalEventContext && childrenEvent_ == EventContext::invalidEventId)
            {
                childrenEvent_ = eventId;
                return;
            }
            // Too rare for a member that makes every element larger.
            unsetup_ = [removeOthers = std::move(unsetup_), context = context, eventId]() mutable {
                if (removeOthers)
                    removeOthers();
                context.removeEvent(eventId);
            };
        }

        bool hasChildren() const
        {
            return !children_.empty();
        }

        std::size_t childCount() const
        {
            return children_.size();
        }

        std::string tagName() const
        {
            return element_["tagName"].as<std::string>();
        }

      private:
        void destroyChildren()
        {
            if (hasOnlyNodesOfChildren())
            {
                element_.call<void>("replaceChildren");
                dropChildren();
            }
            else
                children_.clear();
        }

        bool hasOnlyNodesOfChildren() const
        {
            // Asking for the number of nodes takes longer than removing a few of them.
            constexpr std::size_t fewChildren = 4;
            return !isFragment_ && children_.size() > fewChildren &&
                element_["childNodes"]["length"].as<std::size_t>() == children_.size();
        }

        /// Destroys the children, but leaves their nodes in the node of this element. Nodes of stabilized elements are
        /// used again, they would keep the node of this element alive.
        void dropChildren()
        {
            for (auto const& child : children_)
            {
                if (child->destroy_ != Detail::removeStabilized)
                    child->destroy_ = Detail::doNotDestroy;
            }
            children_.clear();
        }

        void clearEvents()
        {
            if (unsetup_)
                unsetup_();
            unsetup_ = {};

            if (childrenEvent_ != EventContext::invalidEventId)
                globalEventContext.removeEvent(childrenEvent_);
            childrenEvent_ = EventContext::invalidEventId;
        }

        void replaceElementImpl(HtmlElement const& element)
        {
#ifndef NDEBUG
            if (element_.isUndefined())
                throw std::runtime_error("Element is undefined");
#endif

            auto replacement = createElement(element);
            // Same order as in the destructor, because of blur handlers.
            element_.call<Nui::val>("replaceWith", replacement);
            dropChildren();
            clearEvents();
            element_ = std::move(replacement);
            // The replaced node may have belonged to a stabilized element, this one does not.
            destroy_ = Detail::destroyByRemove;
            // setup only sets it when the new element has deferred attributes too.
            deferredSetup_ = {};
            setup(element);
            if (deferredSetup_)
                deferredSetup_(element);
        }

      private:
        using destroy_fn = void (*)(Nui::val&);
        destroy_fn destroy_ = Detail::destroyByRemove;
        collection_type children_;
        std::function<void()> unsetup_;
        std::function<void(HtmlElement const& element)> deferredSetup_;
        EventContext::EventIdType childrenEvent_{EventContext::invalidEventId};
        bool isFragment_{false};
    };

    inline std::shared_ptr<Element> makeStandaloneElement(std::invocable<Element&, Renderer const&> auto&& fn)
    {
        const Nui::Detail::RenderedContextScope scope{globalEventContext};
        auto elem = std::make_shared<Element>();
        fn(*elem, Renderer{.type = RendererType::Emplace});
        return elem;
    }
}

#include <nui/frontend/elements/impl/html_element.tpp>
#include <nui/frontend/elements/impl/range_renderer.tpp>