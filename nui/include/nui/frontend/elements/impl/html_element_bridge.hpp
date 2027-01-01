#pragma once

#include <nui/frontend/val.hpp>

namespace Nui
{
    namespace Dom
    {
        class ChildlessElement;
    }
    class HtmlElement;

    struct HtmlElementBridge
    {
        Nui::val (*createElement)(HtmlElement const& element);
        /// The children are not in the node of the element, but before it in the same parent.
        bool isFragment{false};
    };
}