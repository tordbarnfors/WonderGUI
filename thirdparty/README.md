# Third-party code

Vendored as it came, without changes. Update by replacing the folder with the
same files from a newer release and changing the version here.

| Folder            | What                             | Version                         | Licence    |
|-------------------|----------------------------------|---------------------------------|------------|
| `stb`             | stb_image, image loading         | 2.30                            | MIT / public domain |
| `tinyfiledialogs` | Native file dialogs              | 3.8.8                           | zlib       |
| `sheenbidi`       | Unicode bidi (UAX #9) and scripts | v3.0.0 (`Headers`, `Source` and `LICENSE` of the repository) | Apache-2.0 |
| `libunibreak`     | Line, word and grapheme breaks (UAX #14, #29) | 8.0.1 (`src` without tests and generators, and `LICENCE`) | zlib |

SheenBidi and libunibreak are compiled into Wax when `WAX_UNICODE_TEXT` is on, see
`wax/CMakeLists.txt`.

HarfBuzz isn't vendored. The `freetypefont` extension uses an installed one or
downloads it, as with FreeType, see `wax/extensions/freetypefont/CMakeLists.txt`.
