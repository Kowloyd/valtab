# Izvještaj o razvoju, verzija 0.1.0

Prvi funkcionalan prototip iz tačke 25 specifikacije, plus veći dio faza 2-14.

## Testirano (Linux x64, g++ 13, JUCE 9.0.7)
- VST3 i Standalone se kompajliraju. VST3 je učitan u testni JUCE host: svira, čuva stanje, otvara prozor.
- Automatski testovi: 123 od 123 prolazi (`Tests/Tests.cpp`).
- Gotovo svi testovi zvuka i cijeli test interfejsa prošli su i pod AddressSanitizer / UndefinedBehaviorSanitizer bez greške.
- Izvorni kod sintaksno prolazi i kroz clang.

| Mjerenje | Rezultat |
|---|---|
| Alokacije memorije u audio pozivu | 0 |
| Najjači aliasing (pila, C6-C8) | -88.7 dB |
| Tačnost koraka na 120 BPM | u okviru 1 uzorka |
| 24 glasa x 4 engine-a, ECO / NORMAL / HIGH | oko 30 / 41 / 62 % jednog jezgra testne mašine |
| Init preset, 4 note | oko 1.5 % |
| Dugi test | 10 minuta zvuka kroz sve presete, bez greške |

## Nije testirano
- **AU, macOS i Windows build.** Kod i CI skripta postoje, ali ovdje nisu kompajlirani. CI na macOS-u pokreće i Apple `auval`.
- **Logic Pro, Ableton Live, REAPER.** Nijedan DAW nije pokrenut, kao ni fizička MIDI ili MPE klavijatura.
- **Slušni sud.** Zvuk je provjeren mjerenjem, ne slušanjem.

## Status po fazama
| Faza | Status | Šta nedostaje |
|---|---|---|
| 1 Foundation | urađeno | |
| 2 Organic | urađeno | |
| 3 Spectral | urađeno | |
| 4 Texture | urađeno | pregled biblioteke uzoraka; sada: dijalog za fajlove i 4 korisnička slota |
| 5 Mutation | urađeno | |
| 6 Wavetable editor i import | urađeno | uređivanje više frejmova odjednom |
| 7 Modulacija i MPE | urađeno | LFO-i su globalni, ne po glasu |
| 8 Arpeggiator | urađeno | |
| 9 Sequencer | urađeno | |
| 10 Routing | urađeno | povratna veza između engine-a nije ponuđena, petlje se odbijaju |
| 11 Spektralna obrada i efekti | djelimično | spektralni procesor je samo na globalnom nivou; konvolucija koristi generisane prostore, bez uvoza IR fajla; nema preseta po efektu |
| 12 Scene | urađeno | |
| 13 GUI | urađeno | |
| 14 Preseti i generator | djelimično | 24 fabrička preseta (cilj iz tačke 26 je 200-300) |
| 15 Finalizacija | nije urađeno | testovi u DAW-ovima, potpisivanje, instaleri |

Ograničenja: hard sync ima dvotačkastu korekciju, pa jak sync na visokim notama ima više aliasinga od običnog oscilatora. Spektralni procesor dodaje 2048 uzoraka latencije dok je uključen.

## Predloženi sljedeći korak
macOS build i Logic Pro na Apple Siliconu, kako traži tačka 25, prije daljeg širenja.
