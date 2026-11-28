# Built-in icons

The icon theme `linuxcp`: one icon for each theme icon name the tools use,
in the Windows look -- flat shapes with a soft gradient, a darker outline, a
light shadow, and Windows' small round badges (plus, cross, check, ...) on a
base picture's corner. Chosen in Control Panel → Appearance → "LinuxCP icons".

```
linuxcp/index.theme       the theme: one scalable folder, 50x50
linuxcp/50x50/<name>.png  the icons, 50x50 PNG
generator/                the program that draws them
```

The theme is compiled into every tool (`:/lcp/icons/linuxcp`, see
`Common/CMakeLists.txt`). When it is chosen, `Lcp::applyAppearance()` makes
it Qt's icon theme with the desktop's theme as the fallback, so any icon it
does not have (a file type in ConfigEdit, say) still comes from the system.

## Drawing them

The PNGs are drawn by code, not by hand: `generator/Paint.cpp` has the
building blocks (page, folder, monitor, drive, gear, person, shield,
padlock, badges, ...), `generator/Icons.cpp` the list of icons, each
composed from them. To change or add one, edit `Icons.cpp` and run:

```sh
cmake -S Common/icons/generator -B build-icons -DCMAKE_PREFIX_PATH=$HOME/Qt/6.8.3/gcc_64
cmake --build build-icons
QT_QPA_PLATFORM=offscreen build-icons/lcp-icongen Common/icons/linuxcp/50x50 --sheet /tmp/icons.png
```

`--sheet` also writes a contact sheet of every icon at 50, 32, 16 and 22
pixels, on white and on dark (`/tmp/icons-dark.png`), to look them over. The
generator is not part of the suite's build; the PNGs are kept in the
repository, so building the tools needs neither it nor anything it uses.

An icon a tool newly uses (`Lcp::themedIcon("...")`, `QIcon::fromTheme`)
needs an entry here too, or it comes from the system theme even with the
built-in icons chosen.
