#include <nui/frontend/dom/browser.hpp>

namespace Nui::Dom::Browser
{
    // #####################################################################################################################
    Nui::val const& document()
    {
        static auto const document = Nui::val::global("document");
        return document;
    }
    // #####################################################################################################################
}
