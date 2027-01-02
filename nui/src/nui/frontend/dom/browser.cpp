#include <nui/frontend/dom/browser.hpp>

#include <emscripten.h>
#include <emscripten/em_js.h>

#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <utility>

namespace
{
    using FunctionForJs = std::function<void(Nui::val)>;

    /// What pointers and sizes are passed as, a JS number in every build. With 64 bit memory they would be a BigInt.
    using JsNumber = std::conditional_t<sizeof(void*) == sizeof(std::uint32_t), std::uint32_t, double>;

    JsNumber toNumber(void const* pointer)
    {
        return static_cast<JsNumber>(reinterpret_cast<std::uintptr_t>(pointer));
    }

    template <typename T>
    T* toPointer(JsNumber number)
    {
        return reinterpret_cast<T*>(static_cast<std::uintptr_t>(number));
    }

    JsNumber toNumber(std::size_t size)
    {
        return static_cast<JsNumber>(size);
    }

    JsNumber toNumber(Nui::val const& value)
    {
        return toNumber(value.as_handle());
    }

    Nui::val takeHandle(JsNumber handle)
    {
        return Nui::val::take_ownership(toPointer<std::remove_pointer_t<emscripten::EM_VAL>>(handle));
    }
}

extern "C" {
    EMSCRIPTEN_KEEPALIVE void nuiCallFunction(JsNumber function, JsNumber argument)
    {
        (*toPointer<FunctionForJs>(function))(takeHandle(argument));
    }
    EMSCRIPTEN_KEEPALIVE void nuiDeleteFunction(JsNumber function)
    {
        delete toPointer<FunctionForJs>(function);
    }
}

// clang-format off
EM_JS_DEPS(nuiBrowser, "$Emval,$UTF8ToString");

EM_JS(JsNumber, nuiMakeFunction, (JsNumber pointer), {
    const result = (argument) => _nuiCallFunction(pointer, Emval.toHandle(argument));
    if (globalThis.FinalizationRegistry) {
        if (!nuiMakeFunction.registry)
            nuiMakeFunction.registry = new FinalizationRegistry((unused) => _nuiDeleteFunction(unused));
        nuiMakeFunction.registry.register(result, pointer);
    }
    return Emval.toHandle(result);
});

EM_JS(JsNumber, nuiCreateElement, (JsNumber name), {
    return Emval.toHandle(document.createElement(UTF8ToString(name)));
});

EM_JS(void, nuiAppendChild, (JsNumber parent, JsNumber child), {
    Emval.toValue(parent).appendChild(Emval.toValue(child));
});

EM_JS(void, nuiMoveBefore, (JsNumber parent, JsNumber child, JsNumber next), {
    const node = Emval.toValue(parent);
    node[node.moveBefore ? 'moveBefore' : 'insertBefore'](Emval.toValue(child), Emval.toValue(next));
});

EM_JS(void, nuiReplacePlaceholder, (JsNumber placeholderHandle, JsNumber nodeHandle), {
    const placeholder = Emval.toValue(placeholderHandle);
    const node = Emval.toValue(nodeHandle);
    const parent = placeholder.parentNode;
    if (!parent)
        return;
    if (placeholder.previousSibling !== node) {
        // moveBefore throws when the node is not in the same document.
        const canMove = parent.moveBefore && placeholder.getRootNode() === node.getRootNode();
        parent[canMove ? 'moveBefore' : 'insertBefore'](node, placeholder);
    }
    placeholder.remove();
});

EM_JS(void, nuiSetAttribute, (JsNumber element, JsNumber name, JsNumber nameSize, JsNumber value, JsNumber valueSize), {
    Emval.toValue(element).setAttribute(UTF8ToString(name, nameSize, true), UTF8ToString(value, valueSize, true));
});

EM_JS(void, nuiRemoveAttribute, (JsNumber element, JsNumber name, JsNumber nameSize), {
    Emval.toValue(element).removeAttribute(UTF8ToString(name, nameSize, true));
});

EM_JS(void, nuiSetProperty, (JsNumber element, JsNumber name, JsNumber nameSize, JsNumber value), {
    Emval.toValue(element)[UTF8ToString(name, nameSize, true)] = Emval.toValue(value);
});

