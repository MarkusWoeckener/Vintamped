# Drittanbieterhinweise

Vintamped steht unter der GNU General Public License Version 3 ([LICENSE](LICENSE)).
Der Quellcode dieses Repos enthaelt keine Fremdbibliotheken; der Build laedt sie
(JUCE per CMake `FetchContent`) oder bindet sie optional aus einem lokalen Pfad ein
(ASIO-SDK). Die ausgelieferten Binaerdateien (VST3-Plugin, Standalone) enthalten Code
der folgenden Projekte. Jede Komponente wird unter einer GPLv3-kompatiblen Lizenz bzw.
unter ihrer GPLv3-Option verwendet.

| Komponente | Version | Lizenz, unter der sie hier verwendet wird | Lizenztext |
| :--- | :--- | :--- | :--- |
| JUCE (Raw Material Software Ltd.) | 7.0.12 | GPLv3 (Alternative zur JUCE-7-EULA); Module `juce_audio_basics`, `juce_audio_devices`, `juce_core`, `juce_events` ISC | JUCE-Quellen: `LICENSE.md`, https://github.com/juce-framework/JUCE/tree/7.0.12 |
| VST3-SDK (Steinberg Media Technologies GmbH), mit JUCE ausgeliefert | 3.7.8 | GPLv3 (Alternative zur proprietaeren Steinberg-VST3-Lizenz) | JUCE-Quellen: `modules/juce_audio_processors/format_types/VST3_SDK/LICENSE.txt` |
| zlib (Jean-loup Gailly, Mark Adler), in JUCE enthalten | JUCE 7.0.12 | zlib-Lizenz | JUCE-Quellen: `modules/juce_core/zip/zlib/zlib.h` |
| libpng, in JUCE enthalten | JUCE 7.0.12 | libpng-Lizenz | JUCE-Quellen: `modules/juce_graphics/image_formats/pnglib/LICENSE` |
| IJG libjpeg (Independent JPEG Group), in JUCE enthalten | JUCE 7.0.12 | IJG-Lizenz | JUCE-Quellen: `modules/juce_graphics/image_formats/jpglib/README` |
| FLAC (Xiph.Org Foundation), in JUCE enthalten | JUCE 7.0.12 | BSD-3-Clause | JUCE-Quellen: `modules/juce_audio_formats/codecs/flac/Flac Licence.txt` |
| Ogg Vorbis (Xiph.Org Foundation), in JUCE enthalten | JUCE 7.0.12 | BSD-3-Clause | JUCE-Quellen: `modules/juce_audio_formats/codecs/oggvorbis/Ogg Vorbis Licence.txt` |
| ASIO-SDK (Steinberg Media Technologies GmbH), nur Windows-Standalone mit `WDF_ASIO_SDK_DIR` | ab der GPLv3-Freigabe vom Oktober 2025 | GPLv3 (Alternative zur proprietaeren ASIO-Lizenz) | Lizenzdatei des verwendeten ASIO-SDK |

## Hinweise zur Weitergabe

- **GPLv3-Pflichten:** Wer Binaerdateien weitergibt, muss den vollstaendigen
  Quellcode dieses Repos in der passenden Version mitliefern oder anbieten. Die
  Fremdbibliotheken sind ueber die Tabelle eindeutig bestimmt (Versionen fest).
- **JUCE-Splashscreen:** Unter der GPLv3-Option darf der Splashscreen "Made with JUCE"
  entfallen; `CMakeLists.txt` setzt deshalb `JUCE_DISPLAY_SPLASH_SCREEN=0`. Wechselt das
  Projekt zu einer JUCE-Personal-Lizenz, muss er wieder an.
- **ASIO:** Aeltere ASIO-SDK-Versionen (vor Oktober 2025) gab es nur unter der
  proprietaeren Steinberg-Lizenz. Fuer eine GPL-Weitergabe mit ASIO muss das SDK aus der
  GPLv3-Freigabe stammen; Builds ohne `WDF_ASIO_SDK_DIR` enthalten keinen ASIO-Code.
- **IJG:** This software is based in part on the work of the Independent JPEG Group.
- **Marken:** VST ist eine Marke der Steinberg Media Technologies GmbH, eingetragen in
  Europa und anderen Laendern. ASIO ist eine Marke der Steinberg Media Technologies GmbH.
  Alle anderen genannten Produkt- und Herstellernamen sind Marken ihrer jeweiligen
  Inhaber; zum Markenhinweis siehe [README](README.md#markenhinweis).
- **Referenzdaten:** Herkunft fremder Datenblaetter und Kurven:
  [docs/reference-data/third-party-sources.md](docs/reference-data/third-party-sources.md).
