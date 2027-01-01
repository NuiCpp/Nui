#pragma once

#include <nui/frontend/dom/browser.hpp>
#include <nui/frontend/val.hpp>

#include <type_traits>
#include <cstddef>

namespace Nui
{
    class HtmlElement;

    namespace Materializers
    {
        /// Creates new actual element and makes it a child of the given parent.
        inline auto appendMaterialize(auto& parent, auto const& htmlElement)
        {
            return parent.appendElement(htmlElement);
        }
        /// Inserts new element at the given position of the given parent.
        inline auto insertMaterialize(std::size_t where, auto& parent, auto const& htmlElement)
        {
            return parent.insert(where, htmlElement);
        }
        /// Replaces the given element with the new one.
        inline auto replaceMaterialize(auto& element, auto const& htmlElement)
        {
            return element.replaceElement(htmlElement);
        }
        /// Replaces the given element with the new one.
        inline auto emplaceMaterialize(auto& element, auto const& htmlElement)
        {
            return element.emplaceElement(htmlElement);
        }
        /// Used for elements that dont have a direct parent.
        inline auto inplaceMaterialize(auto& element, auto const&)
        {
            return element.template shared_from_base<std::decay_t<decltype(element)>>();
        }
    }

    enum class RendererType
    {
        Append,
        Insert,
        Replace,
        Inplace,
        Emplace
    };
    struct Renderer
    {
        RendererType type{RendererType::Append};
        std::size_t metadata{0};
        /// For the rows of a range and the elements before and after them.
        bool isInRange{false};
    };
    auto renderElement(Renderer const& gen, auto& element, auto const& htmlElement)
    {
        switch (gen.type)
        {
            case RendererType::Append:
                return Materializers::appendMaterialize(element, htmlElement);
            case RendererType::Insert:
                return Materializers::insertMaterialize(gen.metadata, element, htmlElement);
            case RendererType::Replace:
                return Materializers::replaceMaterialize(element, htmlElement);
            case RendererType::Inplace:
                return Materializers::inplaceMaterialize(element, htmlElement);
            case RendererType::Emplace:
                return Materializers::emplaceMaterialize(element, htmlElement);
        }
    };
}