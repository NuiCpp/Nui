#pragma once

#include <nui/filesystem/file_dialog_options.hpp>

#include <string>
#include <vector>

namespace Nui::FileDialog
{
    enum class DialogStatus
    {
        /// The user chose something, DialogResult::paths is not empty.
        Accepted,
        /// The user closed the dialog without choosing.
        Cancelled,
        /// The dialog could not be shown or the system ended it, see DialogResult::error.
        Failed,
    };

    struct DialogResult
    {
        DialogStatus status = DialogStatus::Cancelled;
        std::vector<std::filesystem::path> paths = {};
        /// Description for logs, only set for DialogStatus::Failed.
        std::string error = {};
    };

    std::optional<std::vector<std::filesystem::path>> showOpenDialog(OpenDialogOptions const& options);
    std::optional<std::vector<std::filesystem::path>> showDirectoryDialog(DirectoryDialogOptions const& options);
    std::optional<std::filesystem::path> showSaveDialog(SaveDialogOptions const& options);
}
