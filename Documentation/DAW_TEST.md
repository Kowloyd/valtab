# Test u DAW-u: lista za provjeru

Za verziju 1.0.0 svaku stavku treba proći bar u jednom DAW-u na macOS-u (Logic Pro, AU) i jednom na Windowsu (VST3).
Uz rezultat zapišite DAW, njegovu verziju, sistem i procesor.

## 1. Učitavanje
- [ ] Plugin se pojavljuje u listi instrumenata pod "EWS Audio".
- [ ] Logic: `auval -v aumu Ews4 Ewsa` završava sa "AU VALIDATION SUCCEEDED".
- [ ] Prozor se otvara, svih 10 stranica radi, a promjena veličine (50-150 %) ne razmazuje grafiku.
- [ ] Zatvaranje i ponovno otvaranje prozora dok zvuk svira ne pravi pucketanje.

## 2. Zvuk i MIDI
- [ ] Note sviraju na svim brzinama odsvirane note, nijedna ne ostaje da visi.
- [ ] Pitch bend, mod wheel i sustain pedala rade.
- [ ] MPE (ako imate kontroler): bend, pritisak i slide po noti.
- [ ] MIDI Learn: desni klik na knob, pa okrenite kontroler.

## 3. Tempo i transport
- [ ] Arpeggiator i sekvencer prate tempo projekta, i kad se tempo mijenja usred pjesme.
- [ ] Stop i ponovni Play: ništa ne ostaje da svira.
- [ ] Petlja (loop): pattern počinje od pravog koraka na svakom ponavljanju.
- [ ] MIDI out (Arp, "Send generated notes to MIDI out") se može snimiti na drugi kanal.

## 4. Automatizacija i stanje
- [ ] Snimite automatizaciju Cutoff-a i Morph X-a, pa je pustite: pomjeranje je glatko.
- [ ] Sačuvajte projekat, zatvorite DAW, otvorite ga: zvuk, scene, crtani lane-ovi i MIDI Learn su isti.
- [ ] Projekat sa uvezenim wavetable-om, uzorkom i impulsom: poslije pomjeranja fajlova pojavljuje se "Missing", a Relink ih vraća.
- [ ] Preseti: listanje strelicama, pretraga, favoriti, čuvanje korisničkog preseta.

## 5. Latencija
- [ ] Uključite spektralni procesor (FX > SPECTRAL): DAW prijavljuje 2048 uzoraka latencije, a sa još jednim na engine-u 4096. Snimljeni zvuk je poravnat sa ostalim trakama.

## 6. Opterećenje
- [ ] Zapišite CPU za Init preset sa 4 note, i za "Four Rivers" sa 8 nota, u svakom kvalitetu (ECO, NORMAL, HIGH).
- [ ] Buffer od 32 do 2048 uzoraka: bez prekida zvuka pri normalnom opterećenju.
- [ ] Offline bounce daje isti zvuk kao reprodukcija u realnom vremenu.

## 7. Više instanci
- [ ] Osam instanci istovremeno, svaka sa drugim presetom.
- [ ] Duplikat trake: obje instance zvuče isto.
