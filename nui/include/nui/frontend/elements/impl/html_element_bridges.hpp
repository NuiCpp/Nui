#pragma once

#include <nui/frontend/dom/browser.hpp>
#include <nui/frontend/dom/childless_element.hpp>
#include <nui/frontend/elements/impl/html_element.hpp>

namespace Nui
{
    constexpr auto RegularHtmlElementBridge = HtmlElementBridge{
        .createElement =
            +[](HtmlElement const& element) {
                return Dom::Browser::createElement(element.name());
            },
    };

    constexpr auto SvgElementBridge = HtmlElementBridge{
        .createElement =
            +[](HtmlElement const& element) {
                return Dom::Browser::document().call<Nui::val>(
                    "createElementNS", Nui::val{std::string{"http://www.w3.org/2000/svg"}}, Nui::val{element.name()});
            },
    };

    constexpr auto TextElementBridge = HtmlElementBridge{
        .createElement =
            +[](HtmlElement const& element) {
                return Dom::Browser::document().call<Nui::val>(
                    "createTextNode", Nui::val{element.attributes()[0].stringData()});
            },
    };

    /// A comment marks the place. An empty text node could be removed by normalize() and would count as slot content.
    constexpr auto FragmentElementBridge = HtmlElementBridge{
        .createElement =
            +[](HtmlElement const&) {
                return Dom::Browser::document().call<Nui::val>("createComment", Nui::val{std::string{}});
            },
        .isFragment = true,
    };

    constexpr auto CommentElementBridge = HtmlElementBridge{
        .createElement =
            +[](HtmlElement const& element) {
                return Dom::Browser::document().call<Nui::val>(
                    "createComment", Nui::val{element.attributes()[0].stringData()});
            },
    };
}