EM_JS(bool, nuiRememberProperty, (JsNumber element, JsNumber name, JsNumber nameSize), {
    const target = Emval.toValue(element);
    const key = UTF8ToString(name, nameSize, true);
    if (!target.nuiRemembered)
        target.nuiRemembered = new Map();
    if (target.nuiRemembered.has(key))
        return false;
    target.nuiRemembered.set(key, { value: target[key], hadAttribute: target.hasAttribute(key) });
    return true;
});

EM_JS(void, nuiRestoreProperty, (JsNumber element, JsNumber name, JsNumber nameSize), {
    const target = Emval.toValue(element);
    const key = UTF8ToString(name, nameSize, true);
    const remembered = target.nuiRemembered.get(key);
    // Only does something for properties that were added to the element, the ones every element has stay.
    delete target[key];

    const current = target[key];
    if (!remembered.hadAttribute)
        target.removeAttribute(key);
    // Most properties follow their attribute and are done.
    if (target[key] !== current)
        return;

    // The user can change value and checked, so they go back to defaultValue and defaultChecked like in a form reset.
    const initial = "default" + key.charAt(0).toUpperCase() + key.slice(1);
    const value = initial in target ? target[initial] : remembered.value;
    if (current !== value)
        target[key] = value;
});

EM_JS(void, nuiSetTextContent, (JsNumber element, JsNumber text, JsNumber textSize), {
    Emval.toValue(element).textContent = UTF8ToString(text, textSize, true);
});
// clang-format on

namespace Nui::Dom::Browser
{
    // #####################################################################################################################
    Nui::val const& document()
    {
        static auto const document = Nui::val::global("document");
        return document;
    }
    //---------------------------------------------------------------------------------------------------------------------
    Nui::val makeFunction(std::function<void(Nui::val)> function)
    {
        return takeHandle(nuiMakeFunction(toNumber(new FunctionForJs{std::move(function)})));
    }
    //---------------------------------------------------------------------------------------------------------------------
    Nui::val createElement(char const* name)
    {
        return takeHandle(nuiCreateElement(toNumber(name)));
    }
    //---------------------------------------------------------------------------------------------------------------------
    void appendChild(Nui::val const& parent, Nui::val const& child)
    {
        nuiAppendChild(toNumber(parent), toNumber(child));
    }
    //---------------------------------------------------------------------------------------------------------------------
    void moveBefore(Nui::val const& parent, Nui::val const& child, Nui::val const& next)
    {
        nuiMoveBefore(toNumber(parent), toNumber(child), toNumber(next));
    }
    //---------------------------------------------------------------------------------------------------------------------
    void replacePlaceholder(Nui::val const& placeholder, Nui::val const& node)
    {
        nuiReplacePlaceholder(toNumber(placeholder), toNumber(node));
    }
    //---------------------------------------------------------------------------------------------------------------------
    void setAttribute(Nui::val const& element, std::string_view name, std::string_view value)
    {
        nuiSetAttribute(
            toNumber(element),
            toNumber(name.data()),
            toNumber(name.size()),
            toNumber(value.data()),
            toNumber(value.size()));
    }
    //---------------------------------------------------------------------------------------------------------------------
    void removeAttribute(Nui::val const& element, std::string_view name)
    {
        nuiRemoveAttribute(toNumber(element), toNumber(name.data()), toNumber(name.size()));
    }
    //---------------------------------------------------------------------------------------------------------------------
    void setProperty(Nui::val const& element, std::string_view name, Nui::val const& value)
    {
        nuiSetProperty(toNumber(element), toNumber(name.data()), toNumber(name.size()), toNumber(value));
    }
    //---------------------------------------------------------------------------------------------------------------------
    bool rememberProperty(Nui::val const& element, std::string_view name)
    {
        return nuiRememberProperty(toNumber(element), toNumber(name.data()), toNumber(name.size()));
    }
    //---------------------------------------------------------------------------------------------------------------------
    void restoreProperty(Nui::val const& element, std::string_view name)
    {
        nuiRestoreProperty(toNumber(element), toNumber(name.data()), toNumber(name.size()));
    }
    //---------------------------------------------------------------------------------------------------------------------
    void setTextContent(Nui::val const& element, std::string_view text)
    {
        nuiSetTextContent(toNumber(element), toNumber(text.data()), toNumber(text.size()));
    }
    // #####################################################################################################################
}
