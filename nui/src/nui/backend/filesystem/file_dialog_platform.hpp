#pragma once

#include "file_dialog_request.hpp"

#include <nui/backend/filesystem/file_dialog.hpp>

#include <string>

namespace Nui::Detail
{
    /**
     * @brief The window a dialog belongs to. Empty members are unknown, the dialog then stands on its own.
     */
    struct DialogParent
    {
        /// GtkWidget*, HWND or NSWindow*.
        void* nativeWindow = nullptr;
        /// Identifier for xdg-desktop-portal, for engines that know it themselves.
        std::string portalHandle = {};
        /// Application id to register with xdg-desktop-portal, the program's name if empty.
        std::string applicationId = {};
    };

    /**
     * @brief Shows a dialog and blocks until it is closed. Does not need a running UI loop, except on macOS when called
     * from another thread than the main one.
     */
    FileDialog::DialogResult runPlatformDialog(DialogRequest const& request);
}
