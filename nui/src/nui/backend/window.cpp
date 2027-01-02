#include <nui/window.hpp>

#include <nui/backend/filesystem/special_paths.hpp>
#include <nui/backend/filesystem/file_dialog.hpp>
#include <nui/utility/scope_exit.hpp>
#include <nui/utility/utf.hpp>
#include <nui/screen.hpp>
#include "load_file.hpp"
#include "rpc_message.hpp"
#include "mime_type.hpp"
#include "close_handler.hpp"

#include <webview/webview.h>
#include <roar/mime_type.hpp>
#include <fmt/format.h>
#include <nlohmann/json.hpp>
#include <boost/asio/any_io_executor.hpp>
#include <boost/asio/thread_pool.hpp>
#include <boost/asio/post.hpp>

#if defined(__APPLE__)
#    include <objc/objc-runtime.h>
#    include <objc/NSObjCRuntime.h>
#    include <CoreGraphics/CoreGraphics.h>
#    include <pthread.h>
#elif __linux__
#    include <gtk/gtk.h>
#    include <libsoup/soup.h>
#elif defined(_WIN32)
#    if defined(_MSC_VER) && defined(__clang__)
#        pragma clang diagnostic push
#        pragma clang diagnostic ignored "-Wlanguage-extension-token"
#    endif
#endif

#include <algorithm>
#include <random>
#include <unordered_map>
#include <fstream>
#include <filesystem>
#include <iostream>
#include <vector>
#include <memory>
#include <string>
#include <mutex>
#include <functional>
#include <list>
#include <array>
#include <string>
#include <iostream>

#ifndef _WIN32
namespace Nui
{
    struct HostNameMappingInfo
    {
        std::unordered_map<std::string, std::filesystem::path> hostNameToFolderMapping{};
        std::size_t hostNameMappingMax{0};
    };

    CustomSchemeResponse
    folderMappingResponseFromRequest(CustomSchemeRequest const& req, HostNameMappingInfo const& hostNameMappingInfo)
    {
        using namespace std::string_literals;

        const auto maybeUrl = req.parseUrl();
        if (!maybeUrl)
            return CustomSchemeResponse{.statusCode = 500, .body = "Could not parse url"};

        const auto& url = *maybeUrl;
        const auto hostName = url.hostAsString();

        auto it = hostNameMappingInfo.hostNameToFolderMapping.find(hostName);
        if (it == hostNameMappingInfo.hostNameToFolderMapping.end())
            return CustomSchemeResponse{.statusCode = 404, .body = "Host name not found for mapping"};

        const auto path = url.pathAsString();
        const auto filePath = it->second / std::string{path.data() + 1, path.size() - 1};
        const auto maybeMime = Detail::mimeTypeOfExtension(filePath.extension().string());
        const auto mime = maybeMime ? *maybeMime : "application/octet-stream";

        const auto body = loadFile(filePath);

        return CustomSchemeResponse{
            .statusCode = body ? 200 : 404,
            .reasonPhrase = body ? "OK" : "Not Found",
            .headers =
                {
                    {"Access-Control-Allow-Origin"s, "*"s},
                    {"Access-Control-Allow-Methods"s, "GET, POST, PUT, DELETE, OPTIONS"s},
                    {"Access-Control-Allow-Headers"s, "*"s},
                    {"Content-Type"s, body ? mime : "text/plain"s},
                },
            .body = body ? *body : "File not found",
        };
    }
}
#endif

#ifdef __APPLE__
#    include "mac_webview_config_from_window_options.ipp"
#    include "mac_main_menu.ipp"
#    include "mac_helpers/main_thread.hpp"
#elif defined(_WIN32)
#    include <webview2_environment_options.hpp>
#    ifndef _MSC_VER
#        include <webview2_iids.h>
#    endif
#    include <wrl/event.h>
#    include <commctrl.h>
#    include "environment_options_from_window_options.ipp"
constexpr static auto wakeUpMessage = WM_APP + 1;
#endif

using namespace std::string_literals;

// #####################################################################################################################
namespace Nui
{
    struct Window::Implementation : public std::enable_shared_from_this<Implementation>
    {
        std::recursive_mutex viewGuard;
        boost::asio::thread_pool pool;
        std::unique_ptr<webview::webview> view;
        std::vector<std::filesystem::path> cleanupFiles;
        std::unordered_map<std::string, std::function<void(nlohmann::json const&)>> callbacks;
        std::int32_t width;
        std::int32_t height;
        std::function<void(std::string_view)> onRpcError;
        std::function<void()> onRpcAliveMessage;
        bool isRunning{false};
        std::mutex closeGuard;
        std::function<bool()> onCloseRequested;

