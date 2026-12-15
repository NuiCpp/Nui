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

        static std::mutex& closeHooksGuard();
        /**
         * @brief Windows with hooked close requests by NSWindow.
         */
        static std::unordered_map<id, MacOsImplementation*>& closeHooks();
        static BOOL windowShouldClose(id delegate, SEL selector, id window);
        static NSUInteger applicationShouldTerminate(id delegate, SEL selector, id application);
    };
    //---------------------------------------------------------------------------------------------------------------------
    Window::MacOsImplementation::~MacOsImplementation()
    {
        if (hookedWindow == nullptr)
            return;
        std::scoped_lock lock{closeHooksGuard()};
        closeHooks().erase(hookedWindow);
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
    std::unordered_map<id, Window::MacOsImplementation*>& Window::MacOsImplementation::closeHooks()
    {
        static std::unordered_map<id, MacOsImplementation*> hooks;
        return hooks;
    }
    //---------------------------------------------------------------------------------------------------------------------
    BOOL Window::MacOsImplementation::windowShouldClose(id, SEL, id window)
    {
        MacOsImplementation* implementation = nullptr;
        {
            std::scoped_lock lock{closeHooksGuard()};
            const auto hook = closeHooks().find(window);
            if (hook != closeHooks().end())
                implementation = hook->second;
        }
        if (implementation == nullptr)
            return YES;
        return implementation->allowsClose() ? YES : NO;
    }
    //---------------------------------------------------------------------------------------------------------------------
    NSUInteger Window::MacOsImplementation::applicationShouldTerminate(id, SEL, id)
    {
        constexpr NSUInteger terminateCancel = 0u;
        constexpr NSUInteger terminateNow = 1u;
        std::vector<MacOsImplementation*> implementations;
        {
            std::scoped_lock lock{closeHooksGuard()};
            for (auto const& hook : closeHooks())
                implementations.push_back(hook.second);
        }
        // A quit closes every window or none.
        const auto allowed = std::ranges::all_of(implementations, [](MacOsImplementation* implementation) {
            return implementation->allowsClose();
        });
        return allowed ? terminateNow : terminateCancel;
    }
    //---------------------------------------------------------------------------------------------------------------------
    void Window::MacOsImplementation::hookCloseRequests()
    {
        using namespace Nui::MacOs;

        const auto addMethod = [](id object, char const* selector, IMP implementation, char const* types) {
            const auto objectClass = object_getClass(object);
            const auto selectorName = sel_registerName(selector);
            if (class_addMethod(objectClass, selectorName, implementation, types))
                return;
            // Added for an earlier window.
            if (method_getImplementation(class_getInstanceMethod(objectClass, selectorName)) != implementation)
                throw std::runtime_error(std::string{"The webview delegate already implements "} + selector);
        };

        auto nativeWindow = view->window();
        if (!nativeWindow.has_value())
            throw std::runtime_error("Could not get native window for the close request hook!");
        const auto window = static_cast<id>(nativeWindow.value());
        const auto windowDelegate = msg_send<id>(window, "delegate"_sel);
        if (windowDelegate == nullptr)
            throw std::runtime_error("The native window has no delegate for the close request hook!");
        addMethod(windowDelegate, "windowShouldClose:", reinterpret_cast<IMP>(&windowShouldClose), "c@:@");

        // Dock Quit and logout. Cmd+Q is the menu's performClose:, which asks windowShouldClose:.
        const auto application = msg_send<id>("NSApplication"_cls, "sharedApplication"_sel);
        const auto applicationDelegate = msg_send<id>(application, "delegate"_sel);
        if (applicationDelegate != nullptr &&
            std::string_view{class_getName(object_getClass(applicationDelegate))} == "WebviewAppDelegate")
        {
            addMethod(
                applicationDelegate,
                "applicationShouldTerminate:",
                reinterpret_cast<IMP>(&applicationShouldTerminate),
                "Q@:@");
        }

        std::scoped_lock lock{closeHooksGuard()};
        closeHooks()[window] = this;
        hookedWindow = window;
    }
    // #####################################################################################################################
}
