#include <file_dialog_request.hpp>

#include <nui/backend/filesystem/special_paths.hpp>

#include <gtest/gtest.h>

#include <filesystem>
#include <string>
#include <vector>

namespace
{
    using namespace Nui::FileDialog;
    using Nui::Detail::DialogKind;
    using Nui::Detail::extensionsOf;
    using Nui::Detail::joinMasks;
    using Nui::Detail::makeDialogRequest;

    std::filesystem::path home()
    {
        return Nui::resolvePath("%userprofile%");
    }

    TEST(FileDialogRequest, UnsetDefaultPathLeavesTheFolderToTheSystem)
    {
        const auto request = makeDialogRequest(SaveDialogOptions{});
        EXPECT_FALSE(request.folder.has_value());
        EXPECT_TRUE(request.fileName.empty());
        EXPECT_FALSE(request.forceFolder);
    }

    TEST(FileDialogRequest, PlaceholderIsResolvedToAFolder)
    {
        const auto request = makeDialogRequest(SaveDialogOptions{.defaultPath = "%userprofile%"});
        EXPECT_EQ(request.folder, home());
        EXPECT_TRUE(request.fileName.empty());
    }

    TEST(FileDialogRequest, FileNameIsProposedInItsFolder)
    {
        const auto request = makeDialogRequest(SaveDialogOptions{.defaultPath = "%userprofile%/nui does not exist.txt"});
        EXPECT_EQ(request.folder, home());
        EXPECT_EQ(request.fileName, "nui does not exist.txt");
        EXPECT_TRUE(request.forceFolder);
    }

    TEST(FileDialogRequest, PlaceholderHasToBeAWholePathComponent)
    {
        EXPECT_EQ(makeDialogRequest(SaveDialogOptions{.defaultPath = "~notes.txt"}).fileName, "~notes.txt");
        EXPECT_EQ(makeDialogRequest(SaveDialogOptions{.defaultPath = "~/nui-missing.txt"}).folder, home());
        EXPECT_EQ(makeDialogRequest(SaveDialogOptions{.defaultPath = "%UserProfile%"}).folder, home());
    }

    TEST(FileDialogRequest, DefaultPathOutsideOfTheCodePageIsKept)
    {
        const std::filesystem::path name{u8"\u6587\u66f8.txt"};
        EXPECT_EQ(makeDialogRequest(SaveDialogOptions{.defaultPath = "%userprofile%" / name}).fileName, name);
    }

    TEST(FileDialogRequest, RelativeDefaultPathBecomesAbsolute)
    {
        const auto request = makeDialogRequest(OpenDialogOptions{.defaultPath = "./nui-missing.txt"});
        ASSERT_TRUE(request.folder.has_value());
        EXPECT_TRUE(request.folder->is_absolute());
        EXPECT_EQ(request.fileName, "nui-missing.txt");
    }

    TEST(FileDialogRequest, NameAloneLeavesTheFolderToTheSystem)
    {
        const auto request = makeDialogRequest(SaveDialogOptions{.defaultPath = "nui-missing.txt"});
        EXPECT_FALSE(request.folder.has_value());
        EXPECT_FALSE(request.forceFolder);
        EXPECT_EQ(request.fileName, "nui-missing.txt");
    }

    TEST(FileDialogRequest, FiltersAreMadeValidForThePortal)
    {
        const auto request = makeDialogRequest(
            OpenDialogOptions{.filters = {{"", {"*.txt", "", "*.md"}}, {"Empty", {""}}, {"None", {}}}});
        ASSERT_EQ(request.filters.size(), 1u);
        EXPECT_EQ(request.filters[0].name, "*.txt;*.md");
        EXPECT_EQ(request.filters[0].masks, (std::vector<std::string>{"*.txt", "*.md"}));
    }

    TEST(FileDialogRequest, OptionsAreMapped)
    {
        const auto open = makeDialogRequest(
            OpenDialogOptions{.title = "Pick", .filters = {{"Text", {"*.txt"}}}, .forcePath = true, .allowMultiSelect = true});
        EXPECT_EQ(open.kind, DialogKind::Open);
        EXPECT_EQ(open.title, "Pick");
        EXPECT_TRUE(open.allowMultiSelect);
        EXPECT_TRUE(open.forceFolder);
        ASSERT_EQ(open.filters.size(), 1u);

        EXPECT_EQ(makeDialogRequest(DirectoryDialogOptions{}).kind, DialogKind::Directory);

        const auto save = makeDialogRequest(SaveDialogOptions{.forceOverwrite = true});
        EXPECT_EQ(save.kind, DialogKind::Save);
        EXPECT_TRUE(save.forceOverwrite);
    }

    TEST(FileDialogRequest, FiltersWithoutMasksAreDropped)
    {
        const auto request = makeDialogRequest(OpenDialogOptions{.filters = {{"Nothing", {}}, {"Text", {"*.txt"}}}});
        ASSERT_EQ(request.filters.size(), 1u);
        EXPECT_EQ(request.filters.front().name, "Text");
    }

    TEST(FileDialogFilters, MasksAreJoined)
    {
        EXPECT_EQ(joinMasks({"Images", {"*.png", "*.jpg"}}), "*.png;*.jpg");
        EXPECT_EQ(joinMasks({"One", {"*"}}), "*");
    }

    TEST(FileDialogFilters, ExtensionsOfAllFilters)
    {
        const auto extensions = extensionsOf({{"Images", {"*.png", "*.jpg"}}, {"Archives", {"*.tar.gz", "*.png"}}});
        EXPECT_EQ(extensions, (std::vector<std::string>{"png", "jpg", "gz"}));
    }

    TEST(FileDialogFilters, OtherPatternsAllowEverything)
    {
        EXPECT_TRUE(extensionsOf({{"Images", {"*.png"}}, {"All", {"*"}}}).empty());
        EXPECT_TRUE(extensionsOf({{"All", {"*.*"}}}).empty());
        EXPECT_TRUE(extensionsOf({{"Makefiles", {"Makefile"}}}).empty());
        EXPECT_TRUE(extensionsOf({}).empty());
    }
}
