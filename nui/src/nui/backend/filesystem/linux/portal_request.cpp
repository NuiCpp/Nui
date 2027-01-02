#include "portal_request.hpp"
#include "portal_messages.hpp"

#include <atomic>
#include <filesystem>
#include <utility>

namespace Nui::Detail
{
    // #####################################################################################################################
    namespace
    {
        constexpr char const* portalService = "org.freedesktop.portal.Desktop";
        constexpr char const* portalObjectPath = "/org/freedesktop/portal/desktop";
        constexpr char const* fileChooserInterface = "org.freedesktop.portal.FileChooser";
        constexpr char const* requestInterface = "org.freedesktop.portal.Request";
        constexpr char const* registryInterface = "org.freedesktop.host.portal.Registry";
        constexpr int registerTimeoutMs = 2000;
        constexpr int defaultTimeout = -1;

        std::string consumeError(GError* error)
        {
            if (error == nullptr)
                return "unknown error";
            std::string message = error->message;
            g_error_free(error);
            return message;
        }

        std::string makeHandleToken()
        {
            static std::atomic<unsigned int> counter{0};
            return "nui_" + std::to_string(++counter);
        }

        bool insideFlatpak()
        {
            std::error_code error;
            return std::filesystem::exists("/.flatpak-info", error);
        }
    }
    //---------------------------------------------------------------------------------------------------------------------
    PortalRequest::PortalRequest(DialogRequest request, DialogParent parent, Events events)
        : request_{std::move(request)}
        , parent_{std::move(parent)}
        , events_{std::move(events)}
        , cancellable_{g_cancellable_new()}
        , connection_{nullptr}
        , handleToken_{makeHandleToken()}
        , requestPath_{}
        , shown_{false}
        , responseSubscription_{0}
        , ownerSubscription_{0}
        , closedHandler_{0}
    {}
    //---------------------------------------------------------------------------------------------------------------------
    PortalRequest::~PortalRequest()
    {
        g_cancellable_cancel(cancellable_);
        g_object_unref(cancellable_);
        if (connection_ == nullptr)
            return;

        if (closedHandler_ != 0)
            g_signal_handler_disconnect(connection_, closedHandler_);
        if (responseSubscription_ != 0)
            g_dbus_connection_signal_unsubscribe(connection_, responseSubscription_);
        if (ownerSubscription_ != 0)
            g_dbus_connection_signal_unsubscribe(connection_, ownerSubscription_);
        if (!requestPath_.empty() && !g_dbus_connection_is_closed(connection_))
        {
            g_dbus_connection_call(
                connection_,
                portalService,
                requestPath_.c_str(),
                requestInterface,
                "Close",
                nullptr,
                nullptr,
                G_DBUS_CALL_FLAGS_NO_AUTO_START,
                defaultTimeout,
                nullptr,
                nullptr,
                nullptr);
            // The main loop may have ended. Only writes to the local socket.
            g_dbus_connection_flush_sync(connection_, nullptr, nullptr);
        }
        g_object_unref(connection_);
    }
    //---------------------------------------------------------------------------------------------------------------------
    std::shared_ptr<PortalRequest>
    PortalRequest::start(DialogRequest request, DialogParent parent, Events events)
    {
        std::shared_ptr<PortalRequest> self{
            new PortalRequest{std::move(request), std::move(parent), std::move(events)}};
        self->connect();
        return self;
    }
    //---------------------------------------------------------------------------------------------------------------------
    gpointer PortalRequest::weakSelf()
    {
        return new std::weak_ptr<PortalRequest>{weak_from_this()};
    }
    //---------------------------------------------------------------------------------------------------------------------
    void PortalRequest::deleteWeakSelf(gpointer self)
    {
        delete static_cast<std::weak_ptr<PortalRequest>*>(self);
    }
    //---------------------------------------------------------------------------------------------------------------------
    template <void (PortalRequest::*Method)(GAsyncResult*)>
    void PortalRequest::asyncCallback(GObject*, GAsyncResult* result, gpointer self)
    {
        const std::unique_ptr<std::weak_ptr<PortalRequest>> weak{static_cast<std::weak_ptr<PortalRequest>*>(self)};
        if (const auto request = weak->lock())
            (request.get()->*Method)(result);
    }
    //---------------------------------------------------------------------------------------------------------------------
    void PortalRequest::connect()
    {
        // GDBus instead of sd-bus: Ubuntu 24.04's xdg-dbus-proxy (Flatpak) breaks the one-shot authentication of
        // sd_bus_open_user.
        GError* error = nullptr;
        gchar* address = g_dbus_address_get_for_bus_sync(G_BUS_TYPE_SESSION, nullptr, &error);
        if (address == nullptr)
        {
            // Reported from the main context like every other outcome.
            auto* source = g_idle_source_new();
            g_source_set_callback(
                source,
                [](gpointer self) -> gboolean {
                    if (const auto request = static_cast<std::weak_ptr<PortalRequest>*>(self)->lock())
                        request->unavailable("there is no session bus");
                    return G_SOURCE_REMOVE;
                },
                weakSelf(),
                &PortalRequest::deleteWeakSelf);
            g_source_attach(source, g_main_context_get_thread_default());
            g_source_unref(source);
            g_error_free(error);
            return;
        }
        g_dbus_connection_new_for_address(
            address,
            static_cast<GDBusConnectionFlags>(
                G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT | G_DBUS_CONNECTION_FLAGS_MESSAGE_BUS_CONNECTION),
            nullptr,
            cancellable_,
            &PortalRequest::asyncCallback<&PortalRequest::onConnected>,
            weakSelf());
        g_free(address);
    }
    //---------------------------------------------------------------------------------------------------------------------
    void PortalRequest::onConnected(GAsyncResult* result)
    {
        GError* error = nullptr;
        connection_ = g_dbus_connection_new_for_address_finish(result, &error);
        if (connection_ == nullptr)
            return unavailable(consumeError(error));

        closedHandler_ = g_signal_connect_data(
            connection_,
            "closed",
            G_CALLBACK(+[](GDBusConnection*, gboolean, GError*, gpointer self) {
                if (const auto request = static_cast<std::weak_ptr<PortalRequest>*>(self)->lock())
                    request->done(
                        {.status = FileDialog::DialogStatus::Failed, .error = "the session bus connection was lost"});
            }),
            weakSelf(),
            [](gpointer self, GClosure*) {
                deleteWeakSelf(self);
            },
            static_cast<GConnectFlags>(0));

        // The portal otherwise takes the application from the systemd scope, which Chromium renames to its own. Inside
        // a Flatpak the sandbox tells. Fails for portals before 1.19 and without a desktop file of that name.
        auto const* applicationId = parent_.applicationId.empty() ? g_get_prgname() : parent_.applicationId.c_str();
        if (applicationId == nullptr || insideFlatpak())
            return call();
        g_dbus_connection_call(
            connection_,
            portalService,
            portalObjectPath,
            registryInterface,
            "Register",
            g_variant_new("(sa{sv})", applicationId, nullptr),
            nullptr,
            G_DBUS_CALL_FLAGS_NONE,
            registerTimeoutMs,
            cancellable_,
            &PortalRequest::asyncCallback<&PortalRequest::onRegistered>,
            weakSelf());
    }
    //---------------------------------------------------------------------------------------------------------------------
    void PortalRequest::onRegistered(GAsyncResult* result)
    {
        if (auto* reply = g_dbus_connection_call_finish(connection_, result, nullptr); reply != nullptr)
            g_variant_unref(reply);
        call();
    }
    //---------------------------------------------------------------------------------------------------------------------
    void PortalRequest::subscribeToResponse()
    {
        if (responseSubscription_ != 0)
            g_dbus_connection_signal_unsubscribe(connection_, responseSubscription_);
        responseSubscription_ = g_dbus_connection_signal_subscribe(
            connection_,
            portalService,
            requestInterface,
            "Response",
            requestPath_.c_str(),
            nullptr,
            G_DBUS_SIGNAL_FLAGS_NO_MATCH_RULE,
            [](GDBusConnection*, gchar const*, gchar const*, gchar const*, gchar const*, GVariant* parameters, gpointer self) {
                if (const auto request = static_cast<std::weak_ptr<PortalRequest>*>(self)->lock())
                    request->done(parsePortalResponse(parameters));
            },
            weakSelf(),
            &PortalRequest::deleteWeakSelf);
    }
    //---------------------------------------------------------------------------------------------------------------------
    void PortalRequest::call()
    {
        // Before the call, the response may come right after the reply.
        requestPath_ = portalRequestPath(g_dbus_connection_get_unique_name(connection_), handleToken_);
        subscribeToResponse();
        ownerSubscription_ = g_dbus_connection_signal_subscribe(
            connection_,
            "org.freedesktop.DBus",
            "org.freedesktop.DBus",
            "NameOwnerChanged",
            "/org/freedesktop/DBus",
            portalService,
            G_DBUS_SIGNAL_FLAGS_NONE,
            [](GDBusConnection*, gchar const*, gchar const*, gchar const*, gchar const*, GVariant* parameters, gpointer self) {
                gchar const* newOwner = nullptr;
                g_variant_get(parameters, "(&s&s&s)", nullptr, nullptr, &newOwner);
                const auto request = static_cast<std::weak_ptr<PortalRequest>*>(self)->lock();
                if (request && request->shown_ && *newOwner == '\0')
                    request->done({.status = FileDialog::DialogStatus::Failed, .error = "the desktop portal exited"});
            },
            weakSelf(),
            &PortalRequest::deleteWeakSelf);
        g_dbus_connection_call(
            connection_,
            portalService,
            portalObjectPath,
            fileChooserInterface,
            request_.kind == DialogKind::Save ? "SaveFile" : "OpenFile",
            g_variant_new(
                "(ss@a{sv})",
                parent_.portalHandle.c_str(),
                toValidUtf8(request_.title).c_str(),
                portalOptions(request_, handleToken_)),
            G_VARIANT_TYPE("(o)"),
            G_DBUS_CALL_FLAGS_NONE,
            defaultTimeout,
            cancellable_,
            &PortalRequest::asyncCallback<&PortalRequest::onCalled>,
            weakSelf());
    }
    //---------------------------------------------------------------------------------------------------------------------
    void PortalRequest::onCalled(GAsyncResult* result)
    {
        GError* error = nullptr;
        auto* reply = g_dbus_connection_call_finish(connection_, result, &error);
        if (reply == nullptr)
            return unavailable(consumeError(error));

        gchar const* path = nullptr;
        g_variant_get(reply, "(&o)", &path);
        // Portals before 0.9 choose the path themselves.
        if (requestPath_ != path)
        {
            requestPath_ = path;
            subscribeToResponse();
        }
        g_variant_unref(reply);
        shown_ = true;
    }
    //---------------------------------------------------------------------------------------------------------------------
    void PortalRequest::done(FileDialog::DialogResult result)
    {
        // Nothing left to close.
        requestPath_.clear();
        if (const auto events = std::exchange(events_, {}); events.onDone)
            events.onDone(std::move(result));
    }
    //---------------------------------------------------------------------------------------------------------------------
    void PortalRequest::unavailable(std::string reason)
    {
        if (const auto events = std::exchange(events_, {}); events.onUnavailable)
            events.onUnavailable(std::move(reason));
    }
    // #####################################################################################################################
}
