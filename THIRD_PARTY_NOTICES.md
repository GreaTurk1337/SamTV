# Third-party notices

SamTV itself is under the [MIT License](LICENSE). The release also contains, or was adapted from, the work of others.

## Qt, under the GNU LGPL version 3

SamTV uses the Qt 6 libraries (Qt Core, Gui, Network, Sql, Svg, Concurrent, Qml, Quick and their plugins), Copyright (C) The Qt Company Ltd. and other contributors. **These libraries and their use are covered by the GNU Lesser General Public License, version 3.** The texts of the LGPL and the GPL are in the `licenses` folder of the release.

- The libraries are the unchanged builds of [MSYS2](https://www.msys2.org). They are loaded as separate DLL files, so you may replace them with your own compatible build.
- You may modify them and reverse engineer SamTV to debug such changes.
- Their complete source code is attached to the same release page as the program (the files that end in `.src.tar.zst`).

The same is true for the other libraries under the LGPL or GPL: GLib, gettext (libintl), libiconv, Graphite2 and the GCC runtime.

## Other libraries in the release

The release contains the libraries that Qt and the GCC compiler need, for example the GCC runtime (GPL version 3 with the GCC Runtime Library Exception), SQLite (public domain), ICU, HarfBuzz, PCRE2, zlib, libpng and GLib. Portions of this software are copyright (C) The FreeType Project (www.freetype.org), all rights reserved; it is used under the FreeType License. This software is based in part on the work of the Independent JPEG Group. `licenses/LIBRARIES.txt` in the release lists every one of them with its version, its licence and the address of its source code. The folders next to it hold the licence texts.

The Microsoft Edge WebView2 Loader (`WebView2Loader.dll`) is Copyright (C) Microsoft Corporation, under a BSD 3-clause licence, also in `licenses`.

## VacuumTube, under the MIT License

Parts of `assets/youtube.js` (the answers about supported video formats, the exit function and the switch for signing in with a remote) are adapted from [VacuumTube](https://github.com/shy1132/VacuumTube).

> MIT License
>
> Copyright (c) 2025-2026 shy
>
> Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:
>
> The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.
>
> THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

## Not included

- **mpv** (GPL version 2 or later) and FFmpeg are not part of SamTV and are not in the release. You install mpv yourself; SamTV starts it as a separate program.
- The **WebView2 Runtime** is part of Windows or installed from Microsoft.
- The **Bahnschrift** font comes with Windows.
- **YouTube**, **Cinemeta** and **OpenSubtitles** are online services with their own terms.
