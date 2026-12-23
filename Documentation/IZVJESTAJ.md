# Izvještaj o razvoju, verzija 1.0.0

Sve faze iz specifikacije su implementirane. Windows build je kompajliran i provjeren; ostaju macOS build i test u DAW-u (`Documentation/DAW_TEST.md`).

## Šta je provjereno u ovoj verziji
- **Windows x64 (GitHub Actions, 23. 12. 2026):** kompajlirano bez grešaka; svi automatski testovi prolaze; pluginval na nivou strogosti 7 (od 10) prijavljuje SUCCESS za svih 26 grupa provjera; Windows instaler `EWS-4-1.0.0-Windows-x64.exe` je napravljen.
- **macOS i Linux:** verzija 1.0.0 nije kompajlirana. (Verzija 0.2 jeste na Linuxu.)
- **DAW:** nije testirano. Lista za provjeru je u `Documentation/DAW_TEST.md`.
- Windows build je pronašao jednu grešku, i ona je ispravljena: Spectral Freeze na punom intenzitetu je zamrzavao tihi početak note.

## Novo u 1.0.0
| Oblast | Šta je urađeno |
|---|---|
| Ispravka greške | Glas je routing mod čitao izvan svog niza parametara, pa Serial i Hybrid routing nisu pouzdano radili. Sada ga dobija iz globalnih parametara. Dodat je test. |
| Routing | Opcija **Feedback**: veza koja zatvara petlju više se ne odbija, nego prolazi kroz kašnjenje od 32 uzorka i soft clip. |
| Modulacija | LFO u modu *Note Loop* i *One Shot* radi zasebno za svaki glas, pa svaka nota akorda počinje svoj ciklus. |
| Spektralna obrada | Spektralni procesor postoji i na svakom od 4 engine-a, uz globalni. Ostali engine-i se kasne za isto toliko, pa ostaju poravnati. Latencija se sabira (2048 + 2048). |
| Konvolucija | Uvoz vlastitog impulsa (WAV/AIFF, do 12 s, koristi se do 3.9 s). Length skraćuje impuls, Tone ga zatamnjuje, Density mijenja širinu. Čuva se u projektu i može se ponovo povezati (Relink). |
| Preseti efekata | Dugme `...` na svakom slotu: Subtle, Medium, Extreme, kopiranje, lijepljenje i korisnički preseti (`.ewsfx`). |
| Wavetable editor | *Spread 0/4/16/64*: crtani potez mijenja i susjedne frejmove, sa mekim prelazom. |
| Fabrička biblioteka | 237 preseta u 16 kategorija: 24 ručno napravljena, 21 sloj iz demo kompozicija i 192 iz šablona po kategoriji (`Tools/make_presets.py`). |
| Spectral Freeze | Na punom intenzitetu snimak spektra još oko 0.4 s prati najglasniji dio note, pa spora ataka više nije zamrznuta kao tišina. |
| Stanje | Modulacione destinacije se čuvaju i po ID-u parametra, pa projekti ostaju ispravni kad buduće verzije dodaju parametre. |
| Distribucija | macOS `.pkg` sa potpisivanjem i notarizacijom, Windows Inno Setup instaler, Linux `.tar.gz`. Uz to provjera pluginval-om u GitHub Actions. Sve se pokreće samo ručno. |

## Mjerenja (verzija 0.2, Linux x64)
| Mjerenje | Rezultat |
|---|---|
| Alokacije memorije u audio pozivu | 0 |
| Najjači aliasing (pila, C6-C8) | -88.7 dB |
| Tačnost koraka na 120 BPM | u okviru 1 uzorka |
| 24 glasa x 4 engine-a, ECO / NORMAL / HIGH | oko 30 / 41 / 62 % jednog jezgra testne mašine |

## Poznata ograničenja
- Hard sync ima jednostavnu korekciju, pa jak sync na visokim notama ima više aliasinga od običnog oscilatora.
- LFO-i u modu *Free Loop* i *Ping Pong* su globalni. Rade za sve glasove zajedno, kao kod većine sintisajzera.
- Generisani preseti iz šablona su provjereni samo programski: da li su poznati svi parametri. Nisu slušani ni mjereni.
- Za potpisivanje je potreban Apple Developer ID i (za Windows) code-signing sertifikat. Bez njih instaleri rade, ali sistem upozorava korisnika.

## Kako napraviti instalere
1. Na GitHubu otvorite **Actions > Build EWS-4 > Run workflow** i ostavite uključeno "Also build installers".
2. Za potpisan macOS paket dodajte u **Settings > Secrets and variables > Actions**: `MAC_CERT_P12` (base64 .p12 fajla), `MAC_CERT_PASSWORD`, `MAC_APP_SIGN_ID` i `MAC_INSTALLER_SIGN_ID`.
   Za notarizaciju pokrenite `packaging/macos/package.sh` lokalno, sa `MAC_NOTARY_PROFILE`.
3. Lokalno: `packaging/macos/package.sh build 1.0.0`, `packaging/linux/package.sh build 1.0.0`, a na Windowsu `iscc packaging\windows\EWS-4.iss`.
