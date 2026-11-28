# Common

What every LinuxCP tool shares, as a static library (`lcp_common`) that
each component links -- built once in the suite, or by a component
configured on its own (`lcp_use_common()` in `cmake/PortableLinux.cmake`).

| Header | What |
|---|---|
| `lcp/RootRestart.h` | "Restart as root": the program again through pkexec, with the display and session handed over; the old window closes only when the root window says it is up (`--elevated-ready <file>`), so a cancelled authentication leaves it as it was |
| `lcp/Elevation.h` | `isRoot()`, and who the desktop user is behind pkexec or sudo (`PKEXEC_UID` / `SUDO_UID`, believed only as root): `desktopUid()`, `desktopUserName()`, `desktopHome()` |
| `lcp/AppShell.h` | `setupApplication()` (name, settings folder, desktop entry, an icon theme where the desktop gives none), the `--elevated-ready` option and its answer, the Help menu (website, About Qt, About <tool>), `themedIcon()` |
| `lcp/InfoBanner.h` | the yellow bar above a tool's content: text, buttons, and "Restart as root" where that is possible |
| `lcp/Components.h` | the suite's tools for the Control Panel: titles, Windows names, categories, icons, keywords |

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