        virtual void registerSchemeHandlers(WindowOptions const& options) = 0;

        /**
         * @brief Connects the platform's close request of the window to allowsClose().
         */
        virtual void hookCloseRequests() = 0;

        /**
         * @brief Asks the close handler, on the thread of run().
         */
        bool allowsClose()
        {
            std::function<bool()> handler;
            {
                std::scoped_lock lock{closeGuard};
                handler = onCloseRequested;
            }
            return !handler || Detail::callCloseHandler(handler);
        }

        Implementation()
            : viewGuard{}
            , pool{4}
            , view{}
            , cleanupFiles{}
            , callbacks{}
            , width{0}
            , height{0}
            , onRpcError{}
            , onRpcAliveMessage{}
            , closeGuard{}
            , onCloseRequested{}
        {}
        virtual ~Implementation()
        {
            // Destroying the view runs the event loop, the page may still post messages. They are dropped, because the
            // members the original hook uses are destroyed before the view.
            if (view)
            {
                view->install_message_hook([](std::string const&) {
                    return false;
                });
            }
#ifndef __APPLE__
            // Not on macOS: the view's destructor runs the event loop anyway, and stopping a nested NSApplication run
            // can stop the loop of another window as well.
            if (view && !isRunning)
            {
                view->terminate();
                view->run();
            }
#endif
            pool.stop();
            pool.join();
        }

        /**
         * @brief Runs the function on the thread of run(). Can be called from any thread.
         */
        void dispatchToLoop(std::function<void()> func)
        {
#ifdef __APPLE__
            MacOs::runOnMainThread(std::move(func));
#else
            view->dispatch(std::move(func));
#endif
        }

        void initialize(bool debug, std::function<void*(void*)> onConfigure)
        {
            view = std::make_unique<webview::webview>(debug, nullptr, std::move(onConfigure));
        }

        template <class Derived>
        std::shared_ptr<Derived> shared_from_base()
        {
            return std::static_pointer_cast<Derived>(shared_from_this());
        }
        template <class Derived>
        std::weak_ptr<Derived> weak_from_base()
        {
            return std::weak_ptr<Derived>(shared_from_base<Derived>());
        }
    };
}
// #####################################################################################################################

#ifdef __APPLE__
#    include "window_impl_mac.ipp"
#elif defined(__linux__)
#    include "window_impl_linux.ipp"
#elif defined(_WIN32)
#    include "window_impl_win.ipp"
#endif

