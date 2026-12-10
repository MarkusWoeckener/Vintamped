# Third-party notices

Vintamped is licensed under the GNU General Public License version 3 ([LICENSE](LICENSE)).
The source code in this repository contains no third-party libraries; the build downloads
them (JUCE via CMake `FetchContent`) or includes them optionally from a local path (ASIO
SDK). The distributed binaries (VST3 plugin, standalone) contain code from the following
projects. Every component is used under a GPLv3-compatible licence or under its GPLv3 option.

| Component | Version | Licence under which it is used here | Licence text |
| :--- | :--- | :--- | :--- |
| JUCE (Raw Material Software Ltd.) | 7.0.12 | GPLv3 (alternative to the JUCE 7 EULA); modules `juce_audio_basics`, `juce_audio_devices`, `juce_core`, `juce_events` ISC | JUCE sources: `LICENSE.md`, https://github.com/juce-framework/JUCE/tree/7.0.12 |
| VST3 SDK (Steinberg Media Technologies GmbH), shipped with JUCE | 3.7.8 | GPLv3 (alternative to the proprietary Steinberg VST3 licence) | JUCE sources: `modules/juce_audio_processors/format_types/VST3_SDK/LICENSE.txt` |
| zlib (Jean-loup Gailly, Mark Adler), included in JUCE | JUCE 7.0.12 | zlib licence | JUCE sources: `modules/juce_core/zip/zlib/zlib.h` |
| libpng, included in JUCE | JUCE 7.0.12 | libpng licence | JUCE sources: `modules/juce_graphics/image_formats/pnglib/LICENSE` |
| IJG libjpeg (Independent JPEG Group), included in JUCE | JUCE 7.0.12 | IJG licence | JUCE sources: `modules/juce_graphics/image_formats/jpglib/README` |
| FLAC (Xiph.Org Foundation), included in JUCE | JUCE 7.0.12 | BSD-3-Clause | JUCE sources: `modules/juce_audio_formats/codecs/flac/Flac Licence.txt` |
| Ogg Vorbis (Xiph.Org Foundation), included in JUCE | JUCE 7.0.12 | BSD-3-Clause | JUCE sources: `modules/juce_audio_formats/codecs/oggvorbis/Ogg Vorbis Licence.txt` |
| ASIO SDK (Steinberg Media Technologies GmbH), Windows standalone only, with `WDF_ASIO_SDK_DIR` | from the GPLv3 release of October 2025 | GPLv3 (alternative to the proprietary ASIO licence) | licence file of the ASIO SDK used |

## Notes on redistribution

- **GPLv3 obligations:** whoever distributes binaries must include or offer the complete
  source code of this repository in the matching version. The third-party libraries are
  fully determined by the table (fixed versions).
- **JUCE splash screen:** under the GPLv3 option the "Made with JUCE" splash screen may be
  omitted; `CMakeLists.txt` therefore sets `JUCE_DISPLAY_SPLASH_SCREEN=0`. If the project
  moves to a JUCE Personal licence, it must be shown again.
- **ASIO:** older ASIO SDK versions (before October 2025) were only available under the
  proprietary Steinberg licence. A GPL distribution with ASIO needs the SDK from the GPLv3
  release; builds without `WDF_ASIO_SDK_DIR` contain no ASIO code.
- **IJG:** This software is based in part on the work of the Independent JPEG Group.
- **Trademarks:** VST is a trademark of Steinberg Media Technologies GmbH, registered in
  Europe and other countries. ASIO is a trademark of Steinberg Media Technologies GmbH. All
  other product and manufacturer names mentioned are trademarks of their respective owners;
  see the [trademark notice in the README](README.md#trademark-notice).
- **Reference data:** origin of third-party data sheets and curves:
  [docs/reference-data/third-party-sources.md](docs/reference-data/third-party-sources.md).
