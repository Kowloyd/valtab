# Arhitektura

    MIDI -> NoteEngine (Arp -> Sequencer) -> VoiceManager (24 glasa)
    Glas: 4 engine-a -> filter -> amp envelope -> routing između engine-a -> 4 stereo busa
    Bus:  3 insert efekta po engine-u -> zbir -> globalni filter -> STFT procesor -> 8 globalnih efekata -> Master

| Folder | Sadržaj |
|---|---|
| `Core` | `Params` (svih 558 parametara u jednoj tabeli), `Arrays` (crtani podaci: parcijali, lane-ovi, pattern-i), `Processor`, `State`, `Master` |
| `Engines` | četiri nezavisna engine-a; zajednički je samo `EngineContext` |
| `Voice` | glas, raspodjela glasova, envelope, filteri |
| `Wavetable` | band-limited mipmap tabele, 14 fabričkih tabela, analiza i konverzija audija |
| `Sequencer` | arpeggiator i sekvencer sa zajedničkim satom i ugovorom o redoslijedu |
| `Modulation` | LFO, Motion Lanes, Random, Step, Chaos |
| `Routing` | redoslijed obrade i odbijanje petlji |
| `SpectralProcessing`, `Effects` | STFT procesor i 19 efekata |
| `Generative`, `Presets`, `AudioImport` | generator, preseti, uzorci |
| `GUI` | izgled, kontrole, 10 stranica |

## Pravila koja treba zadržati
1. **Audio nit ne alocira i ne čeka.** Tabele, uzorci i impulsni odzivi prave se na radnoj niti i predaju kroz `RtSwap`. Test broji `malloc`/`free` u `processBlock`.
2. **Parametri se dodaju, ne preimenuju.** Projekti i preseti pamte tekstualni ID.
3. **Kontrolni takt je 32 uzorka** (`kTick`). Note, koraci i gate dijele blok, pa su tačni na uzorak.
4. **Diskretne promjene** (algoritam, tabela, filter) prolaze kroz `Declick`; scene mijenjaju diskretna podešavanja u kratkom utišavanju.

## Arp + Sequencer
- Samo Arp: takt arpeggiatora pokreće note.
- Samo Seq: *Note* i *Hybrid* pokreću note; *Pitch*, *Rhythmic* i *Modulation* upravljaju glasom koji već traje.
- Oba, uz *Note* ili *Hybrid*: sekvencer je jedini sat, a svaki aktivan korak uzima sljedeću notu iz redoslijeda arpeggiatora. Zato jedan korak ne može dati duplu notu.

## Tempo
Prednost ima host, zatim MIDI clock, pa interni *Tempo*.

## Unison u Spectral engine-u
Broj parcijala po glasu je ograničen (ECO 64, NORMAL 128, HIGH 256) i dijeli se na unison glasove.
