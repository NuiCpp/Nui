#pragma once

#include <nui/filesystem/file_dialog_options.hpp>

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace Nui::Detail
{
    enum class DialogKind
    {
        Open,
        Directory,
        Save,
    };

    /**
     * @brief What a platform has to show, the same for all kinds of dialogs.
     */
    struct DialogRequest
    {
        DialogKind kind = DialogKind::Open;
        std::string title = {};
        /// Absolute folder to start in, the system decides if there is none.
        std::optional<std::filesystem::path> folder = std::nullopt;
        /// Proposed file name of a save dialog.
        std::filesystem::path fileName = {};
        /// Filters without masks are left out.
        std::vector<FileDialog::Filter> filters = {};
        /// Start in the folder even if the system remembers another one from last time.
        bool forceFolder = false;
        bool allowMultiSelect = false;
        /// Do not ask before an existing file is chosen in a save dialog.
        bool forceOverwrite = false;
    };

    DialogRequest makeDialogRequest(FileDialog::OpenDialogOptions const& options);
    DialogRequest makeDialogRequest(FileDialog::DirectoryDialogOptions const& options);
    DialogRequest makeDialogRequest(FileDialog::SaveDialogOptions const& options);

    /**
     * @brief The masks of a filter as one pattern list, "*.png;*.jpg".
     */
    std::string joinMasks(FileDialog::Filter const& filter);

    /**
     * @brief The file name extensions of all filters without dot, for systems that cannot match patterns.
     *
     * Empty when a mask is not of the form "*.extension", since files it matches would be hidden.
     */
    std::vector<std::string> extensionsOf(std::vector<FileDialog::Filter> const& filters);
}
