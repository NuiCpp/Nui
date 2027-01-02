#pragma once

#include "../file_dialog_request.hpp"

#include <nui/backend/filesystem/file_dialog.hpp>

#include <glib.h>

#include <string>

namespace Nui::Detail
{
    /**
     * @brief The options argument (a{sv}) of the portal's OpenFile and SaveFile.
     *
     * @param handleToken Last element of the request's object path.
     * @return A floating reference.
     */
    GVariant* portalOptions(DialogRequest const& request, std::string const& handleToken);

    /**
     * @brief Object path of the request that a call with the handle token creates.
     *
     * @param uniqueName Unique bus name of the connection, ":1.42".
     */
    std::string portalRequestPath(std::string const& uniqueName, std::string const& handleToken);

    /**
     * @brief Reads the arguments (ua{sv}) of the request's Response signal.
     */
    FileDialog::DialogResult parsePortalResponse(GVariant* parameters);

    /**
     * @brief Text with everything that is not UTF-8 replaced, D-Bus strings have to be valid.
     */
    std::string toValidUtf8(std::string const& text);
}
