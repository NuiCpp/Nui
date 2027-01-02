#include <nui/backend/filesystem/special_paths.hpp>
#include <nui/filesystem/file_dialog_options.hpp>

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <filesystem>

namespace
{
    using namespace Nui::FileDialog;

    TEST(FileDialogPaths, PlaceholderHasToBeAWholePathComponent)
    {
        const auto home = Nui::resolvePath("%userprofile%");
        EXPECT_NE(home, "%userprofile%");
        EXPECT_EQ(Nui::resolvePath("%UserProfile%"), home);
        EXPECT_EQ(Nui::resolvePath("~/notes.txt"), home / "notes.txt");
        EXPECT_EQ(Nui::resolvePath("~notes.txt"), "~notes.txt");
    }

    TEST(FileDialogPaths, NameOutsideOfTheCodePageIsKept)
    {
        const std::filesystem::path name{u8"\u6587\u66f8.txt"};
        EXPECT_EQ(Nui::resolvePath("%userprofile%" / name), Nui::resolvePath("%userprofile%") / name);
    }

    TEST(FileDialogOptions, DefaultPathIsUtf8InJson)
    {
        const auto options = nlohmann::json{
            {"defaultPath", "/tmp/\u00e4\u4e2d.txt"},
            {"filters", nlohmann::json::array()},
            {"forcePath", false},
            {"forceOverwrite", false},
        }.get<SaveDialogOptions>();
        ASSERT_TRUE(options.defaultPath.has_value());
        EXPECT_EQ(options.defaultPath->u8string(), u8"/tmp/\u00e4\u4e2d.txt");
        EXPECT_EQ(nlohmann::json(options)["defaultPath"], "/tmp/\u00e4\u4e2d.txt");
    }
}
