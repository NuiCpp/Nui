#pragma once

#include "../file_dialog_platform.hpp"

#include <gio/gio.h>

#include <functional>
#include <memory>
#include <string>

namespace Nui::Detail
{
    /**
     * @brief A dialog of xdg-desktop-portal's FileChooser. Destroying it closes the dialog.
     *
     * Everything happens on the thread default main context of the thread that started it. Each dialog has its own bus
     * connection: the portal closes the dialog when it is lost, and the application id has to be registered before the
     * first portal call of a connection.
     */
    class PortalRequest : public std::enable_shared_from_this<PortalRequest>
    {
      public:
        struct Events
        {
            /// The dialog was shown and is gone.
            std::function<void(FileDialog::DialogResult)> onDone;
            /// There is no usable portal, no dialog was shown.
            std::function<void(std::string)> onUnavailable;
        };

        /**
         * @brief Starts the request, exactly one of the events follows from the main context.
         *
         * @param parent Window and application the dialog belongs to. Its nativeWindow is not used.
         */
        static std::shared_ptr<PortalRequest> start(DialogRequest request, DialogParent parent, Events events);

        ~PortalRequest();
        PortalRequest(PortalRequest const&) = delete;
        PortalRequest& operator=(PortalRequest const&) = delete;
        PortalRequest(PortalRequest&&) = delete;
        PortalRequest& operator=(PortalRequest&&) = delete;

      private:
        PortalRequest(DialogRequest request, DialogParent parent, Events events);

        void connect();
        void onConnected(GAsyncResult* result);
        void onRegistered(GAsyncResult* result);
        void call();
        void onCalled(GAsyncResult* result);
        void subscribeToResponse();

        void done(FileDialog::DialogResult result);
        void unavailable(std::string reason);

        template <void (PortalRequest::*Method)(GAsyncResult*)>
        static void asyncCallback(GObject* source, GAsyncResult* result, gpointer self);
        gpointer weakSelf();
        static void deleteWeakSelf(gpointer self);

      private:
        DialogRequest request_;
        DialogParent parent_;
        Events events_;
        GCancellable* cancellable_;
        GDBusConnection* connection_;
        std::string handleToken_;
        /// Set from the call on until the dialog is gone.
        std::string requestPath_;
        bool shown_;
        guint responseSubscription_;
        guint ownerSubscription_;
        gulong closedHandler_;
    };
}
