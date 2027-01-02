#include <linux/portal_messages.hpp>

#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <vector>

namespace
{
    using Nui::Detail::DialogKind;
    using Nui::Detail::DialogRequest;
    using Nui::Detail::parsePortalResponse;
    using Nui::Detail::portalOptions;
    using Nui::Detail::portalRequestPath;
    using Nui::FileDialog::DialogStatus;

    struct VariantDeleter
    {
        void operator()(GVariant* variant) const
        {
            g_variant_unref(variant);
        }
    };
    using VariantPtr = std::unique_ptr<GVariant, VariantDeleter>;

    VariantPtr parse(std::string const& text)
    {
        return VariantPtr{g_variant_parse(nullptr, text.c_str(), nullptr, nullptr, nullptr)};
    }

    std::string print(DialogRequest const& request)
    {
        const VariantPtr options{g_variant_ref_sink(portalOptions(request, "token"))};
        gchar* text = g_variant_print(options.get(), TRUE);
        std::string result = text;
        g_free(text);
        return result;
    }

    TEST(PortalMessages, RequestPathFollowsTheSpecification)
    {
        EXPECT_EQ(portalRequestPath(":1.42", "nui_1"), "/org/freedesktop/portal/desktop/request/1_42/nui_1");
    }

    TEST(PortalMessages, OpenOptions)
    {
        EXPECT_EQ(
            print({
                .kind = DialogKind::Open,
                .folder = "/tmp",
                .filters = {{"Images", {"*.png", "*.jpg"}}},
                .allowMultiSelect = true,
            }),
            "{'handle_token': <'token'>, 'multiple': <true>, 'filters': <[('Images', [(uint32 0, '*.png'), (0, "
            "'*.jpg')])]>, 'current_folder': <b'/tmp'>}");
    }

    TEST(PortalMessages, DirectoryOptionsHaveNoFilters)
    {
        EXPECT_EQ(
            print({.kind = DialogKind::Directory, .filters = {{"Images", {"*.png"}}}}),
            "{'handle_token': <'token'>, 'directory': <true>}");
    }

    TEST(PortalMessages, SaveOptions)
    {
        EXPECT_EQ(
            print({.kind = DialogKind::Save, .folder = "/tmp", .fileName = "a.txt"}),
            "{'handle_token': <'token'>, 'current_name': <'a.txt'>, 'current_folder': <b'/tmp'>}");
    }

    TEST(PortalMessages, InvalidUtf8DoesNotReachTheBus)
    {
        EXPECT_EQ(
            print({.kind = DialogKind::Save, .fileName = "a\xFF.txt"}),
            "{'handle_token': <'token'>, 'current_name': <'a\uFFFD.txt'>}");
    }

    TEST(PortalMessages, AcceptedResponseDecodesUris)
    {
        const auto result = parsePortalResponse(
            parse("(uint32 0, {'uris': <['file:///tmp/a%20b%25.txt', 'file:///tmp/%C3%A4']>, 'other': <1>})").get());
        EXPECT_EQ(result.status, DialogStatus::Accepted);
        EXPECT_EQ(result.paths, (std::vector<std::filesystem::path>{"/tmp/a b%.txt", "/tmp/\u00e4"}));
    }

    TEST(PortalMessages, CancelledAndFailedDiffer)
    {
        EXPECT_EQ(parsePortalResponse(parse("(uint32 1, @a{sv} {})").get()).status, DialogStatus::Cancelled);

        // The GTK portal's answer when the user closes the dialog's window.
        EXPECT_EQ(parsePortalResponse(parse("(uint32 2, @a{sv} {})").get()).status, DialogStatus::Cancelled);

        const auto unknown = parsePortalResponse(parse("(uint32 3, @a{sv} {})").get());
        EXPECT_EQ(unknown.status, DialogStatus::Failed);
        EXPECT_FALSE(unknown.error.empty());
    }

    TEST(PortalMessages, UnusableResponsesFail)
    {
        EXPECT_EQ(parsePortalResponse(parse("(uint32 0, @a{sv} {})").get()).status, DialogStatus::Failed);
        EXPECT_EQ(parsePortalResponse(parse("(uint32 0, {'uris': <@as []>})").get()).status, DialogStatus::Failed);
        EXPECT_EQ(
            parsePortalResponse(parse("(uint32 0, {'uris': <['https://example.org/a']>})").get()).status,
            DialogStatus::Failed);
        EXPECT_EQ(parsePortalResponse(parse("('text',)").get()).status, DialogStatus::Failed);
    }
}
