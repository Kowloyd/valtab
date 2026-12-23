# Arhitektura

    MIDI -> NoteEngine (Arp -> Sequencer) -> VoiceManager (24 glasa)
    Glas: 4 engine-a -> filter -> amp envelope -> routing između engine-a (+ povratna veza sa kašnjenjem od 32 uzorka) -> 4 stereo busa
    Bus:  3 insert efekta -> spektralni procesor engine-a -> zbir -> globalni filter -> globalni spektralni procesor -> 8 globalnih efekata -> Master

| Folder | Sadržaj |
|---|---|
| `Core` | `Params` (svi parametri u jednoj tabeli), `Arrays` (crtani podaci: parcijali, lane-ovi, pattern-i), `Processor`, `State`, `Master` |
| `Engines` | četiri nezavisna engine-a; zajednički je samo `EngineContext` |
| `Voice` | glas (uključujući LFO po glasu), raspodjela glasova, envelope, filteri |
| `Wavetable` | band-limited mipmap tabele, 14 fabričkih tabela, analiza i konverzija audija |
| `Sequencer` | arpeggiator i sekvencer sa zajedničkim satom i ugovorom o redoslijedu |
| `Modulation` | LFO, Motion Lanes, Random, Step, Chaos |
| `Routing` | redoslijed obrade, odbijanje petlji ili njihova povratna veza |
| `SpectralProcessing`, `Effects` | STFT procesor, 19 efekata, impulsni odzivi (generisani ili iz fajla) |
| `Generative`, `Presets`, `AudioImport` | generator, preseti (`FactoryBank.inc` pravi `Tools/make_presets.py`), uzorci |
| `GUI` | izgled, kontrole, 10 stranica |
| `packaging` | instaleri za macOS, Windows i Linux |

## Pravila koja treba zadržati
1. **Audio nit ne alocira i ne čeka.** Tabele, uzorci i impulsni odzivi prave se na radnoj niti i predaju kroz `RtSwap`. Test broji `malloc`/`free` u `processBlock`.
2. **Parametri se dodaju, ne preimenuju.** Projekti i preseti pamte tekstualni ID; modulacione destinacije se čuvaju i po ID-u.
3. **Kontrolni takt je 32 uzorka** (`kTick`). Note, koraci i gate dijele blok, pa su tačni na uzorak. Povratna veza između engine-a kasni tačno jedan takt.
4. **Diskretne promjene** (algoritam, tabela, filter) prolaze kroz `Declick`; scene mijenjaju diskretna podešavanja u kratkom utišavanju.
5. **Glas vidi samo svoje parametre** (`vp`, prvih `kNumVoiceParams`). Globalne vrijednosti, kao routing mod ili LFO podešavanja, čita iz `VoiceShared::gp`.

## Arp + Sequencer
- Samo Arp: takt arpeggiatora pokreće note.
- Samo Seq: *Note* i *Hybrid* pokreću note; *Pitch*, *Rhythmic* i *Modulation* upravljaju glasom koji već traje.
- Oba, uz *Note* ili *Hybrid*: sekvencer je jedini sat, a svaki aktivan korak uzima sljedeću notu iz redoslijeda arpeggiatora. Zato jedan korak ne može dati duplu notu.

## Tempo
Prednost ima host, zatim MIDI clock, pa interni *Tempo*.

## Latencija
Globalni spektralni procesor: 2048 uzoraka. Spektralni procesor na bilo kom engine-u: još 2048, a ostali busevi se kasne za isto toliko.

## Preseti
`python3 Tools/make_presets.py` ponovo pravi `Source/Presets/FactoryBank.inc` i provjerava da svaki token postoji.
