# Common

What every LinuxCP tool shares, as a static library (`lcp_common`) that
each component links -- built once in the suite, or by a component
configured on its own (`lcp_use_common()` in `cmake/PortableLinux.cmake`).

| Header | What |
|---|---|
| `lcp/RootRestart.h` | "Restart as root": the program again through pkexec, with the display and session handed over; the old window closes only when the root window says it is up (`--elevated-ready <file>`), so a cancelled authentication leaves it as it was |
| `lcp/Elevation.h` | `isRoot()`, and who the desktop user is behind pkexec or sudo (`PKEXEC_UID` / `SUDO_UID`, believed only as root): `desktopUid()`, `desktopUserName()`, `desktopHome()`; as root, files made in their home given to them |
| `lcp/AppShell.h` | `setupApplication()` (name, settings folder, desktop entry, and the user's Appearance), the `--elevated-ready` option and its answer, the Help menu (website, About Qt, About <tool>), `themedIcon()` |
| `lcp/Appearance.h` | the suite's look, chosen in Control Panel → Appearance: Native or Fusion style, system or built-in icons; `~/.config/LinuxControlPanel/Appearance.conf` of the desktop user; applied by `setupApplication()`, and an installed icon theme taken where the desktop gives none |
| `lcp/InfoBanner.h` | the yellow bar above a tool's content: text, buttons, and "Restart as root" where that is possible |
| `lcp/Components.h` | the suite's tools for the Control Panel: titles, Windows names, categories, icons, keywords; applets built into the Control Panel |
| `icons/` | the built-in icon theme `linuxcp` (one 50x50 PNG per icon the tools use) and the program that draws it, see [icons/README.md](icons/README.md) |

A new tool starts with:

```cpp
QApplication app(argc, argv);
Lcp::setupApplication(QStringLiteral("My Tool"), QStringLiteral("mytool"));
QCommandLineParser parser;
Lcp::addElevatedReadyOption(parser);
parser.process(app);
MainWindow window;
window.show();
Lcp::signalReadyIfAsked(parser, &window);
```

and in its CMakeLists `lcp_use_common(mytool)`.
