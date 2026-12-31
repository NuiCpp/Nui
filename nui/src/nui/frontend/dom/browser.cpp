#include <nui/frontend/dom/browser.hpp>

#include <emscripten.h>
#include <emscripten/em_js.h>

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
EM_JS_DEPS(nuiBrowser, "$Emval");

EM_JS(JsNumber, nuiMakeFunction, (JsNumber pointer), {
    const result = (argument) => _nuiCallFunction(pointer, Emval.toHandle(argument));
    if (globalThis.FinalizationRegistry) {
        if (!nuiMakeFunction.registry)
            nuiMakeFunction.registry = new FinalizationRegistry((unused) => _nuiDeleteFunction(unused));
        nuiMakeFunction.registry.register(result, pointer);
    }
    return Emval.toHandle(result);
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
    // #####################################################################################################################
}
