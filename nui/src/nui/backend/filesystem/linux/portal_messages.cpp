#include "portal_messages.hpp"

#include <algorithm>
#include <memory>

namespace Nui::Detail
{
    // #####################################################################################################################
    namespace
    {
        using FileDialog::DialogResult;
        using FileDialog::DialogStatus;

        struct VariantDeleter
        {
            void operator()(GVariant* variant) const
            {
                g_variant_unref(variant);
            }
        };
        using VariantPtr = std::unique_ptr<GVariant, VariantDeleter>;

        struct GlibDeleter
        {
            void operator()(void* memory) const
            {
                g_free(memory);
            }
        };
        using GlibString = std::unique_ptr<gchar, GlibDeleter>;

        GVariant* makeFilters(std::vector<FileDialog::Filter> const& filters)
        {
            constexpr guint32 globPattern = 0;
            GVariantBuilder list;
            g_variant_builder_init(&list, G_VARIANT_TYPE("a(sa(us))"));
            for (auto const& filter : filters)
            {
                g_variant_builder_open(&list, G_VARIANT_TYPE("(sa(us))"));
                g_variant_builder_add(&list, "s", toValidUtf8(filter.name).c_str());
                g_variant_builder_open(&list, G_VARIANT_TYPE("a(us)"));
                for (auto const& mask : filter.masks)
                    g_variant_builder_add(&list, "(us)", globPattern, toValidUtf8(mask).c_str());
                g_variant_builder_close(&list);
                g_variant_builder_close(&list);
            }
            return g_variant_builder_end(&list);
        }
    }
    //---------------------------------------------------------------------------------------------------------------------
    std::string toValidUtf8(std::string const& text)
    {
        const GlibString valid{g_utf8_make_valid(text.data(), static_cast<gssize>(text.size()))};
        return valid.get();
    }
    //---------------------------------------------------------------------------------------------------------------------
    GVariant* portalOptions(DialogRequest const& request, std::string const& handleToken)
    {
        GVariantBuilder options;
        g_variant_builder_init(&options, G_VARIANT_TYPE_VARDICT);
        g_variant_builder_add(&options, "{sv}", "handle_token", g_variant_new_string(handleToken.c_str()));
        if (request.kind == DialogKind::Open && request.allowMultiSelect)
            g_variant_builder_add(&options, "{sv}", "multiple", g_variant_new_boolean(TRUE));
        if (request.kind == DialogKind::Directory)
            g_variant_builder_add(&options, "{sv}", "directory", g_variant_new_boolean(TRUE));
        else if (!request.filters.empty())
            g_variant_builder_add(&options, "{sv}", "filters", makeFilters(request.filters));
        if (request.kind == DialogKind::Save && !request.fileName.empty())
        {
            g_variant_builder_add(
                &options,
                "{sv}",
                "current_name",
                g_variant_new_string(toValidUtf8(request.fileName.string()).c_str()));
        }
        // OpenFile knows it since version 4 of the portal, older ones ignore it.
        if (request.folder)
            g_variant_builder_add(&options, "{sv}", "current_folder", g_variant_new_bytestring(request.folder->c_str()));
        return g_variant_builder_end(&options);
    }
    //---------------------------------------------------------------------------------------------------------------------
    std::string portalRequestPath(std::string const& uniqueName, std::string const& handleToken)
    {
        auto sender = uniqueName.starts_with(':') ? uniqueName.substr(1) : uniqueName;
        std::ranges::replace(sender, '.', '_');
        return "/org/freedesktop/portal/desktop/request/" + sender + "/" + handleToken;
    }
    //---------------------------------------------------------------------------------------------------------------------
    DialogResult parsePortalResponse(GVariant* parameters)
    {
        constexpr guint32 success = 0;
        constexpr guint32 cancelledByUser = 1;
        // "Ended in some other way". The GTK portal sends it when the user closes the dialog's window.
        constexpr guint32 ended = 2;

        if (!g_variant_is_of_type(parameters, G_VARIANT_TYPE("(ua{sv})")))
            return {.status = DialogStatus::Failed, .error = "the portal sent a malformed response"};

        guint32 code = 0;
        GVariant* rawResults = nullptr;
        g_variant_get(parameters, "(u@a{sv})", &code, &rawResults);
        const VariantPtr results{rawResults};
        if (code == cancelledByUser || code == ended)
            return {.status = DialogStatus::Cancelled};
        if (code != success)
            return {.status = DialogStatus::Failed, .error = "the desktop portal sent an unknown response"};

        const VariantPtr uris{g_variant_lookup_value(results.get(), "uris", G_VARIANT_TYPE_STRING_ARRAY)};
        if (!uris || g_variant_n_children(uris.get()) == 0)
            return {.status = DialogStatus::Failed, .error = "the portal response names no file"};

        DialogResult result{.status = DialogStatus::Accepted};
        GVariantIter iterator;
        g_variant_iter_init(&iterator, uris.get());
        gchar const* uri = nullptr;
        while (g_variant_iter_next(&iterator, "&s", &uri))
        {
            const GlibString path{g_filename_from_uri(uri, nullptr, nullptr)};
            if (!path)
                return {.status = DialogStatus::Failed, .error = std::string{"not a local file: "} + uri};
            result.paths.emplace_back(path.get());
        }
        return result;
    }
    // #####################################################################################################################
}
