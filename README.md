# EWS-4: Experimental Wavetable Synthesizer

Sintisajzer sa četiri engine-a (Organic, Spectral, Texture, Mutation) u C++20 / JUCE 9 / CMake. Verzija 1.0.0, sa 237 fabričkih preseta. Isti kod daje VST3, AU i Standalone za macOS, Windows i Linux. "EWS-4" je radni naziv: mijenja se u `CMakeLists.txt` (PRODUCT_NAME, COMPANY_NAME, BUNDLE_ID, kodovi proizvođača).

## Kako dobiti plugin

### Način 1: GitHub ga kompajlira umjesto vas (ne treba ništa instalirati)
1. Napravite novi repozitorijum na GitHubu i ubacite sadržaj ovog foldera, uključujući skriveni folder `.github`.
2. Otvorite karticu **Actions**, izaberite "Build EWS-4" i kliknite **Run workflow**. Build se nikad ne pokreće sam.
3. Kad završi, na dnu te stranice preuzmite `EWS-4-macOS-universal`, `EWS-4-Windows-x64` ili `EWS-4-Linux-x64`.

### Način 2: na svom računaru
Potrebno: CMake 3.22+, git i kompajler (macOS: Xcode; Windows: Visual Studio 2022 sa C++ alatima; Linux: g++ 11+ i paketi iz `.github/workflows/build.yml`).

    cmake -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release

JUCE se preuzima sam. Plugin se poslije builda kopira u korisnički folder za plugine (isključuje se sa `-DEWS_COPY=OFF`).

| Sistem | VST3 | AU |
|---|---|---|
| macOS | `~/Library/Audio/Plug-Ins/VST3` | `~/Library/Audio/Plug-Ins/Components` |
| Windows | `C:\Program Files\Common Files\VST3` (potrebna administratorska prava) | nema |
| Linux | `~/.vst3` | nema |

macOS build nije potpisan Apple sertifikatom. Ako ga preuzmete sa interneta, sistem ga može blokirati dok ne pokrenete `xattr -dr com.apple.quarantine <putanja do plugina>`.

Testovi: `ctest --test-dir build -C Release --output-on-failure`

Instaleri: u **Actions > Build EWS-4 > Run workflow** ostavite uključeno "Also build installers". Detalji i potpisivanje su u `Documentation/IZVJESTAJ.md`.

**Status:** Windows build verzije 1.0.0 je kompajliran i prošao je sve testove i pluginval. macOS i Linux build verzije 1.0.0 nisu pokretani. Detalji su u `Documentation/IZVJESTAJ.md`.

## Prvi koraci
- Desni klik na bilo koji knob: **Modulate with**, **MIDI Learn**, **Reset**.
- Dupli klik na knob vraća početnu vrijednost.
- Routing: izaberite *Hybrid*, pa povucite od jednog kruga do drugog. Dupli klik na broj briše vezu. Uz *Feedback* su dozvoljene i petlje.
- Sekvencer: uključite ga i držite jednu dugu notu.
- Scene: *Store* u najmanje dvije scene, pa pomjerajte tačku na XY polju.
- Efekti: dugme `...` na slotu daje početna podešavanja i korisničke presete. *Load impulse* učitava vlastiti prostor za Convolution Reverb.

## Fotografije i stranice
| Fotografija | Stranica / modul | Boje |
|---|---|---|
| IMG_3024, magličasta staza | MAIN, Routing | siva, maslinasta |
| IMG_3023, šuma | WAVETABLE, engine Organic | mahovina, borova |
| IMG_3145, svjetlosni tragovi | SPECTRAL, engine Spectral | tirkizna, grimizna |
| IMG_3165, krem površina | GRANULAR, engine Texture | kašmir, terakota |
| IMG_3015, žar | MUTATION, engine Mutation | narandžasta, crvena |
| IMG_3032, more | MOTION, Presets | tamni petrol, plava |
| IMG_3003, crvene i tirkizne pruge | SEQUENCER | signalna crvena, petrol |
| IMG_3008, noćna avenija | ARPEGGIATOR, Voice | topla ćilibarna |
| IMG_3011, petrol sa crvenim svjetlima | FX | petrol, crvena |
| IMG_3143, svijetli luk | SCENES, Master | ćilibarna na crnom |

Boje su u `Source/GUI/Look.cpp` (`skin`), fotografije u `Resources/Photos`. Zamjena slike istim imenom mijenja modul bez promjene koda.

## Dalje
- `Documentation/IZVJESTAJ.md`: šta radi, šta je testirano, šta još nije urađeno
- `Documentation/ARHITEKTURA.md`: struktura koda i tok signala
- `Documentation/DAW_TEST.md`: lista za provjeru u DAW-u

## Licence
JUCE je pod AGPLv3 ili komercijalnom licencom. Ako plugin prodajete ili dijelite bez izvornog koda, provjerite uslove na juce.com. Font Fira Sans: SIL Open Font License (`Resources/Fonts/OFL.txt`).