namespace Nui
{
    // #####################################################################################################################
    std::optional<Url> CustomSchemeRequest::parseUrl() const
    {
        auto res = Url::fromString(uri);
        if (!res)
            return std::nullopt;
        return res.value();
    }
    // #####################################################################################################################
    Window::Window()
        : Window{WindowOptions{}}
    {}
    //---------------------------------------------------------------------------------------------------------------------
    Window::Window(std::string const& title, bool debug)
        : Window{WindowOptions{
              .title = title,
              .debug = debug,
          }}
    {}
    //---------------------------------------------------------------------------------------------------------------------
    Window::Window(bool debug)
        : Window{WindowOptions{
              .debug = debug,
          }}
    {}
    //---------------------------------------------------------------------------------------------------------------------
    Window::Window(WindowOptions const& options)
#ifdef __APPLE__
        : impl_{std::make_shared<MacOsImplementation>()}
#elif defined(__linux__)
        : impl_{std::make_shared<LinuxImplementation>()}
#elif defined(_WIN32)
        : impl_{std::make_shared<WindowsImplementation>()}
#endif
    {
        if (!options.onRpcError)
        {
            impl_->onRpcError = [](std::string_view msg) {
                std::cerr << "NUI RPC Error: " << msg << std::endl;
            };
        }
        else
            impl_->onRpcError = options.onRpcError;
        impl_->onRpcAliveMessage = options.onRpcAliveMessage;

#ifdef __APPLE__
        impl_->initialize(options.debug, [this, &options](void* opts) -> void* {
            MacOs::wkWebViewCopyOptionsToConfig(
                static_cast<id>(opts), &static_cast<MacOsImplementation*>(impl_.get())->hostNameMappingInfo, options);
            return opts;
        });
#elif defined(__linux__)
        impl_->initialize(options.debug, [](void*) -> void* {
            return nullptr;
        });
#elif defined(_WIN32)
        {
            auto opts = webView2EnvironmentOptionsFromOptions(options);
            impl_->initialize(options.debug, [&opts](void*) -> void* {
                return opts.Get();
            });
        }
#endif

        // The view, and with it this hook, is owned by the implementation, so the raw pointer survives moves of Window.
        impl_->view->install_message_hook([impl = impl_.get()](std::string const& msg) {
            std::scoped_lock lock{impl->viewGuard};
            Detail::dispatchRpcMessage(
                msg,
                Detail::RpcMessageHandlers{
                    .findCallback =
                        [impl](std::string const& id) {
                            const auto callback = impl->callbacks.find(id);
                            return callback == impl->callbacks.end() ? Detail::RpcCallback{} : callback->second;
                        },
                    .onRpcAlive = impl->onRpcAliveMessage,
                    .onRpcError = impl->onRpcError,
                });
            return false;
        });

        impl_->registerSchemeHandlers(options);
        impl_->hookCloseRequests();

        if (options.title)
            setTitle(*options.title);

#ifdef __APPLE__
        MacOs::installDefaultMainMenu();
#endif
    }
    //---------------------------------------------------------------------------------------------------------------------
    Window::Window(char const* title, bool debug)
        : Window{WindowOptions{
              .title = std::string{title},
              .debug = debug,
          }}
    {}
    //---------------------------------------------------------------------------------------------------------------------
    Window::~Window()
    {
        for (auto const& file : impl_->cleanupFiles)
            std::filesystem::remove(file);
    }
    //---------------------------------------------------------------------------------------------------------------------
    Window::Window(Window&&) = default;
    //---------------------------------------------------------------------------------------------------------------------
    Window& Window::operator=(Window&&) = default;
    //---------------------------------------------------------------------------------------------------------------------
    void Window::setTitle(std::string const& title)
    {
        std::scoped_lock lock{impl_->viewGuard};
        impl_->view->set_title(title);
    }
    //---------------------------------------------------------------------------------------------------------------------
    void Window::setSize(std::int32_t width, std::int32_t height, WebViewHint hint)
    {
        std::scoped_lock lock{impl_->viewGuard};
        impl_->width = width;
        impl_->height = height;
        impl_->view->set_size(width, height, static_cast<webview_hint_t>(hint));
    }
    //---------------------------------------------------------------------------------------------------------------------
    void Window::setHtmlThroughFilesystem(std::string_view html)
    {
        std::scoped_lock lock{impl_->viewGuard};
        using namespace std::string_literals;
        constexpr static auto fileNameSize = 25;
        std::string_view alphanum =
            "0123456789"
            "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
            "abcdefghijklmnopqrstuvwxyz";
        std::random_device rd;
        std::mt19937 gen(rd());
        std::uniform_int_distribution<std::size_t> dis(0, alphanum.size() - 1);
        std::string fileName(fileNameSize, '\0');
        for (std::size_t i = 0; i < fileNameSize; ++i)
            fileName[i] = alphanum[dis(gen)];
        const auto tempFile = resolvePath("%temp%/"s + fileName + ".html");
        {
            std::ofstream temporary{tempFile, std::ios_base::binary};
            temporary.write(html.data(), static_cast<std::streamsize>(html.size()));
        }

        impl_->view->navigate("file://"s + tempFile.string());
        impl_->cleanupFiles.push_back(tempFile);
    }
    //---------------------------------------------------------------------------------------------------------------------
    void Window::setHtml(std::string_view html, std::optional<std::string> windowsServeThroughAuthority)
    {
        std::scoped_lock lock{impl_->viewGuard};
#if not defined(_WIN32)
        (void)windowsServeThroughAuthority;
        impl_->view->set_html(std::string{html});
#else
        if (html.size() < 1'572'834 && !windowsServeThroughAuthority)
        {
            impl_->view->set_html(std::string{html});
            return;
        }
        else
        {
            using namespace std::string_literals;

            auto* winImpl = static_cast<WindowsImplementation*>(impl_.get());
            auto webViewResult = static_cast<webview::browser_engine&>(*impl_->view).webview();

            if (!webViewResult.has_value())
                throw std::runtime_error("Could not get native webview for setHtml workaround!");

            auto* webView = static_cast<ICoreWebView2*>(webViewResult.value());

            if (winImpl->setHtmlWorkaroundToken)
            {
                webView->remove_WebResourceRequested(*winImpl->setHtmlWorkaroundToken);
                winImpl->setHtmlWorkaroundToken.reset();
            }
            winImpl->setHtmlWorkaroundToken.emplace();

            if (!windowsServeThroughAuthority)
                windowsServeThroughAuthority = std::string{windowsServeAuthority};
            const auto authority = *windowsServeThroughAuthority;

            const auto filter = utf8ToUtf16<std::wstring, std::string>("https://"s + authority + "/index.html");

            auto result = webView->AddWebResourceRequestedFilter(
                filter.c_str(), static_cast<COREWEBVIEW2_WEB_RESOURCE_CONTEXT>(NuiCoreWebView2WebResourceContext::All));

            if (result != S_OK)
                throw std::runtime_error("Could not AddWebResourceRequestedFilter: " + std::to_string(result));

            result = webView->add_WebResourceRequested(
                Microsoft::WRL::Callback<ICoreWebView2WebResourceRequestedEventHandler>(
                    [authority,
                     index = std::string{html},
                     winImpl,
                     compareUri = "https://" + authority +
                         "/index.html"](ICoreWebView2*, ICoreWebView2WebResourceRequestedEventArgs* args) -> HRESULT {
                        Microsoft::WRL::ComPtr<ICoreWebView2WebResourceRequest> webViewRequest;
                        args->get_Request(&webViewRequest);

                        const auto uri = [&webViewRequest]() {
                            LPWSTR uri;
                            webViewRequest->get_Uri(&uri);
                            std::wstring uriW{uri};
                            CoTaskMemFree(uri);
                            return utf16ToUtf8<std::wstring, std::string>(uriW);
                        }();

                        if (uri != compareUri)
                            return S_OK;

                        HRESULT result = 0;

                        auto response = winImpl->makeResponse(
                            CustomSchemeResponse{
                                .statusCode = 200,
                                .reasonPhrase = "OK",
                                .headers =
                                    {
                                        {"Content-Type"s, "text/html"s},
                                        {"Access-Control-Allow-Origin"s, "*"s},
                                        {"Access-Control-Allow-Methods"s, "GET"s},
                                        {"Access-Control-Allow-Headers"s, "*"s},
                                    },
                                .body = index,
                            },
                            result);

                        if (result != S_OK)
                            return result;

                        result = args->put_Response(response.Get());
                        return result;
                    })
                    .Get(),
                &*winImpl->setHtmlWorkaroundToken);

            if (result != S_OK)
                throw std::runtime_error("Could not add_WebResourceRequested: " + std::to_string(result));

            impl_->view->navigate("https://"s + authority + "/index.html");
        }
#endif
    }
    //---------------------------------------------------------------------------------------------------------------------
    void Window::navigate(char const* url)
    {
        navigate(std::string{url});
    }
    //---------------------------------------------------------------------------------------------------------------------
    void Window::navigate(const std::string& url)
    {
        std::scoped_lock lock{impl_->viewGuard};
        impl_->view->navigate(url);
    }
    //---------------------------------------------------------------------------------------------------------------------
    void Window::navigate(const std::filesystem::path& file)
    {
        using namespace std::string_literals;
        std::scoped_lock lock{impl_->viewGuard};
        impl_->view->navigate("file://"s + file.string());
    }
    //---------------------------------------------------------------------------------------------------------------------
    void Window::dispatch(std::function<void()> func)
    {
        std::scoped_lock lock{impl_->viewGuard};
        impl_->dispatchToLoop(std::move(func));
    }
    //---------------------------------------------------------------------------------------------------------------------
    void Window::run()
    {
        impl_->isRunning = true;
#ifdef _WIN32
        auto* winImpl = static_cast<WindowsImplementation*>(impl_.get());
        MSG msg;
        BOOL res;
        while ((res = GetMessage(&msg, nullptr, 0, 0)) != -1)
        {
            {
                std::scoped_lock lock{winImpl->viewGuard};
                if (!winImpl->toProcessOnWindowThread.empty())
                {
                    for (auto const& func : winImpl->toProcessOnWindowThread)
                        func();
                    winImpl->toProcessOnWindowThread.clear();
                }
            }
            if (msg.message == wakeUpMessage)
                continue;
            if (msg.hwnd)
            {
                TranslateMessage(&msg);
                DispatchMessage(&msg);
                continue;
            }
            if (msg.message == WM_APP)
            {
                auto* f = reinterpret_cast<std::function<void()>*>(msg.lParam);
                ScopeExit se{[f]() noexcept {
                    // yuck! but this is from webview internals
                    delete f;
                }};
                (*f)();
            }
            else if (msg.message == WM_QUIT)
                return;
        }
#else
        impl_->view->run();
#endif
    }
    //---------------------------------------------------------------------------------------------------------------------
    void Window::terminate()
    {
        std::scoped_lock lock{impl_->viewGuard};
#if defined(_WIN32)
        const auto onLoopThread =
            GetCurrentThreadId() == static_cast<WindowsImplementation const*>(impl_.get())->windowThreadId;
#elif defined(__APPLE__)
        const auto onLoopThread = pthread_main_np() != 0;
#else
        // WebKitGTK's terminate() dispatches itself.
        constexpr bool onLoopThread = true;
#endif
        // WebView2 and AppKit stop the loop of the calling thread, another thread hands the call to the loop's thread.
        if (!onLoopThread)
        {
            impl_->dispatchToLoop([weak = impl_->weak_from_this()]() {
                const auto self = weak.lock();
                if (!self)
                    return;
                std::scoped_lock lock{self->viewGuard};
                self->view->terminate();
            });
            return;
        }
        impl_->view->terminate();
    }
    //---------------------------------------------------------------------------------------------------------------------
    void Window::onCloseRequested(std::function<bool()> handler)
    {
        std::scoped_lock lock{impl_->closeGuard};
        impl_->onCloseRequested = std::move(handler);
    }
    //---------------------------------------------------------------------------------------------------------------------
    void Window::setPosition(std::int32_t x, std::int32_t y, bool useFrameOrigin)
    {
        std::scoped_lock lock{impl_->viewGuard};
#if defined(_WIN32)
        (void)useFrameOrigin;
        auto result = impl_->view->window();
        if (result.has_value())
            SetWindowPos(reinterpret_cast<HWND>(result.value()), nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
#elif defined(__APPLE__)
        using namespace Nui::MacOs;
        auto result = impl_->view->window();
        if (!result.has_value())
            throw std::runtime_error("Could not get native window for setting position!");
        auto wnd = static_cast<id>(result.value());
        if (useFrameOrigin)
        {
            msg_send<void>(wnd, "setFrameOrigin:"_sel, CGPoint{static_cast<CGFloat>(x), static_cast<CGFloat>(y)});
        }
        else
        {
            msg_send<void>(wnd, "setFrameTopLeftPoint:"_sel, CGPoint{static_cast<CGFloat>(x), static_cast<CGFloat>(y)});
        }
#else
        (void)useFrameOrigin;
#    if GTK_MAJOR_VERSION >= 4
        (void)x;
        (void)y;
        throw std::runtime_error(
            "Setting window position is impossible with GTK4, as gtk_window_move was removed and there is no "
            "alternative. This is because of wayland, which does not have this concept.");
#    else
        auto result = impl_->view->window();
        if (!result.has_value())
            throw std::runtime_error("Could not get native window for setting position!");
        gtk_window_move(static_cast<GtkWindow*>(result.value()), x, y);
#    endif
#endif
    }
    //---------------------------------------------------------------------------------------------------------------------
    void Window::centerOnPrimaryDisplay()
    {
        std::scoped_lock lock{impl_->viewGuard};
        const auto primaryDisplay = Screen::getPrimaryDisplay();
        setPosition(
            primaryDisplay.x() + ((primaryDisplay.width() - impl_->width) / 2),
            primaryDisplay.y() + ((primaryDisplay.height() - impl_->height) / 2),
            true);
    }
    //---------------------------------------------------------------------------------------------------------------------
    void Window::bind(std::string const& name, std::function<void(nlohmann::json const&)> const& callback)
    {
        if (!callback)
            throw std::runtime_error("Callback must be valid.");

        runInJavascriptThread([weak = std::weak_ptr<Implementation>{impl_}, name, callback]() {
            const auto impl = weak.lock();
            if (!impl)
                return;
            std::scoped_lock lock{impl->viewGuard};
            impl->callbacks[name] = callback;
            const auto script = Detail::bindScript(name);

            if (!impl->isRunning)
                impl->view->init(script);
            else
                impl->view->eval(script);
        });
    }
    //--------------------------------------------------------------------------------------------------------------------
    void Window::unbind(std::string const& name)
    {
        runInJavascriptThread([weak = std::weak_ptr<Implementation>{impl_}, name]() {
            const auto impl = weak.lock();
            if (!impl)
                return;
            std::scoped_lock lock{impl->viewGuard};
            const auto script = Detail::unbindScript(name);

            impl->callbacks.erase(name);

            if (!impl->isRunning)
                impl->view->init(script);
            else
                impl->view->eval(script);
        });
    }
    //--------------------------------------------------------------------------------------------------------------------
    void Window::runInJavascriptThread(std::function<void()>&& func)
    {
        std::scoped_lock lock{impl_->viewGuard};
#if defined(_WIN32)
        auto* winImpl = static_cast<WindowsImplementation*>(impl_.get());
        if (GetCurrentThreadId() == winImpl->windowThreadId)
            func();
        else
        {
            winImpl->toProcessOnWindowThread.push_back(std::move(func));
            PostThreadMessage(winImpl->windowThreadId, wakeUpMessage, 0, 0);
        }
#elif defined(__APPLE__)
        // AppKit and WKWebView may only be touched from the main thread.
        // Work still queued while the window is torn down must not run against its destroyed state.
        if (pthread_main_np() != 0)
            func();
        else
            impl_->dispatchToLoop([weak = std::weak_ptr<Implementation>{impl_}, func = std::move(func)]() {
                if (weak.lock())
                    func();
            });
#else
        func();
#endif
    }
    //--------------------------------------------------------------------------------------------------------------------
    void Window::eval(std::filesystem::path const& file)
    {
        std::scoped_lock lock{impl_->viewGuard};
        const auto script = loadFile(file);
        if (!script)
            throw std::runtime_error("Could not load file: " + file.string());
        impl_->view->eval(*script);
    }
    //---------------------------------------------------------------------------------------------------------------------
    void Window::init(std::string const& js)
    {
        std::scoped_lock lock{impl_->viewGuard};
        impl_->view->init(js);
    }
    //---------------------------------------------------------------------------------------------------------------------
    void Window::init(std::filesystem::path const& file)
    {
        std::scoped_lock lock{impl_->viewGuard};
        const auto script = loadFile(file);
        if (!script)
            throw std::runtime_error("Could not load file: " + file.string());
        impl_->view->init(*script);
    }
    //---------------------------------------------------------------------------------------------------------------------
    void Window::eval(char const* js)
    {
        eval(std::string{js});
    }
    //---------------------------------------------------------------------------------------------------------------------
    void Window::eval(std::string const& js)
    {
        std::scoped_lock lock{impl_->viewGuard};
#if defined(_WIN32)
        auto* winImpl = static_cast<WindowsImplementation*>(impl_.get());
        if (GetCurrentThreadId() == winImpl->windowThreadId)
        {
            winImpl->view->eval(js);
        }
        else
        {
            winImpl->toProcessOnWindowThread.emplace_back([js, winImpl]() {
                winImpl->view->eval(js);
            });
            PostThreadMessage(winImpl->windowThreadId, wakeUpMessage, 0, 0);
        }
#elif defined(__APPLE__)
        if (pthread_main_np() != 0)
        {
            impl_->view->eval(js);
        }
        else
        {
            impl_->dispatchToLoop([weak = std::weak_ptr<Implementation>{impl_}, js]() {
                if (const auto impl = weak.lock())
                    impl->view->eval(js);
            });
        }
#else
        impl_->view->eval(js);
#endif
    }
    //---------------------------------------------------------------------------------------------------------------------
    void Window::callFrontend(std::string const& name, std::string const& jsonArgument)
    {
        eval(Detail::callFrontendScript(name, jsonArgument));
    }
    //---------------------------------------------------------------------------------------------------------------------
    void* Window::getNativeWebView()
    {
        auto result = static_cast<webview::browser_engine&>(*impl_->view).webview();
        if (!result.has_value())
            return nullptr;
        return result.value();
    }
    //---------------------------------------------------------------------------------------------------------------------
    void* Window::getNativeWindow()
    {
        auto result = impl_->view->window();
        if (!result.has_value())
            return nullptr;
        return result.value();
    }
    //---------------------------------------------------------------------------------------------------------------------
    void Window::openDevTools()
    {
        std::scoped_lock lock{impl_->viewGuard};
#if defined(_WIN32)
        auto* nativeWebView = static_cast<ICoreWebView2*>(getNativeWebView());
        if (nativeWebView)
            nativeWebView->OpenDevToolsWindow();
#elif defined(__APPLE__)
        // Currently not easily possible.
#else
        // FIXME: This freezes the view on Linux when called from there. "received NeedDebuggerBreak trap" in the
        // console, Is a breakpoint auto set and locks everything up?
        auto* view = getNativeWebView();
        if (!view)
            return;
        auto* nativeWebView = WEBKIT_WEB_VIEW(view);
        auto* webkitInspector = webkit_web_view_get_inspector(nativeWebView);
        webkit_web_inspector_show(webkitInspector);
        webkit_web_inspector_detach(webkitInspector);
#endif
    }
    //---------------------------------------------------------------------------------------------------------------------
    void Window::setVirtualHostNameToFolderMapping(
        std::string const& hostName,
        std::filesystem::path const& folderPath,
        HostResourceAccessKind accessKind)
    {
        std::scoped_lock lock{impl_->viewGuard};
#if defined(_WIN32)
        ICoreWebView2_3* wv23;
        auto* nativeWebView = static_cast<ICoreWebView2*>(getNativeWebView());
        if (!nativeWebView)
            throw std::runtime_error("Could not get native webview for setting host name to folder mapping!");

        nativeWebView->QueryInterface(IID_ICoreWebView2_3, reinterpret_cast<void**>(&wv23));

        if (wv23 == nullptr)
            throw std::runtime_error("Could not get interface to set mapping.");
        auto releaseInterface = Nui::ScopeExit{[wv23]() noexcept {
            wv23->Release();
        }};

        COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND nativeAccessKind;
        switch (accessKind)
        {
            case (HostResourceAccessKind::Deny):
                nativeAccessKind = COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_DENY;
                break;
            case (HostResourceAccessKind::Allow):
                nativeAccessKind = COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_ALLOW;
                break;
            case (HostResourceAccessKind::DenyCors):
                nativeAccessKind = COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_DENY_CORS;
                break;
        }

        const auto wideHost = utf8ToUtf16<std::wstring, std::string>(hostName);
        const auto widePath = utf8ToUtf16<std::wstring, std::string>(folderPath.string());
        wv23->SetVirtualHostNameToFolderMapping(wideHost.c_str(), widePath.c_str(), nativeAccessKind);
#elif defined(__APPLE__)
        (void)accessKind;
        auto* macImpl = static_cast<MacOsImplementation*>(impl_.get());
        macImpl->hostNameMappingInfo.hostNameMappingMax =
            std::max(macImpl->hostNameMappingInfo.hostNameMappingMax, hostName.size());
        macImpl->hostNameMappingInfo.hostNameToFolderMapping[hostName] = folderPath;
#else
        (void)accessKind;
        auto* linuxImpl = static_cast<LinuxImplementation*>(impl_.get());
        linuxImpl->hostNameMappingInfo.hostNameMappingMax =
            std::max(linuxImpl->hostNameMappingInfo.hostNameMappingMax, hostName.size());
        linuxImpl->hostNameMappingInfo.hostNameToFolderMapping[hostName] = folderPath;
#endif
    }
    //---------------------------------------------------------------------------------------------------------------------
    void Window::setConsoleOutput(bool active)
    {
        std::scoped_lock lock{impl_->viewGuard};
#if __linux__
        auto nativeWebView = WEBKIT_WEB_VIEW(getNativeWebView());
        auto* settings = webkit_web_view_get_settings(nativeWebView);
        webkit_settings_set_enable_write_console_messages_to_stdout(settings, active);
        webkit_web_view_set_settings(nativeWebView, settings);
#else
        (void)active;
#endif
    }
    //---------------------------------------------------------------------------------------------------------------------
    boost::asio::any_io_executor Window::getExecutor() const
    {
        return impl_->pool.executor();
    }
    // #####################################################################################################################
}

#if defined(_MSC_VER) && defined(__clang__)
#    pragma clang diagnostic pop
#endif