<h1>
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/images/nui-dark.svg">
    <img src="docs/images/nui.svg" alt="Nui" height="96">
  </picture>
</h1>

A C++ WebView UI Library.
Nui enables you to build C++ user interfaces using a browser window tied to a main process.

Website: https://nuicpp.org

Documentation: https://nuicpp.github.io/nui-documentation/
AI Skill, which also is a pretty good TLDR: [Skill](claude-skill/nui-cpp/SKILL.md)

## Setup
How to get going with nui is explained here in detail: [Installation](https://nuicpp.github.io/nui-documentation/docs/getting_started/installation)

A template to get going can be found here: [Template](https://github.com/NuiCpp/nui-template)

## Platforms & Compilers
Tested on:
  - Ubuntu (using clang20 and libc++) ![example workflow](https://github.com/NuiCpp/Nui/actions/workflows/ubuntu.yml/badge.svg)
  - Windows (using clang20 and current msys libstdc++) ![example workflow](https://github.com/NuiCpp/Nui/actions/workflows/windows.yml/badge.svg)
  - MacOS 13: (using clang16) ![example workflow](https://github.com/NuiCpp/Nui/actions/workflows/macos_13.yml/badge.svg)

Not automatically tested but should work:
  - Windows with Visual Studio, vcpkg and clang_cl
  - Arch Linux
  - MacOS 14+
  - Other Linux Distributions with new enough packages for C++20

Not supported:
  - Mobile Platforms
  - BSD Systems

### Browser engines
On Linux and macOS, `NUI_BROWSER_ENGINE` picks the engine: `native` (default, WebKitGTK or WKWebView) or `cef`
(Chromium Embedded Framework). Windows always uses WebView2, which is Chromium already.

| Engine | Pro | Con |
|---|---|---|
| `native` | No runtime to ship, small installs, engine updates come with the OS | Features and bugs depend on the OS's WebKit, WebKitGTK is slow on heavy UIs |
| `cef` | One Chromium version everywhere, faster than WebKitGTK | About 350 MB more to ship, more memory for small apps, you ship Chromium's security fixes |

On Linux, `native` prefers WebKitGTK 4.1 (GTK 3) and takes what is installed otherwise. To choose WebKitGTK 6.0 (GTK 4),
configure with `-DWEBVIEW_WEBKITGTK_MODULE_NAME=webkitgtk-6.0`.

To use CEF, configure with it, the code stays the same (on macOS, also call `nui_configure_application`):

```bash
cmake -B build -DNUI_BROWSER_ENGINE=cef
```

Getting CEF, options and deployment: [The CEF browser engine](docs/cef_engine.md).

## Examples
### nui-sftp
nui-sftp is a terminal emulator, file explorer and ssh & sftp client built using nui. It is my nui dogfooding project. It is a good example of a non-trivial application built with nui, and is available here:
https://github.com/5cript/nui-sftp

Its webpage is built with nui as well and shows what nui can do in a browser: https://nui-sftp.nuicpp.org ([source](https://github.com/5cript/nui-sftp/tree/main/webpage))

![Example nui-sftp](https://s3.g.s4.mega.io/jgemkib4a5fte35rktt5wxrwkw4ejk4ybemkf/nui-scp/images/nui-sftp-session.png)
![Example nui-sftp Settings](https://s3.g.s4.mega.io/jgemkib4a5fte35rktt5wxrwkw4ejk4ybemkf/nui-scp/images/nui-sftp-settings.png)

### Using SAPUI5 Components
(WARNING: I experience serious performance problems caused by these components when 100+ components are used, because each and every single component calls getComputedStyle on creation causing forced reflows.)
![Example SAPUI5](https://user-images.githubusercontent.com/6238896/280534443-090023ca-8831-4423-83bf-e9d16c4a9b53.png)

To use them, see this repo: https://github.com/NuiCpp/ui5

### Using Bootstrap and some custom CSS
![Example Bootstrap](https://nuicpp.org/assets/example.png)

### Other
More found on https://nuicpp.org

## Contributing
Pull Requests are welcome, please format your changes and additions with clang-format (Ideally version 22+).

## AI

For you AI Vibe Coders out there, I have created a claud skill file which also douples as a TLDR documentation. It is available here: [Skill](claude-skill/nui-cpp/SKILL.md)

## Dependencies pulled by CMake
Nui uses the following dependencies:
- emscripten - [Custom LICENSE](https://github.com/emscripten-core/emscripten/blob/main/LICENSE)
- A nui maintained fork of webview/webview https://github.com/webview/webview - [MIT LICENSE](https://github.com/webview/webview/blob/master/LICENSE)
- boost under BSL License
- fmt https://github.com/fmtlib/fmt - [Custom MIT-like LICENSE](https://github.com/fmtlib/fmt/blob/master/LICENSE)
- gtest https://github.com/google/googletest - [BSD 3-Clause LICENSE](https://github.com/google/googletest/blob/main/LICENSE)
- 5cript/interval-tree https://github.com/5cript/interval-tree - [CC0-1.0 LICENSE](https://github.com/5cript/interval-tree/blob/master/LICENSE)
- nlohmann/json https://github.com/nlohmann/json - [MIT LICENSE](https://github.com/nlohmann/json/blob/develop/LICENSE.MIT)
- portable-file-dialogs https://github.com/samhocevar/portable-file-dialogs - [WTFPL LICENSE](https://github.com/samhocevar/portable-file-dialogs/blob/main/COPYING)
- 5cript/roar https://github.com/5cript/roar - [BSL-1.0 LICENSE](https://github.com/5cript/roar/blob/master/LICENSE)
- Nui/traits https://github.com/NuiCpp/traits - [CC0-1.0 LICENSE](https://github.com/NuiCpp/traits/blob/main/LICENSE)
- nemtrif/utfcpp https://github.com/nemtrif/utfcpp - [BSL-1.0 license](https://github.com/nemtrif/utfcpp/blob/master/LICENSE)
