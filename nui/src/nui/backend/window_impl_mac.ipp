namespace Nui
{
    // #####################################################################################################################
    struct Window::MacOsImplementation : public Window::Implementation
    {
        HostNameMappingInfo hostNameMappingInfo;
        /**
         * @brief The NSWindow while its close requests are hooked.
         */
        id hookedWindow;

        void registerSchemeHandlers(WindowOptions const& options) override;
        void hookCloseRequests() override;

        MacOsImplementation()
            : Implementation{}
            , hostNameMappingInfo{}
            , hookedWindow{nullptr}
        {}
        ~MacOsImplementation() override;

        struct CloseHook
        {
            /**
             * @brief Tells the entry apart from one of a later window that got the same NSWindow address.
             */
            MacOsImplementation const* owner;
            std::weak_ptr<MacOsImplementation> implementation;
        };

        static std::mutex& closeHooksGuard();
        /**
         * @brief Windows with hooked close requests by NSWindow.
         */
        static std::unordered_map<id, CloseHook>& closeHooks();
        /**
         * @brief NSApplication's own terminate:, called once every window allowed the quit.
         */
        static IMP& originalTerminate();
        static BOOL windowShouldClose(id delegate, SEL selector, id window);
        /**
         * @brief Replaces NSApplication's terminate: (Dock Quit, logout), independent of the application delegate.
         */
        static void terminate(id application, SEL selector, id sender);
    };
    //---------------------------------------------------------------------------------------------------------------------
    Window::MacOsImplementation::~MacOsImplementation()
    {
        if (hookedWindow == nullptr)
            return;
        std::scoped_lock lock{closeHooksGuard()};
        const auto hook = closeHooks().find(hookedWindow);
        if (hook != closeHooks().end() && hook->second.owner == this)
            closeHooks().erase(hook);
    }
    //---------------------------------------------------------------------------------------------------------------------
    void Window::MacOsImplementation::registerSchemeHandlers(WindowOptions const& /*options*/)
    {
        // Done in intialization of the webview
    }
    //---------------------------------------------------------------------------------------------------------------------
    std::mutex& Window::MacOsImplementation::closeHooksGuard()
    {
        static std::mutex guard;
        return guard;
    }
    //---------------------------------------------------------------------------------------------------------------------
    std::unordered_map<id, Window::MacOsImplementation::CloseHook>& Window::MacOsImplementation::closeHooks()
    {
        static std::unordered_map<id, CloseHook> hooks;
        return hooks;
    }
    //---------------------------------------------------------------------------------------------------------------------
    IMP& Window::MacOsImplementation::originalTerminate()
    {
        static IMP original = nullptr;
        return original;
    }
    //---------------------------------------------------------------------------------------------------------------------
    BOOL Window::MacOsImplementation::windowShouldClose(id, SEL, id window)
    {
        std::shared_ptr<MacOsImplementation> implementation;
        {
            std::scoped_lock lock{closeHooksGuard()};
            const auto hook = closeHooks().find(window);
            if (hook != closeHooks().end())
                implementation = hook->second.implementation.lock();
        }
        if (!implementation)
            return YES;
        return implementation->allowsClose() ? YES : NO;
    }
    //---------------------------------------------------------------------------------------------------------------------
    void Window::MacOsImplementation::terminate(id application, SEL selector, id sender)
    {
        // Kept alive while the handlers are asked, a handler may destroy another window.
        std::vector<std::shared_ptr<MacOsImplementation>> implementations;
        {
            std::scoped_lock lock{closeHooksGuard()};
            for (auto const& hook : closeHooks())
            {
                if (auto implementation = hook.second.implementation.lock())
                    implementations.push_back(std::move(implementation));
            }
        }
        // A quit closes every window or none. The fork forgets a window in windowWillClose:, closed ones are not asked.
        const auto allowed = std::ranges::all_of(implementations, [](auto const& implementation) {
            if (!implementation->view || !implementation->view->window().has_value())
                return true;
            return implementation->allowsClose();
        });
        if (!allowed)
            return;
        reinterpret_cast<void (*)(id, SEL, id)>(originalTerminate())(application, selector, sender);
    }
    //---------------------------------------------------------------------------------------------------------------------
    void Window::MacOsImplementation::hookCloseRequests()
    {
        using namespace Nui::MacOs;

        auto nativeWindow = view->window();
        if (!nativeWindow.has_value())
            throw std::runtime_error("Could not get native window for the close request hook!");
        const auto window = static_cast<id>(nativeWindow.value());
        const auto windowDelegate = msg_send<id>(window, "delegate"_sel);
        if (windowDelegate == nullptr)
            throw std::runtime_error("The native window has no delegate for the close request hook!");
        const auto delegateClass = object_getClass(windowDelegate);
        const auto shouldClose = sel_registerName("windowShouldClose:");
        const auto shouldCloseImplementation = reinterpret_cast<IMP>(&windowShouldClose);
        // Fails when added for an earlier window already.
        if (!class_addMethod(delegateClass, shouldClose, shouldCloseImplementation, "c@:@") &&
            method_getImplementation(class_getInstanceMethod(delegateClass, shouldClose)) != shouldCloseImplementation)
        {
            throw std::runtime_error(
                fmt::format(
                    "The webview delegate {} already implements windowShouldClose:", class_getName(delegateClass)));
        }

        // Cmd+Q in Nui's menu is performClose:, which asks windowShouldClose:. Dock Quit and logout call terminate:.
        static std::once_flag terminateHooked;
        std::call_once(terminateHooked, []() {
            const auto application = msg_send<id>("NSApplication"_cls, "sharedApplication"_sel);
            const auto terminateMethod = class_getInstanceMethod(object_getClass(application), "terminate:"_sel);
            originalTerminate() = method_setImplementation(terminateMethod, reinterpret_cast<IMP>(&terminate));
        });

        std::scoped_lock lock{closeHooksGuard()};
        closeHooks()[window] = CloseHook{.owner = this, .implementation = weak_from_base<MacOsImplementation>()};
        hookedWindow = window;
    }
    // #####################################################################################################################
}
