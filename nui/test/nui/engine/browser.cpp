#include <nui/frontend/dom/browser.hpp>

#include <utility>

namespace Nui::Dom::Browser
{
    Nui::val const& document()
    {
        // Every test has a document of its own.
        static Nui::val document;
        document = Nui::val::global("document");
        return document;
    }

    Nui::val makeFunction(std::function<void(Nui::val)> function)
    {
        return Nui::val{std::move(function)};
    }
}
