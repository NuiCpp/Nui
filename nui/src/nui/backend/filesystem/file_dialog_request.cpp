#include "file_dialog_request.hpp"

#include <nui/backend/filesystem/special_paths.hpp>

#include <algorithm>
#include <string_view>
#include <system_error>
#include <utility>

namespace Nui::Detail
{
    // #####################################################################################################################
    namespace
    {
        template <typename OptionsT>
        DialogRequest makeCommonRequest(DialogKind kind, OptionsT const& options)
        {
            DialogRequest request{
                .kind = kind,
                .title = options.title.value_or("File Dialog"),
                .forceFolder = options.forcePath,
            };
            for (auto filter : options.filters)
            {
                // The portal refuses requests with empty masks or names.
                std::erase(filter.masks, std::string{});
                if (filter.masks.empty())
                    continue;
                if (filter.name.empty())
                    filter.name = joinMasks(filter);
                request.filters.push_back(std::move(filter));
            }

            if (!options.defaultPath || options.defaultPath->empty())
                return request;

            std::error_code error;
            const auto resolved = resolvePath(*options.defaultPath);
            const auto path = std::filesystem::absolute(resolved, error);
            if (error)
                return request;
            if (std::filesystem::is_directory(path, error))
            {
                request.folder = path;
                return request;
            }
            request.fileName = path.filename();
            // Only a name, the working directory of a desktop application means nothing to the user.
            if (!resolved.has_parent_path())
                return request;
            request.folder = path.parent_path();
            // The folder of a named file is part of the request, the last used one would be wrong.
            request.forceFolder = true;
            return request;
        }
    }
    //---------------------------------------------------------------------------------------------------------------------
    DialogRequest makeDialogRequest(FileDialog::OpenDialogOptions const& options)
    {
        auto request = makeCommonRequest(DialogKind::Open, options);
        request.allowMultiSelect = options.allowMultiSelect;
        return request;
    }
    //---------------------------------------------------------------------------------------------------------------------
    DialogRequest makeDialogRequest(FileDialog::DirectoryDialogOptions const& options)
    {
        return makeCommonRequest(DialogKind::Directory, options);
    }
    //---------------------------------------------------------------------------------------------------------------------
    DialogRequest makeDialogRequest(FileDialog::SaveDialogOptions const& options)
    {
        auto request = makeCommonRequest(DialogKind::Save, options);
        request.forceOverwrite = options.forceOverwrite;
        return request;
    }
    //---------------------------------------------------------------------------------------------------------------------
    std::string joinMasks(FileDialog::Filter const& filter)
    {
        std::string joined;
        for (auto const& mask : filter.masks)
        {
            if (!joined.empty())
                joined += ';';
            joined += mask;
        }
        return joined;
    }
    //---------------------------------------------------------------------------------------------------------------------
    std::vector<std::string> extensionsOf(std::vector<FileDialog::Filter> const& filters)
    {
        std::vector<std::string> extensions;
        for (auto const& filter : filters)
        {
            for (auto const& mask : filter.masks)
            {
                constexpr std::string_view prefix{"*."};
                if (!mask.starts_with(prefix))
                    return {};
                // Only the last part of "*.tar.gz" is an extension for the system.
                auto extension = mask.substr(mask.rfind('.') + 1);
                if (extension.empty() || extension.find_first_of("*?[") != std::string::npos)
                    return {};
                if (std::ranges::find(extensions, extension) == extensions.end())
                    extensions.push_back(std::move(extension));
            }
        }
        return extensions;
    }
    // #####################################################################################################################
}
