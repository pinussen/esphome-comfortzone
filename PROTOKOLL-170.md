# Protocol 170: överlappande läsningar och fler avkodade värden

Analys 2026-10-24 av pump `656fde02`, genom ESP32 `08:B6:1F:38:5A:C0`.
Denna undersökning var passiv: inga pumpinställningar ändrades och ingen OTA gjordes.

## Underlag och begränsningar

- Marsfångsterna: `/home/bjwl/comfortzone-debug-{1,2,3}.pcap`.
- Tidigare färsk fångst: `/home/bjwl/comfortzone-write-probe-2026-10-24-idle-edge/capture.pcap`.
- Ny fyraminutersfångst: `/home/bjwl/comfortzone-passive-decode-2026-10-24/`.
  Där finns `capture.pcap`, `device.log`, `events.json` (API-värden),
  `decoded.json` (avkodning och registerstatistik), `events.csv` (pumpens historik)
  och `capture_readonly.py` (det använda insamlingsskriptet).

Den nya fångsten innehåller 763 CRC-giltiga ramar, 374 läsfrågor och 389 lässvar,
fördelade på 35 lästa registeradresser. UDP-forwarding garanterar inte att varje
busstransaktion finns med; antalet frågor och svar skiljer sig också i fångsten.
Pumpens minneskortsstatus antecknades inte. Inga slutsatser om exakt vilka
register som försvinner utan kort kan dras ännu.

## Tre olika sorters upprepning

1. **Gamla debug-dubletter.** Marsfångsterna har 22 839 giltiga ramar, varav
   21 687 är identiska med föregående ram inom 100 ms (95,0 procent).
   Detta stämmer med det tidigare hittade felet där debug-forwardingen skickade
   samma mottagningsbuffert flera gånger. Den nya fångsten har noll sådana
   snabba upprepningar. Måttet ensamt bevisar inte orsaken till en dublett.
2. **Återkommande läsning av oförändrade värden.** Historik och inställningar
   läses om även när innehållet inte har ändrats. De tre historikblockens
   8 176 databytes utgör 26,0 procent av svarens totalt 31 482 databytes.
   Detta är andel av fångade svarsdata, inte andel av all trafik på ledningen.
3. **Överlappande adressområden.** Små block och stora block delar samma bytes.
   Registrets sista tre bytes tolkas som bank, adressens låga byte, höga byte.
   Adressen är en byteadress inom banken. Det gäller de jämförda områdena;
   bitkommandon i andra banker ska inte automatiskt tolkas likadant.

Exempel med oförändrade inställningsbytes i den nya fångsten:

| Bank | Blockens startadresser | Gemensamma bytes per jämförelse | Helt lika jämförelser |
| --- | --- | ---: | ---: |
| 00 | 0214 / 029d | 23 | 3/3 |
| 00 | 02c6 / 0320 | 87 | 4/4 |
| 00 | 0320 / 0377 | 84 | 6/6 |
| 00 | 0377 / 03d2 | 87 | 4/4 |
| 00 | 0429 / 049e | 60 | 8/8 |
| 00 | 049e / 04da | 55 | 8/8 |

Jämförelserna använder svar högst tio sekunder från varandra. Nollfyllda
områden redovisas också i JSON men räcker inte som bevis för adressmodellen.
Levande temperaturer, räknare och klockslag kan ändras mellan två läsningar.

## Avkodade områden

Adresser nedan är hexadecimala byteadresser. Värdena är exempel från fångsterna,
inte löften om aktuella värden efter undersökningen.

| Bank:adress | Tolkning | Format / exempel | Stöd |
| --- | --- | --- | --- |
| 00:02a5 | Värmekurva | uint8, 5 | Tidigare paneländringar dokumenterade i biblioteket; finns även i överlappande block |
| 00:02a6 | Befintligt värmebörvärde | LE16 / 10, 30,0 °C | Befintlig avkodning och återläsning |
| 00:0373 | Varmvattenbörvärde | LE16 / 10, 53,1 °C | Tidigare panelbekräftat; syns också i 00:c602 |
| 00:0419 | Dagar till filterbyte | LE16, 55 | Befintlig avkodning, båda överlappande block |
| 01:0004 | Pumpens klocka | Binära byte: timme, minut, sekund, dag, månad, år sedan 2000, veckodag | Kalendergiltiga datum och löpande tid |
| 01:0032 + 2×n | Givarfält TEn | Signed LE16 / 10 | Samma bytes i stora och korta ramar; befintliga givarnamn behålls |
| 01:0062 | TE24, varmvatten | Signed LE16 / 10 | Sista två databytes i korta temperatursvaret |
| 05:002c, 0030, 0034 | Kompressor-, tillsats-, varmvattenenergi | LE32 / 100 kWh | Exakt samma fält som i befintlig lång avkodning |
| 05:0038, 003c | Kompressor-/total drifttid | LE32 minuter | Samma fält som i befintlig lång avkodning |

Offlineverktyget visar även TE10 (26,1 °C i dessa fångster), utan att gissa
vilken fysisk givare den motsvarar. Det markerar -990/-999 som saknade
temperaturvärden; råbytes finns kvar i PCAP. Det ändrar inte sensorer i HA.

Om pumpens klocka tolkas som Europe/Stockholm ligger den cirka 4 minuter och
8 sekunder före fångstdatorns tidsstämplar (247–248 sekunder i samtliga
avkodade klocksvar). Ingen klocka ändrades. Historikens tider återges som
pumpen lagrat dem, utan automatisk korrigering av denna skillnad.

## Daterad historik: bank 03, adress 0d15

Blocken `03 15 0d`, `03 c7 0d` och början av `03 79 0e` bildar ett
sammanhängande område på 422 bytes:

- En inledande byte, 26 i den nya fångsten.
- 30 poster à 14 bytes: dag, månad, år sedan 2000, timme, minut, sekund,
  två ännu inte namngivna kodbyte samt sex ytterligare bytes.
- En avslutande byte. Dess betydelse är okänd.

Alla 30 poster har giltiga datum. Den nya fångstens datum sträcker sig från
2026-03-22 till 2026-10-16. Marsfångsterna ger samma struktur med datum från
2026-01-06 till 2026-02-27. Poster passerar ramgränser, så varje ram kan inte
avkodas oberoende som en hel lista.

Exempel, de två kodbytena återges utan att tillskrivas en obekräftad betydelse:

| Datum enligt pumpen | Kodbyte 1 | Kodbyte 2 |
| --- | ---: | ---: |
| 2026-09-20 10:27:33 | 1 | 18 |
| 2026-09-20 10:27:38 | 2 | 18 |
| 2026-09-20 10:27:40 | 3 | 18 |
| 2026-10-16 07:50:45 | 0 | 0 |

Ordningen och huvudbyten är förenliga med en ringbuffert: nästa skrivplats
skulle vara plats 26 (nollbaserat). Kod 18 och 1 återkommer i sekvenserna
1→2→3. Det liknar larmhändelser med tillståndsövergångar, men betydelser som
"aktiverat", "kvitterat" eller "återställt" är **inte bekräftade**.
Historiken kan vara lagrad internt även om minneskortet orsakar extra läsningar.

## Två temperaturserier i flyttalsformat

Bank 01 vid adresserna `00e1` och `0111` innehåller vardera 12 little-endian
float32-värden. Delat med tio ger de temperaturer som ligger mycket nära
givarfälten. De återfinns i blocket `01 b2 00`.

Exempel från tidigare fångst:

| Index | Serie 00e1 | Serie 0111 | Trolig motsvarighet |
| --- | ---: | ---: | --- |
| 0 | 10,300 | 10,300 | TE0 |
| 1 | 36,201 | 36,206 | TE1 |
| 2 | 26,600 | 26,600 | TE2 |
| 3 | 23,900 | 23,900 | TE3 |
| 4 | 43,723 | 44,060 | TE4 |
| 5 | 36,540 | 36,582 | TE5 |
| 6 | 7,400 | 7,001 | TE6 |
| 7 | 51,700 | 51,700 | TE24 |
| 8 | 5,616 | 4,628 | TE7 |
| 9–10 | 0 | 0 | Okänt |
| 11 | 26,100 | 26,100 | TE10 |

Seriernas skillnader kan bero på filtrering eller olika uppdateringstid.
Det är inte fastställt vilken som är rå, filtrerad eller tidigare avläsning.
Fler decimaler innebär inte att givarna mäter mer exakt. Dessa fält finns
enbart som tydligt märkta kandidater i offlineanalysen.

## Ändring i avkodaren

Två tidigare outnyttjade korta svar har nu riktiga avkodare:

- `01 04 00`, 118 bytes totalt: nio befintliga temperaturgivare.
- `05 2c 00`, 42 bytes totalt: fem befintliga energi-/drifttidsräknare.

Under fyra minuter fångades 17 sådana temperatursvar men bara tre fulla
temperaturblock, samt 13 korta räknarsvar men bara två fulla energiblock.
I tidigare fångst kom korta svar ungefär var sjunde sekund; i den nya fångsten
är intervallen ojämnare. Samma temperaturadress används även för ett 28-byte
klocksvar. Detta ska inte tolkas som ett temperatursvar.

Denna ändring gör läsningen mindre beroende av de stora blocken, vilket är
relevant för minneskortshypotesen. Den löser inte den ännu öppna skrivfrågan.

Validering: fem Python-tester med fångade ramar, hosttester under ASan/UBSan
med 23 241 återspelade ramar, samt lyckat ESPHome 2026.10.0 / ESP-IDF 5.5.6-bygge.
Testerna täcker bland annat korta svar utan föregående stort block, avklippt
TE24, annan protokollversion, CRC-fel, blockgränser i historiken och för gamla
eller saknade historikdelar.

**Uppdatering 2026-10-25:** avkodarna är nu installerade tillsammans med
DE-pulstestet i bygget `2026-10-25 00:39:02 +0200`, SHA-256
`6bb51144ac49433c3ba66de7002313c61579b89b922238bc25900fcd56bb9c4f`.
Se `DIAGNOSTIK.md` för installation och uppföljning.

Den ursprungliga separata testbinären (inte installerad som sådan) finns som
`/home/bjwl/comfortzone-passive-decode-2026-10-24/firmware-short-decoders.ota.bin`,
SHA-256 `d1fc006e5133ee8d0834f07a01bb4ec970d86a4f61f1322116af596cddc68c36`.
Det inkrementella bygget behåller tidigare build_time_str; använd hashen för
att identifiera denna äldre testbinär.

## Köra analysen igen

```bash
python3 pcap_decode_v170.py capture.pcap --output decoded.json
python3 tests/test_pcap_decode_v170.py
python3 tests/run_host_tests.py --fastcrc /tmp/comfortzone-FastCRC capture.pcap
```

Verktyget gör ingen nätverksanslutning. Det kontrollerar ramstorlek och båda
adress-CRC samt ram-CRC, håller banker och pumpadresser åtskilda, redovisar
överlappar och avkodar historik endast när delarna ligger inom tio sekunder.

Nästa särskiljande mätning är två lika långa passiva fångster med dokumenterad
minneskortsstatus, samma panelsida och utan samtidigt skrivtest. Jämför antal
läsningar per minut, adresser och svarslängder. Då kan vi avgöra vilka stora
block som faktiskt beror på kortet. Ett foto av pumpens händelse-/larmlista
kan samtidigt ge namn åt historikens numeriska koder.

## Implementationsuppdatering 2026-10-25

Firmware använder nu `comfortzone_decoder_v170.cpp` för hela bank-/adressområden,
inte endast namngivna paketstarter. En kortare ram kan fortfarande uppdatera de
fält som finns fullständigt i ramen. Två avklippta halvor kombineras aldrig.
`00:0373` fungerar därför även när samma inställningsbytes kommer från ett annat
överlappande block än den tidigare 193-byte-ramen.

TE10, pumpklocka, råa larmmasker och fler inställningar kan nu publiceras i HA via
`comfortzone-protocol170.yaml`. Den ursprungliga texten ovan beskriver den passiva
undersökningen den 24 oktober; dessa firmwareändringar är ett senare steg.
Ärvda parameternamn och menyprioritering finns i [CODE-REVIEW.md](CODE-REVIEW.md).

Värmeregistret `00:02a6` återlästes den 25 oktober som 29,1 °C efter tidigare
32,0 °C. Användaren bekräftade därefter att sänkningen gjordes avsiktligt från HA.
Detta är alltså en lyckad återläsning av HA-ändringen, inte belägg för en
spontan ändring eller återställning i pumpen.

## Drift- och frekvenskandidater, 2026-10-25 kväll

Ny passiv fångst 18:51–18:54 lokal tid från ersättningskortet, med oförändrad
firmware byggd 15:36:20 och bibliotek `42fc53447755`:
`/home/bjwl/comfortzone-frequency-mode-20261025-185102/`.
564 fullständiga CRC-giltiga ramar mottogs under tre minuter. UDP-fångsten kan
ändå ha luckor. Ingen pumpinställning eller firmware ändrades.

Användaren rapporterade stabil kompressorfrekvens **28,3 Hz** under fångsten;
exakt avläsningstid och driftläge var inte kända. Råvärdet 283 finns bland annat
18:52:35 och 18:52:49. Flera närliggande fält följs åt under stabil drift, så
denna kontroll skiljer inte faktiskt varvtal från begärt varvtal.

Tabellen visar råa heltal i bank 01. Frekvenshypoteserna använder skalan /10.
Intervallen är från respektive fångst; kolumnerna ska inte tolkas som samtidiga
värden från ett gemensamt ögonblick.

| Fångst | Statusbyte 0018 | 02d5 | 02d7 | 02d9 | 02e9 |
| --- | --- | --- | --- | --- | --- |
| `comfortzone-debug-2026-10-24-target.pcap` | 0x2A | 346–349 | 0 | 346–349 | 309 |
| `comfortzone-passive-decode-2026-10-24/capture.pcap` | 0x2C | 0 | 300 | 300 | 300 |
| `comfortzone-review-live-2026-10-25/capture.pcap` | 0x08 | 0 | 0 | 0 | 0 |
| Ny kvällsfångst | 0x2A | 282–288 | 0 | 282–288 | 282–288 |

Det befintliga frekvensfältet `01:02d5` är alltså **inte alltid noll**. En hypotes
är att det hör till värmedrift, medan `01:02d7` hör till varmvatten och `01:02d9`
är en gemensam frekvens efter ytterligare villkor. `01:02e9` är en kandidat till
faktisk frekvens, eftersom det avviker från 02d5/02d9 i målfångsten men följer
dem i den stabila kvällsfångsten. Dessa benämningar är ännu inte verifierade.

Ett viktigt motexempel finns i `comfortzone-debug-2.pcap`: i 13 av 19 avduplicerade
svar är `02d7 = 300` medan `02d9 = 0`. Den gemensamma frekvensen kan därför
**inte generellt ersättas med max(02d5, 02d7)**. Råfångster behövs också vid
start, stopp och avfrostning, inte bara under stabil kompressordrift.

Statusbytet `01:0018` ligger på samma byteadress som `unknown3[9]` i den äldre
1.80-strukturen. Där tolkas bitarna 1–2 som driftval och 4–5 som kompressorstatus.
Den tolkningen skulle ge värme/körning för 0x2A, varmvatten/körning för 0x2C
och vila/stopp för 0x08. Detta passar observerade effekt- och temperaturförlopp,
men är en **hypotes för 170**, inte skäl att återanvända hela 1.80-avkodaren.

`01:02cb` varierar också i ett numeriskt rimligt frekvensintervall, men följer
temperaturnivåer och har den ärvda benämningen kondenseringstemperatur. Att ett
tal ser ut som Hz räcker alltså inte för att flytta frekvensavkodningen dit.

Nästa kontroll: panelens driftläge och frekvens under en naturlig övergång
mellan husvärme och varmvatten, med tidsmatchad fångst av 0018 och området
02d5–02eb. Dokumentera även effekt och faktisk/förväntad frekvens vid övergången.
Enligt [EX50-manualen, sida 5](https://www.vvsbutiken.nu/dokument/cz06025_manual__ex35_ex50_ex65_b.pdf#page=5)
visas driftläge, husvärme och varmvatten under Driftinformation.

Analysen kan upprepas med `analyze_fields.py` i fångstkatalogen; `comparison.json`
innehåller fångsthashar, separata enheter, råramar, tidsstämplar, intervall och
kontroller inom samma ram. Snabba identiska efterföljande lässvar (<100 ms)
räknas separat. Ett litet urval av 14 CRC-kontrollerade råramar med ursprung
finns i [tests/v170_operating_candidates.json](tests/v170_operating_candidates.json).
Ingen ny registerbetydelse har aktiverats i firmware på grundval av dessa kandidater.

### Panelbekräftelse: husvärme

Användaren bekräftade därefter **Husvärme**, först 28,5 Hz / 2268 W / 0 W tillsats,
sedan 28,7 Hz / 2282 W och 28,6 Hz / 2275 W. En ny passiv minut fångades i
`/home/bjwl/comfortzone-panel-heating-20261025-185925/` med 180 UDP-payloads.
Exakta paneltidsstämplar saknas, men båda senare värdeparen finns i fångsten:

| Lokal fångsttid | 02d5 / 10 | 0313 | 0317 | Närmast föregående 0018 |
| --- | --- | --- | --- | --- |
| 18:59:28,865 | 28,7 Hz | 2282 W | 0 W | 0x2A, 0,329 s tidigare |
| 19:00:11,112 | 28,6 Hz | 2275 W | 0 W | 0x2A, 0,330 s tidigare |

Detta ger panelstöd för **0018 = 0x2A vid pågående husvärme** och för att de
befintliga frekvens-/effektfälten matchar panelen i detta driftfall. Det första
värdeparet 28,5 / 2268 har inte matchats i denna fångst som startade efter rapporten.
Eftersom 02d5, 02d9 och 02e9 är lika här skiljer mätningen inte faktisk frekvens
från begärd frekvens. Vid 0 W tillsats är även 0313 och 0319 lika, så deras
respektive betydelse måste kontrolleras vid tillsatsdrift.

Råramar och panelobservationer finns i
[tests/v170_panel_heating_fixtures.json](tests/v170_panel_heating_fixtures.json)
och ingår i offline-regressionstesterna. Nästa kontroll är samma panelavläsning
under varmvattenproduktion och vid driftväxling. Ingen generell statusbitstolkning
eller ny firmware har aktiverats utifrån bara husvärmefallet.

### Kontrollerad extra-varmvattensekvens och frekvensfix

Fångst `/home/bjwl/comfortzone-panel-extra-hw-20261025-190250/`, sex minuter,
1675 mottagna CRC-giltiga UDP-payloads: 839 R, 834 r, en W och en w.
Råfilens SHA256: `f15d1da23147fd491f8c59bd084c1dc4bde3f3e74b22f622bb63c81e497cdf66`.
Alla mottagna ramar klarar CRC; att antalen frågor/svar skiljer sig visar att
detta inte är en garanterat komplett bussfångst.

Användaren slog på Extra varmvatten, bekräftade varmvattenläge och **30 Hz /
2376 W**, slog av funktionen och såg sedan nedvarvning, blinkande snöflinga
med droppar och nollvärden. Symbolen är förenlig med avfrostning, men dess
betydelse fastställdes inte genom manualens sökbara text. Detta är inte belägg
för att avstängningen av extrafunktionen orsakade avfrostningen.

| Lokal tid | Händelse / observation | 0017 | 0018 | 001b |
| --- | --- | --- | --- | --- |
| 19:03:03 | Husvärme före testet | 28 | 2A | 10 |
| 19:03:13,056 | Panelens W: `81:0017`, mask `01 00` | — | — | — |
| 19:03:14 | Extra varmvatten aktivt, panelen bekräftar varmvatten | 2B | 2E | 10 |
| 19:04:09,742 | w till panelen: `41:0017`, returbyte `2E` | — | — | — |
| 19:04:29 | Extra av, produktion fortsätter | 28 | 2E | 10 |
| 19:05:04 | Övergång | 28 | AE | 10 |
| 19:05:11 | Nedvarvning | 28 | BE | 10 |
| 19:05:18 och framåt | Noll frekvens/effekt, snöflingesymbol rapporterad | 28 | 1E | 16 |

Själva W för avstängningen och w för aktiveringen saknas i UDP-fångsten;
de två fångade skrivramarna ska därför inte redovisas som ett komplett par.
Ändringen `2B -> 28` i 0017 stödjer att extrafunktionen stängdes av. Status
0018 och pågående varmvattenproduktion kvarstod därefter. Lägesbitarna kan
beskriva samtidiga begäranden snarare än uteslutande aktuell värmeleverans.
`0x2E` får alltså inte utan vidare klassas som både faktisk husvärme och varmvatten.

| Råram | Äldre fält 02d5 | Kandidat begärd 02d9 | Faktisk 02e9 | Effekt 0313 |
| --- | --- | --- | --- | --- |
| Husvärme | 29,2 Hz | 29,2 Hz | 29,2 Hz | 2319 W |
| Uppvarvning efter Extra på | 29,3 Hz | 30,0 Hz | 29,7 Hz | 2355 W |
| Panelbekräftat varmvatten | 29,3 Hz | 30,0 Hz | 30,0 Hz | 2376 W |
| Panelbekräftade nollvärden | 29,3 Hz | 0 Hz | 0 Hz | 0 W |

**Frekvensavkodningen ändras till 01:02e9, LE16 / 10**, i både den generella
170-avkodaren och den äldre Status 06-strukturen samt offlineverktyget.
En statisk offsetkontroll skyddar strukturens fältplacering. Råramarna finns i
[tests/v170_frequency_fixtures.json](tests/v170_frequency_fixtures.json).
Hosttesterna kontrollerar hela sekvensen, den äldre avkodningsvägen och
avklippta frekvensfält. Driftläge, CoP-fördelning och avfrostningsbitar aktiveras
inte genom denna ändring; de behöver separat validering av begäran kontra drift.

Validering: nio Python-tester, hosttester under ASan/UBSan inklusive återspelning
av samtliga 1675 fångade payloads, samt gränstester för 160/180/221 (200
registeradresser × 234 längder per version). ESPHome 2026.10.0 / ESP-IDF 5.5.6
byggde TX26-konfigurationen 2026-10-25 19:10:17 utan C++-varningar, med
bibliotekssnapshot `9d607b7161fbe2282a4a89607ff4f9772d9ef2fc`.
Ingen OTA utfördes under denna kontroll; installation via HA kan hämta fixen
från samma arbetsgren.


## OTA-verifiering av faktisk frekvens, 2026-10-25 kväll

Frekvensfixen installerades på ersättningskortet 192.168.3.179, MAC
08:B6:1F:38:5A:C0. Firmware är byggd 19:10:17 +0100 med bibliotek
`9d607b7161fb`, ESPHome 2026.10.0 och ESP-IDF 5.5.6. OTA lyckades.
Efterkontrollen gav 192 sekunders uptime och resetorsaken OTA-omstart.
RS485-räknaren ökade utan CRC-fel. Värmebörvärde 29,1 °C, varmvattenbörvärde
53,1 °C, kurva 5 och fläktläge Low var kvar; inga pumpinställningar skrevs.

En separat 40-sekunders passiv fångst gav 106 CRC-giltiga ramar. Tre
fullständiga råavläsningar av `01:02e9` gav 300, alltså 30,0 Hz. ESPHome
publicerade samma 30,0 Hz (fyra tillståndshändelser inklusive initialt tillstånd).
Det är en kontroll av rådata mot publicering, inte en ny oberoende panelavläsning.
Kontrollen visar fungerande drift efter OTA, inte ett långtidstest. Driftläge och
fördelad CoP återstår att verifiera; de senare är fortfarande okända.

Lokala granskningsunderlag:
- `/home/bjwl/comfortzone-frequency-release-20261025-1915/`: firmware, SHA256,
  verifieringsskript, `verification.json` och logg.
- `/home/bjwl/comfortzone-frequency-postota-20261025-1915/`: `capture.pcap`,
  `events.json` och logg. UDP-fångsten garanterar inte komplett busstrafik.


## Gemensam registertabell, 2026-10-25 kväll

Bibliotek `3a7bf47ccce4` flyttar 34 befintliga skalära läsfält till
`registers_v170.json`. Den genererade C++-tabellen och offlineverktyget använder
samma adresser, datatyper, skalor och gränser. Fältens tidigare säkerhetsgrad
bevaras; detta är en migrering, inte 34 nya verifierade betydelser. Skrivningar,
klocka, härledda larmflaggor och experimentella format är separata.

Verifiering före installation:
- Differentiell C++-jämförelse mot föregående avkodare `9d607b7161fb`: samma
  värden och giltighetsflaggor i 47 305 fall, inklusive de 1 675 fångade ramarna
  från paneltestet och syntetiska läsningar kring fältgränser. ASan/UBSan användes.
- Offlineavkodningen gav samma resultat på 970 lässvar i tre fångster.
  För syntetiska felvärden följer den nu även firmwaregränserna; extra
  varmvattenbörvärde tolkas konsekvent som signed 16-bit.
- 13 Python-testfall samt protokoll-170-test med återspelning passerade.
  Version 160, 180 och 221 passerade vardera 200 adresser × 234 svarslängder
  under ASan/UBSan. Detta verifierar inte deras fysiska registerbetydelser.
- ESPHome 2026.10.0 / ESP-IDF 5.5.6 byggde utan kompilatorvarningar.
  Flash 816 639 byte; statiskt RAM 49 300 byte, oförändrat från föregående bygge.

Firmware byggd 19:28:00 +0100 installerades via OTA på 192.168.3.179.
Kortet rapporterade bibliotek `3a7bf47ccce4`, ökande ramräknare utan CRC-fel
och lyckad uppstart. Lokalt verifieringsunderlag och firmware sparas i
`/home/bjwl/comfortzone-schema-release-20261025-1930/`.

## Driftläge och fördelad effekt, 2026-10-25 kväll

Statusblocket `01:0017..001b` kopplas nu till en komplett effektavläsning.
`28 2A 00 00 10` betyder husvärme i paneltestet; `2B/28 2E 00 00 10`
betyder varmvatten även efter att extra varmvatten stängts av. Den äldre
1.80-kodens namn för kombinerat läge var missvisande: den aktiverar bara
varmvattenflaggan. Ingen 50/50-fördelning används.

Profilen `28 2C 00 00 10` stöds av äldre fångst och 1.80-koden men saknar
oberoende panelbekräftelse för just dessa bytes. Den tas med som varmvatten
med den begränsningen dokumenterad. `28 08 00 00 10` blir idle endast när
hela effektavläsningen är noll. `AE`, `BE` och `1E` förblir okända driftlägen.
Noll faktisk frekvens och noll i samtliga effektfält ger stopped och noll
fördelad effekt; det identifierar inte avfrostning.

Status ska följas av en komplett effektavläsning inom två sekunder. Båda
måste vara högst 15 sekunder gamla. Ändrad status ogiltigförklarar tidigare
parning. Detta kontrolleras varje sekund även när ingen trafik kommer in.
Binära produktionsflaggor blir ogiltiga vid okänd produktion, inte falskt av.
När tillskott är aktivt avstår vi fortfarande från effektfördelning och CoP.
CoP beräknas från pumpens egna effektvärden och är inte en separat mätning.

De fördelade dygnsenergierna använder interna, sekundvisa integrationsvärden.
Okända intervall och schemaläggningsluckor över två sekunder utelämnas;
första giltiga provet efter en lucka fyller inte igen luckan bakåt. Offentliga
effektsensorer behåller NaN när underlag saknas. Dygnssummorna är därför
summerad observerad energi, inte en uppskattning av saknade intervall.
Detta hindrar ESPHomes `total_daily_energy` från att räkna nästa giltiga effekt
över ett helt NaN-gap. Vanliga totalenergisensorn ändras inte i denna etapp.

Reproducerbar råanalys, utan tilldelning av driftlägen:

```sh
python3 status_timeline_v170.py /path/to/capture.pcap > status-timeline.csv
```

CSV visar råstatus, ålder, parning, faktisk frekvens, alla effektfält och båda
ursprungsramarna. Protokoll, avsändare, bank, CRC och hela fält kontrolleras.
Den nya passiva fångsten
`/home/bjwl/comfortzone-status-analysis-20261025-193804/` innehåller 765 ramar
och 23 kompletta effektavläsningar, samtliga med senast sedd profil 282a000010.
16 har status inom två sekunder. Det visar också varför UDP-fångsten inte får
antas innehålla varje bussram. Inga inställningar ändrades under fångsten.

Verifierat i denna etapp:

- 16 Python-tester passerar. Hosttester med ASan/UBSan passerar inklusive
  2 440 återspelade ramar, fångade driftprofiler och skydd mot energiintegration
  över okända intervall. Versionerna 160, 180 och 221 passerar också vardera
  200 registeradresser × 234 svarslängder.
- Full konfiguration och climate-only-konfiguration bygger med ESPHome
  2026.10.0 / ESP-IDF 5.5.6 utan kompilatorvarningar. Full firmware använder
  818 155 byte flash och 49 420 byte statiskt RAM.
- OTA till 192.168.3.179 lyckades. Firmware byggd 19:52:25 +0100 rapporterar
  bibliotek `7d4363305be0`. Efterkontrollen såg godkänd uppstart, uptime över
  90 sekunder och ökande ramräknare med 0 CRC-fel. Pumpbörvärdena 29,1/53,1 °C,
  kurva 5 och Low var oförändrade.
- Första 85-sekunderskontrollen gav 50 samstämmiga prov i husvärmeläge:
  cirka 752–756 W till värme, 0 W till varmvatten och värme-CoP cirka 3,0.
  Övriga 35 prov var okända. En separat 60-sekunders råfångst visar bara fyra
  kompletta effektavläsningar, varav tre hade status inom två sekunder;
  mellan två effektavläsningar var luckan drygt 32 sekunder. UDP-fångsten
  ensam bevisar inte om ramar saknas på bussen, i mottagningen eller i UDP.
  Okänt driftläge under dessa luckor är därför kvar som en uttrycklig begränsning.
- Fördelad värmeenergi ökade till cirka 10,28 Wh i första kontrollen medan
  varmvattenenergin förblev 0. Uppföljningen kontrollerar även API:s
  `missing_state` för binära produktionsflaggor.

Firmware och kontrollresultat arkiveras lokalt i
`/home/bjwl/comfortzone-operating-release-20261025-195412/` och efterföljande
`comfortzone-operating-release-*`. Den första kontrollens binära booleanvärden
ignorerar API-fältet missing_state; använd den efterföljande kontrollen för
okända binära tillstånd. Råfångst och CSV ligger i
`/home/bjwl/comfortzone-operating-postota-20261025-1956/`.
Detta är en kort funktionskontroll, inte ett långtidstest av stabilitet.

Slutkontrollen i `/home/bjwl/comfortzone-operating-release-20261025-195646` passerade även med korrekt
hantering av API:s missing_state: 63 samstämmiga husvärmeprov av 85,
och båda produktionsflaggorna ogiltiga vid okänt läge. Noll CRC-fel under
kontrollen. Senaste uptime var 253 sekunder. Även bygg-, OTA- och hosttestloggar
finns i detta arkiv.

## HA-knappar och klocksynkning

`comfortzone-protocol170.yaml` exponerar nu Start/Stop fireplace mode samt
Synchronize pump time. Befintlig knappkonfiguration med enbart `enable` betyder
fortfarande extra varmvatten. `action: fireplace` väljer eldstadsläge och
`action: sync_clock` kräver `time_id` utan `enable`. Temperaturer, fläktläge,
värmekurva och extra varmvatten hade redan sina reglage.

Timme och minut kan skrivas som en byte till 01:0004 respektive 01:0005.
Läsadresserna är belagda i 170-fångsterna och motsvarar äldre versioners
skrivmappning. Biblioteket använder den asynkrona kön och kräver ACK med samma
värde. ACK ändrar inte klockcachen. En separat räknare/tidsstämpel avancerar
bara vid ett nytt, kalendergiltigt komplett klocksvar.

Synkningen kräver giltig lokal ESPHome-tid, pumpklocka högst 30 sekunder gammal
och samma datum. Vid behov skrivs timmen först; minuten hämtas på nytt inför
nästa skrivning. Minutskrivning väntar om referenssekunden är 40–59 för att
undvika minutskifte under köväntan. Varje steg väntar på ACK och därefter ny
oberoende återläsning. Fel avbryter hela följden; inga automatiska omsändningar.
Läst tid ska avvika mindre än 60 sekunder från referensen för att synkningen
ska rapporteras klar. Hela operationen är begränsad till 90 sekunder och
återläsningsväntan till 20 sekunder per skrivning. Timskifte under förloppet
kan ge ett uttryckligt fel som kräver ett nytt knapptryck.

Inga sekund-, datum- eller sommartidsskrivningar läggs till, och ingen
återkommande automatisk synkning aktiveras. Övriga gamla setters för displayljus
och sensorjustering saknar fortfarande 170-mappning och har inte fått
vilseledande reglage i HA. Eldstadsknapparna saknar verifierad aktiv-status;
de ger därför inte en optimistisk on/off-switch.

Hosttester täcker skrivbytes, gränser, ACK utan förfalskad återläsning, ogiltiga
klocksvar, osynkad tidskälla, fel datum, gamla svar, ACK-fel, minutskifte,
tidsgränser och millis-varvning. 20 Python-tester täcker även gamla och nya
knappkonfigurationer. Full firmware och climate-only bygger med ESPHome
2026.10.0 utan kompilatorvarningar. Återspelning av 1 675 ramar och
ASan/UBSan-kontroller för protokoll 160/180/221 passerar.

### Installationskontroll 2026-10-25

OTA av bygget 20:13:51 +0100 med bibliotek `ce81201b852d` lyckades på
192.168.3.179 / 08:B6:1F:38:5A:C0. API listar samtliga fem knappar:
start/stopp extra varmvatten, start/stopp eldstadsläge och klocksynkning.
Godkänd uppstart och ökande ramräknare med noll CRC-fel observerades.
Eldstadsläget aktiverades inte under kontrollen.

Klocksynkningen är ännu **inte verifierad mot pumpen**. Tre explicita försök
avbröts efter 15 sekunder med `No safe bus gap; nothing sent`, även utan
UDP-fångst. Inga klockkommandon skickades och pumpen ligger fortfarande cirka
247 sekunder före referenstiden. Skrivmappningen är därmed fortsatt en kandidat
baserad på läsadresser och äldre protokoll, inte livebekräftad för 170.

En separat passiv UART-fångst på 25 sekunder innehöll 26 482 mottagna bytes,
varav 19 919 nollbytes, och inga rapporterade tappade traceposter. Många
nollbytes mellan kompletta ramar samt utebliven fysisk tomgång blockerar
skrivvillkoren. Detta fastställer inte om orsaken är adapter, signalnivåer,
störningar eller annan aktivitet på bussen; skrivvillkoren har inte lättats.

Fångster ligger i `/home/bjwl/comfortzone-controls-release-20261025-201649/`,
`...-202014/` och `...-202106/`. Slutarkivet
`/home/bjwl/comfortzone-controls-release-20261025-202145/` innehåller firmware,
hash, bygg-/test-/OTA-loggar och `verification.json` med explicit misslyckad
klockverifiering. Nästa hårdvarusteg är att undersöka RX-signalen under de
synbara busspauserna och därefter verifiera ett minutkommando med ACK och ny
oberoende klockavläsning.

### Nollbytes och vilosignal

Efteranalys av råfångsten `...-202106/raw-trace.pcap` visar flera
halvsekundersfönster med exempelvis 477 bytes, varav 470 nollor och sju `0x40`.
Alla 198 GPIO-prov i det fönstret var låga; flera följande fönster visar samma
mönster. Resultatet finns i `zero-windows.json` i fångstkatalogen. Detta är
mjukvarutidsstämplar och gles GPIO-sampling, inte en elektrisk vågformsfångst.
Tracebufferten rapporterade inga förluster, men UDP-sekvensnumren visar 76
saknade datagram. Råströmmen får därför inte behandlas som komplett eller
sammanfogas över sekvensluckorna vid ramavkodning.

Observationen är förenlig med en låg eller instabil mottagarsignal under
viloperioder. Den bevisar varken avsiktliga heartbeat-bytes från pumpen eller
att bussen är elektriskt ledig. Analog Devices beskriver att MAX485 endast
garanterar hög mottagarutgång vid öppna ingångar; en terminerad buss utan
aktiv sändare behöver korrekt bias för ett definierat viloläge:
[MAX485 och biasmotstånd](https://support.analog.com/en-US/knowledgebase/article/000100964).
Vår skrivkö kan alltså blockeras av mottagarbeteende även när inga riktiga
meddelanden sänds. Nästa test behöver skilja detta från aktiv trafik; enbart
förekomsten av nollbytes ska inte tolkas som bevis för upptagen buss.

### Valbart antagande om nollbytes som vila

Efter användarens uttryckliga godkännande införs `comfortzone.zero_byte_idle`.
Standardvärdet är `false`; testbygget `comfortzone-tx26-test.yaml` aktiverar det.
Ett CRC-giltigt svar från pumpens adress öppnar ett tidsfönster 40–999 ms
efter svaret. Efter minst 40 ms utan bytes som inte är noll får parserns nollsvans
tömmas och kommandot skickas när UART-bufferten är tom. Enstaka `0x40`,
som observerats bland vilonollorna, startar om dessa 40 ms. Alla andra
bytes som inte är noll återkallar undantaget fram till nästa giltiga
pumpsvar, även om parsern senare förskjuter bort den byten. Begäranden, felaktiga CRC och svar
från andra adresser ger inte sändningstillstånd. ACK-kontroll, 15 sekunders
kögräns och förbudet mot automatisk omsändning är oförändrade.

Detta är ett uttryckligt antagande för installationen och inte ett bevis
för elektrisk tystnad. Tester täcker kontinuerliga nollor med alternativet
av/på, 40 ms-gränsen, enstaka 0x40, partiella begäranden, olästa UART-bytes,
fel avsändare/CRC, för gammalt svar samt tidsräknarens varvning.

Det första provet med enbart nollor nådde inte fram. Med omstartad väntetid
för `0x40` lyckades ett timkommando: klockan ändrades från 21 till 20 och
kvittensen var `45726963ae23656fde021777010203040b0801040014d5`.
Efterföljande, oberoende klocksvar visade timme 20. Fångsten finns i
`/home/bjwl/comfortzone-zero-idle-release-20261025-205634/` och relevanta
ramar i `tests/v170_clock_write_fixtures.json`.

Synkningen avbröts då före minutsteget på grund av ett separat tidsbasfel.
ESPHome 2026.10 använder FreeRTOS tickräknare i `esphome::millis()` vid
1 kHz, medan bibliotekets `::millis()` använder `esp_timer_get_time()/1000`.
Olika startpunkter kunde få en ny avläsning att se äldre än 30 sekunder ut
vid unsigned subtraktion. Biblioteket beräknar nu självt avläsningens ålder
med `clock_read_age()`. Även driftläges-/effektprov kontrolleras med
bibliotekets egen tidsbas genom `operating_170()` utan tidsargument.
Synksekvensens egna tidsgränser fortsätter använda ESPHomes räknare konsekvent.

Slutkontrollen med bygget 21:00:38 +0100 och bibliotek `0cbd23331122`
lyckades: både timme 21 och minut 3 kvitterades med motsvarande värde,
och en ny fullständig klockavläsning bekräftade tiden. Uppmätt avvikelse
efter synkningen var cirka +4,6 sekunder. Det tidigare avbrottet mellan
tim- och minutsteget hade lämnat klockan nästan en timme fel; detta rättades
av den fullständiga synkningen. Övriga kontrollerade börvärden var oförändrade.
Noll CRC-fel observerades under kontrollen och efterföljande 30 sekunder.

Slutarkiv med firmware/hash, kontrollskript, loggar, PCAP och
`verification.json`: `/home/bjwl/comfortzone-zero-idle-release-20261025-210230/`.
Infångade tim-/minutkvittensramar och återläsning finns även som testfixturer.
För att behålla samma nollbytespolicy vid nästa HA-bygge behöver enhetens
YAML innehålla `comfortzone: {zero_byte_idle: true}` och den uppdaterade komponenten.

## Uppföljning 2026-10-26: synk, energi och fortsatt kartläggning

Första anslutningen 20:44 fann samma firmware som kvällen före, men cirka
602 sekunders drifttid och `Reboot request from api`. Skrivresultatet var tomt.
Nattens 04:10-körning kan därför inte bekräftas från enheten efter omstarten.
API-standardens 15 minuter utan klient är en möjlig förklaring till omstarten,
inte en observerad orsak från själva händelsen. Det automatiska klockpaketet
stänger nu av just API-omstartstimern (`api.reboot_timeout: 0s`).

Passiv fångst `/home/bjwl/comfortzone-check-20261026-204442/capture.pcap`:
985 CRC-giltiga ramar, 489 läsfrågor och 496 lässvar, 36 olika startområden och
22 överlappsjämförelser mellan områden. Inga CRC-fel syntes i enhetens räknare.
Detta är en stickprovskontroll på tre minuter, inte bevis på obruten nattdrift
eller en förlustfri UDP-fångst. Klockans mottagna tider låg 4,5–5,5 sekunder före.
Kompletta status-/effektpar visade profilen `20 08 00 00 10`, 0 Hz och samtliga
fem effekt-/frekvensfält noll. Aktiviteten kan därmed klassas som stoppad; exakt
mode lämnas okänt utan panelkontroll. Paret finns i statusfixtures.

Bibliotek `9728d01975b9` skiljer nu transportstatistik (R/W/r/w och CRC-fel)
från avkodningsresultat. `unhandled frames` ersätter det missvisande namnet
`unknown registers`. `decoded read replies` betyder minst ett igenkänt fält,
inte att alla byte i svaret är förstådda. Trafik från andra källor/profiler kan
också räknas som obehandlade lässvar. Okända kommandobokstäver stöds ännu inte
av ramparsern.

Samma ändring låter den totala uppmätta ingångseffekten löpa ut efter 15 s utan
komplett nytt effektsvar. Total dygnsenergi använder nu samma observationsfilter
som värme/VV: inga saknade intervall fylls med nästa värde. Det är observerad
energi, inte en rekonstruktion av förbrukning under avbrott. Upp till 15 s används
senaste giltiga provet innan det blir okänt. Äldre ackumulerad statistik rättas
inte retroaktivt. Tillskottsfall och avfrostning har fortfarande inte fått någon
ny gissad CoP-fördelning.

`register_coverage_v170.py` inventerar unika byteadresser per källa och bank,
förändringar och områden utanför den skalära registertabellen. Klocka, status,
flyttalskandidater och historik ligger också utanför tabellen, så detta är inte
en procentandel av hur mycket av protokollet som är okänt. Treminutersfångsten
visar 3 365 adresser, varav 74 finns i den skalära tabellen. Verktyget sparar råa
sista observationer utan att påstå att olika paket är en samtidig ögonblicksbild.

En konkret versionsjämförelse gäller `00:000e`: aktuell 170-trafik har LE16
`0x4152`, samma kod och adress som det äldre 180-exemplet märkt normal
varmvattenprioritet. Ett 180-exempel märkt hög har `0x4153`; äldre avkodare anger
även `0x4151` för låg. Detta stödjer en **kandidat** till samma fält i båda
versionerna, men paneljämförelse och ändringsfångst för 170 återstår. Råbeläggen
finns i `tests/v170_priority_candidates.json`; endast offlineverktyget visar
kandidaten. Ingen ny skrivbar adress har aktiverats utifrån antagandet.

Firmware byggd 20:49:08 installerades och manuell klocksynk testades. Minut 54
kvitterades och bekräftades av ett senare klocksvar. Den nya entiteten
`Last successful pump time sync` fick `2026-10-26 20:54:17 +0100`; referensklockan
låg därefter cirka tre sekunder efter pumpen. Resultatet sparas vid verifierad
framgång, även när knappen används manuellt, och säger alltså inte i sig att en
schemalagd körning har skett. Ingen ny synk registreras vid fel. Inställningen
sparas via ESPHomes preferences, med dess normala fördröjning för flashskrivning.
Fångst och verifiering finns i
`/home/bjwl/comfortzone-followup-release-20261026-205308/`.

HA-prisstyrning är förberedd som blueprint med obligatoriska komfortval, men
inte installerad eller aktiverad. Se `HA-PRISSTYRNING.md` för återställning,
ACK-baserad återkoppling och begränsningar. Praktiskt paneltest av eldstadsläge,
varmvattenprioritet och längre naturliga driftövergångar återstår.

Slutbygget 20:56:23 med API-omstartstimern avstängd installerades via OTA.
Efter denna omstart återkom `Last successful pump time sync` med exakt samma
sparade tidpunkt, `2026-10-26 20:54:17 +0100`, utan en ny knapptryckning.
Det verifierar återställningen över omstart. Kortet passerade startkontrollen,
fortsatte ta emot pumpdata och hade 0 CRC-fel under efterkontrollen. Ett helt
dygn utan HA-klient och nästa nattliga schemakörning har inte observerats här.

## 2026-11-14: upstream 250 candidates checked against existing captures

`upstream_candidates_v170.py` checks complete CRC-valid bank-0 reply windows
without joining bytes from separate frames or devices. Its CRC cache is bounded
at 8192 frames. Compact results and original example frames are preserved in
`tests/v170_upstream_candidate_evidence.json`; no new full capture was created.

Across the 2,532,329-packet week capture:

- `00:000e` was always LE16 `0x4152` in 67,908 observations. Upstream 250
  interprets the low two bits as hot-water priority; the older 180 examples
  label this value normal. Still no controlled 170 panel validation. The word
  does not distinguish the observed 70 C cycle from ordinary operation.
- `00:03ec..03ef` stayed `bc02 b400` (70 C, 180 min) in 68,028 observations.
  These are persistent configured values, not an indication that boost is on.
- `00:03f0..03fa` stayed `32 00 0a 0a 26 02 33 00 58 02 01` in all 68,028
  observations. The last byte is the already decoded fan mode at `03fa`.

March captures 1/2/3 also show only `0x4152` and 70 C / 180 min. Their trailing
block differs only at the known fan byte (1/2/3); the first ten bytes are the
same as in the week capture. This supplies no dynamic legionella indicator.

Applying 250's post-extra-time layout at 170 address `03f0` would produce a
5 C legionella setpoint, 10/10 C thresholds and an overheat value of 1305.8 C.
Those implausible values reject that direct layout translation. They do not
rule out shifted fields elsewhere or differently encoded settings. No new HA
control or live decoder field is introduced from these candidates.

Next useful evidence: a controlled 170 panel change of hot-water priority and
inspection of the legionella menu. Continue passive research on other status
addresses; repeating this unchanged settings window cannot identify an active
legionella bit.

## Panel controls verified 2026-11-14

Source: comfortzone-panel-20261114-152136/data/capture.pcap. Panel observations,
readbacks and commands are preserved in tests/v170_panel_controls.json.

- HW priority: bank 00 word 000e low bits 0..1: 1 Low, 2 Normal, 3 High.
  User confirmed normal/low/high/normal/low/normal. The panel clears with a
  FFF8 masked write to 40:000e then sets 1/2/3 at 80:000e. The asynchronous
  implementation reproduces both steps, waits for each ACK and never writes
  the complete shared word. Failure after step one is a partial change; no
  automatic retry or optimistic status publication. An intermediate zero is
  unknown, not Low. A subsequent readback is authoritative.
- Fireplace: bank 01 word 0013 bit 0400. Observed 0044 -> 0c44 -> 0044,
  with set 0400 at 81:0013 and clear fbff at 41:0013. The other changed bit
  (0800) is not assigned a meaning. Compressor power/frequency fell to zero;
  this does not make the flag a generic compressor-stop or defrost indicator.
- Extra hot water: bank 01 word 0017 bit 0001. Observed five-byte status
  280c000010 -> 2b0c000010 -> 280c000010. Set 0001 at 81:0017; clear fffe
  at 41:0017. Both ACK values were 0c in this session; previous successful
  activation had 08. Match CRC/address/register/header, not a fixed status
  byte, and publish enabled/requested state only from readback.
- Freshness for each readback is 15 seconds, independently refreshed by a
  complete two-byte word in a CRC-valid reply. Split/invalid frames cannot
  refresh the state. No guessed mode is assigned to the changed upper bits.
- Panel confirms HW extra setting 70 C and HW extra time 180 min. No separate
  legionella scheduling menu found. The same boost prefix in the week capture
  does not distinguish automatic legionella operation from manual boost.
- CW heater allowed displays 1.1 C without parentheses. Semantics and address
  remain unverified; it is not exposed as a new control.

ESPHome adds Hot water priority (Low/Normal/High) and Fireplace mode active.
Existing Extra hot water setting and Hot water priority setting now receive
170 readbacks. Binary statuses expire to unknown; the priority text expires
likewise. The select displays its last confirmed option when data expires
(ESPHome select has no equivalent missing-state publication here); it is never
updated optimistically by sending a command. The text sensor indicates freshness.
These firmware changes are host-tested; new priority writes still need a live
ESP32 test. Panel observations verify the wire commands, not our new firmware.


## 2026-11-14: intermittent unknown values

The panel capture `comfortzone-panel-20261114-152136/data/capture.pcap`
contains complete CRC-valid status/power replies normally about 7 s apart.
Status gaps: median 7.02 s, p95 18.33 s, maximum 29.24 s (10 gaps >15 s).
Power gaps: median 7.01 s, p95 17.91 s, maximum 29.22 s (9 gaps >15 s).
Priority maximum gap: 28.12 s (4 gaps >15 s). Capture gaps alone cannot
separate polling pauses from missed forwarding/network packets.

The previous 15 s expiry could therefore create short unknown pulses.
All protocol-170 derived status/power and panel flag freshness now share a
45 s bound. Complete CRC-valid snapshots remain required; the 2 s status/power
pairing window and immediate invalidation on changed status are unchanged.
No missing measurement is replaced by zero. At startup or after 45 s of silence,
values remain/become unknown. Energy integration can hold the last measured
power for up to 45 s; it is an estimate over that interval, not a measured
reconstruction of missing traffic. COP remains unknown when the compressor
is stopped, and unsupported register/profile interpretations remain unknown.

Host regressions cover the observed 30 s gap, expiry at the boundary, changed
status, invalid/partial frames, and timestamp rollover. Firmware installation
and a longer post-install observation are still required for live confirmation.

## 2026-12-12 · Larmlogg och fler driftvärden i EX50

Den här analysen uppdaterar de preliminära tolkningarna av bank 03,
avfrostning, veckostart och CW heater allowed ovan. Underlaget är sju
separata inspelningar från oktober till december. En kort oktoberfil
överlappade en längre och togs bort. En ny kvart med 3 780 CRC-giltiga
ramar användes separat för kontroll. Alla siffror avser samma installation.
En observation är ett svar eller ett par av svar. Räkna tid genom att
integrera tidsstämplar och hantera luckor separat.

### Larmlogg och aktuellt driftstopp

Bank 03 från `0d15` innehåller en ring med 30 poster. Första byten pekar
på **nästa skrivplats**, med index 0–29. Följande 420 byte innehåller
30 poster om 14 byte. Sista byten är ännu okänd. Ordningen följer indexet
även om klockan har ställts tillbaka. För en post anger de första sex
bytena dag, månad, år från 2000, timme, minut och sekund enligt pumpens
lokala klocka. Därefter kommer händelse och typ. De sista sex bytena
saknar säker tolkning.

| Händelse och typ i hex | Tolkning | Underlag |
|---|---|---|
| `01 01` | Högt gastryck | Två avlästa larm på panelen och samma typ vid ett tredje stopp |
| `01 02` | Inverter alarm | Ett panelbekräftat tillfälle |
| `01 12` | Troligen dags för filterbyte | Tidpunkter och nedräkning stämmer, behöver jämföras med panelen på 1.70 |
| `01 xx` | Annat utlöst larm | Typkoden bevaras även om namnet saknas |
| `00 00` | Annan händelse, ofta vid omstart | Ingen säker information om kvittering |
| `02 xx`, `03 xx` | Följdhändelser | Exakt betydelse återstår att bekräfta |

Avkodaren tar svar på `0d15`, `0dc7` och `0e79` i den ordningen från
samma pump till samma mottagare inom två sekunder. Den behöver 178, 178
och 66 byte. Ett längre slutsvar på 178 byte läses bara till gränsen.
Poster 12 och 25 delas över två svar. Hela journalen måste valideras,
inklusive datum, och två kompletta avläsningar måste vara lika inom
180 sekunder. En ändrad skrivpekare gör att liveindikeringen inväntar
ny bekräftelse. Kontrollen gav 107 408 kompletta avläsningar i de sju
inspelningarna. Den extra kvarten gav 73 med samma innehåll.

För en redan bekräftad och aktuell logg kan avkodaren även kontrollera
att innehållet är oförändrat när enskilda svar faller bort. Den jämför
första delen, båda övriga delar i valfri ordning och första delen igen
inom 60 sekunder. Alla 422 byte och mottagaren måste stämma. Vid ändring
eller om loggen blivit för gammal krävs åter två kompletta avläsningar.
Det går alltså inte att skapa en ny larmpost från delar av olika läsningar.

I HA är `Last pump alarm` den senaste posten med händelse 01.
`Last pump event` kan vara senare. Historiken finns kvar vid tystnad.
`Pump event log fresh` förutsätter en aktuell bekräftelse. Ett avbrott kan
därför synas som okänt driftstopp även om det finns en äldre larmtext.

`Suspected compressor alarm stop` kräver att senaste journalposten
är ett tryck- eller inverterlarm, att kaminläget är av och att kompressorns
frekvens, in- och uteffekt är noll i en sammanhängande effektavläsning.
Status ska vara `2802000010`, `3802000010` eller `2806000010` och ha
parats med aktuell effekt. Kaminläget gav också `2806000010` vid ett
paneltest. De gamla larmmaskerna låg kvar på noll under stoppen. HA:s
historik och larmloggen visar sambandet i efterhand. Råfilerna innehöll
ingen hel övergång till ett nytt sådant larm. Testerna för positivt
larmstopp använder därför konstruerade ramar. Maskiner med andra profiler
eller andra typer av larm kan behöva ytterligare avkodning.

`Electric heater only` kräver positivt tillskott med stillastående
kompressor och konsekvent summa i samma svar. Det inträffade i 3 912
av 150 087 effektsvar, även vid normal drift. Enbart elpatron innebär
alltså inget säkert larm. Inget larm kvitteras och inga nya kommandon
skickas av diagnostiken.

### Värmekurva och rumskorrigering

I läget Out & In gav alla 133 382 korta svar på `01:01f3` samma samband,
med råvärden i tiondelar.

```text
rumskorrigering (01f9) = min(100, 2 × (valt rumsvärde 0219 − TE3 01ff))
grundvärde             = framledningsbörvärde 01f3 − rumskorrigering
```

I 16 649 större svar låg även utetemperaturen `01e5` och sex kurvpunkter
från `01e7` till `01f1`. På kurva 5 gav de fyra första punkterna
25,8 / 30,0 / 34,7 / 37,6 °C vid +10 / +5 / 0 / −5 °C. Linjär interpolation
med heltalsdelen av ändringen mot nästa kallare punkt stämde varje gång.
Ovanför +10 °C fortsatte första lutningen. Uppmätt område var −4,7 till
+19,4 °C. De två sista punkterna, andra kurvor och undre gränsen för
rumskorrigeringen är inte verifierade.

Den nya kvarten gav 94 av 94 för korrigeringen och 13 av 13 för kurvan.
Vid −0,3 °C ute gav kurvan 34,8 °C. Med TE3 på 24,7 °C och valt värde
29 °C tillkom 8,6 K, vilket gav 43,4 °C. Ett prissteg på 2 °C kan alltså
flytta framledningsbörvärdet 4 K innan övre begränsningen nås.
Firmware läser börvärdet och korrigeringen direkt ur samma svar.

### Drift, elpatron och varmvatten

| Bank och byte | Tolkning | Kontroll |
|---|---|---|
| `01:0018` bit 02 / 04 | Värmebehov / varmvattenbehov | Kan vara aktiva samtidigt och under avfrostning |
| `01:0017` bit 08 och `0018` bitarna 04 och 08 | Kompressorbegäran för varmvatten | Alla tre bitar krävs. Positivt `02d7` i 5 160 par |
| `01:0017` bit 10 | Kallvädersflagga | Växlar nära −0,5 respektive +0,5 °C. Exakt funktion okänd |
| `01:0018` värde 18/1A/1C/1E och `001b` värde 16 | Avfrostning | Av 18 613 närliggande effektsvar visade samtliga stillastående kompressor och 3 206 även eltillskott |
| `01:0145` ord mask 001E | Steg för elpatronen | 117 284 par, 5 070 med effekt. Alla tretton nivåer 0–6 kW stämde mot 0315 |
| `01:02b4` | Valt varmvattenbörvärde | 53,1 °C normalt och 70,0 °C vid extra varmvatten |
| `01:02b8` / `02ba` | Kvarvarande gångtid och paus för varmvatten i sekunder | Räknarna kan överlappa |
| `01:02c3` | Fläktens styrsignal | 87 % med 30 % reduktion gav 60,9 % i lågläge |
| `01:02cb`–`02d1` | Kondenseringstemperatur, två uppskattade tryck och kvot | Alla 150 087 kvoter gav heltalsdelen av 10 × 02cd / 02cf. Separata tryckgivare har inte bekräftats |
| `01:02d5` / `02d7` / `02d9` | Begärda frekvenser för värme, varmvatten och kompressor | Faktisk frekvens finns fortfarande i 02e9 |
| `01:0323` / `0327` | Nedräkning från 300 s efter stopp respektive 900 s efter start | 372 stopp och 511 starter med mindre än 10 s mellan mätpunkterna. Ingen start tidigare än båda räknarna medgav |
| `01:032f` | Experimentell gångtidsräknare | Utgår från 3 000 s. Exakt avfrostningstid kan inte beräknas av den |
| `01:033d` / `0341` | Troligt mål och differens för expansionsventilen | 0341 låg inom 0,1 K från TE4 minus TE5 i 119 891 av 125 100 par. Målet bygger på äldre layout |

Vid jämförelse används det närmaste svaret inom mindre än två sekunder.
Villkoret för kompressorbegäran gav inga avvikelser i 125 100 råa par.
Av dessa godkänns 125 099 för publicering. Ett ensamt `281a000010` har
en avvikande sista byte och lämnas okänt. I samtliga 572 par med varmvattenbehov
och släckt bit 08 i `0017` var tillskottet på. Biten släcktes kring 53 °C
vid två veckohöjningar och tändes igen kring 43 °C. Villkoret bakom själva
omslaget är okänt. Den avlästa veckotimern och varmvattenbehovet räcker
inte för att fastställa vilket värmeslag som faktiskt produceras.

För den här EX50 med 6 kW elpatron ger `mask = ord & 0x1e` och
`(mask & 0x0e) × 250 + (2500 om bit 0x10 är satt)` effekten i W.
Maskerna 10, 12 och 14 i hex saknar observationer. Där visas bara masken.
Använd ordinarie effektfält i energimätningen. Fördelningen mellan värme
och varmvatten ändras inte av denna analys.

### Scheman och inställningar

I `03:0f1e` finns fyra fyrabytesposter för dagkod, timme, minut och funktion.
Koderna 09/0a stämde med vardag/helg och 08/07 med start/slut på dagperioden.
`01:0013` bit 04 följde 05–19 på vardagar och 06–19 på helger i 149 958
svar enligt pumpens klocka. Det visar tidsperioden även när fläkten är i lågläge.

`03:0f2e` hade `01 02 00 06`. Båda observerade måndagarna kl. 02.00–02.10
hade `01:0016` bit 80 tillsammans med bit 20. Det gav 131 observationer.
Manuell extra varmvattenkörning gav enbart bit 20. Detta stämmer med
veckostart i EX50 G2-manualen från 2018, avsnitt 2.12. Flaggan visar
startfasen och kan inte bekräfta att en behandling har genomförts.

| Inställning i bank 00 | Observation | Bedömning |
|---|---|---|
| `0330` | +1,1 K | Kandidat för CW heater allowed. Panelvärde och placering stämmer. Avsnitt 2.4 beskriver marginal mot rumsvärdet för husvärmens eltillskott |
| `033a` | 100 % | Kandidat för cirkulationspumpens inställning med stöd av 1.60-layouten. Verkligt flöde okänt |
| `0375` | 1,5 K | VV-hysteres. Flera starter vid 51,6 °C när målet var 53,1 °C |
| `03fd` / `03ff` | −30 % / +30 % | Relativ justering i lågt/högt fläktläge. Högsta verkliga styrsignal okänd |
| `0421` / `0423` | 25 / 82 Hz | Överensstämmer med minsta och största positiva värmebegäran och äldre registerlayout |

För att upprepa analysen utan att hålla hela veckofiler i minnet kör
`python3 diagnostics_v170.py fil1.pcap fil2.pcap > kontroll.json`.
Verktyget separerar filer och adresspar. Ofullständiga fält och trasig
CRC tas inte med. Överlappande filer måste väljas bort innan man summerar.
För löpande råvärden och samtliga poster i en mindre fångst används
`python3 pcap_decode_v170.py fil1.pcap --output avkodat.json`.

### Elpatronens tillslag och användning

Långa svar från bank 05 innehåller fyra räknare före de vanliga
energiuppgifterna. I den installerade EX50 följer de stigande flanker
för fyra utgångar i ordet `01:0145`. Alla värden i tabellen är ökningar
inom enskilda fångster. Jämförelsen hoppar över tidsluckor på minst en
timme och avtagande räknare. Den korta läsningen från `05:002c` saknar
dessa fyra fält.

| Bank 05 | Bit i 0145 | Steg på denna EX50 | Räknare | Direkt observerade tillslag | Med kompletterande effektsvar |
|---|---|---|---|---|---|
| 0010 | 02 | 500 W | 121 | 111 | 119 |
| 0014 | 04 | 1 000 W | 37 | 36 | 36 |
| 0018 | 08 | 2 000 W | 12 | 12 | 12 |
| 001c | 10 | 2 500 W | 7 | 7 | 7 |

Av 16 694 intervall avvek fyra även med kompletterande effektsvar.
Ett tillslag hamnade på andra sidan en minutgräns. I två luckor gick
det inte att återfinna tre tillslag. Enbart kända stegkombinationer
används för jämförelsen. Fälten läses som LE32 med fyra bytes mellanrum.
Det övre ordet har ännu aldrig ändrats. Räknarna visas som kandidater
och är avstängda som standard. De mäter varken drifttid eller kWh.

Bit `20` i samma utgångsord följde varmvattenbehovet i alla 4 470
parningar med aktiv elpatron, känd effekt och både status och utgång
inom två sekunder från effektsvaret. 742 pekade på varmvatten och
3 728 på husvärme. Förändringar ligger ibland förskjutna vid växling.
I firmware måste alla tre svar ha kommit inom två sekunder från varandra.
Ändrade flaggor eller ändrad effekt kräver ny bekräftelse. Senaste giltiga
grupp löper ut efter 45 sekunder.

Som oberoende kontroll jämförs ökningen av värmeräknarna i bank 05
med båda flaggorna. Två mätningar måste ligga mindre än 20 sekunder
isär. Båda signalerna måste ha samma värde genom hela intervallet
med ett svar mindre än 12 sekunder före och efter. Inom 92 802 sådana
intervall för husvärme ökade varmvattenräknaren aldrig. Under 2 903
intervall för varmvatten ökade den 15,17 kWh medan kompressorvärme och
tillskott steg 7,32 respektive 8,00 kWh. Skillnaden per intervall höll
sig inom 0,01 kWh utom en gång. Avrundning och urval av korta intervall
påverkar summorna. Dessa intervall täcker bara en del av drifttiden.

I `diagnostics_v170.py` redovisas underlaget i `heater_evidence`.
Energi anges där i hundradels kWh. `direct_N` räknar övergångar i
utgångsordet och `combined_N` tar även med effektsvar. `counter_N`
är pumpens räknarökning. `Electric heater destination estimate` visar
`heating`, `hot_water`, `off` eller `unknown` i HA. Detta är en
uppskattning av vald krets. Fysisk ventilposition är fortfarande okänd.
Diagnostiken ändrar ingen fördelning av elförbrukning.

### Kontroll på kortet

Efter OTA visade HA samma typ, kod och tid för senaste larmet som
en separat rekonstruktion av larmloggen. Vid kvällens avfrostning
observerades `281a000016` med 0 Hz. Därefter kom `280a000010` vid
13,6 °C avluft, följt av `282a000010` och 29,1 Hz. Inget nytt
larmstopp indikerades. Vid ett senare stickprov var kompressorn uppe
i 52,2 Hz. Båda fångsterna gav tillsammans 77 kompletta loggläsningar.

### Kamintid och filterpåminnelse

När kaminläget aktiverades på panelen den 14 november räknade
`01:02c7` ned från 299 till 232 på 66,6 sekunder. När användaren
stängde av läget återgick värdet till noll. Av 125 100 svar med en
status inom två sekunder hade elva både positiv tid och satt kaminbit
(`01:0014`, mask `04`). Övriga hade båda av. HA visar de rapporterade
sekunderna i `Fireplace time remaining`. Tiden avser pumpens kaminläge.
Eldens brinntid går inte att läsa av här.

Händelsen `01 12` inträffade klockan 12.00 både 11 juni och
17 september 2026. Mellan `03 12` den 19 juni och nästa `01 12` gick
90 kalenderdagar. En ny `03 12` kom 20 september. Antal dagar till
filterbyte i `00:0419` minskade vid tolvslaget mitt på dagen. För
positiva dagtal blir prognosen enligt pumpens egen klocka

```text
datum + återstående dagar − 1 dag om klockan är före 12.00
```

Alla 116 999 parningar med klockan inom två sekunder i de sju
inspelningarna pekade på 18 december 2026 kl. 12.00. Det är upprepade
beräkningar av samma datum. Typen stämmer även med avkodningen i 2.50.
En paneljämförelse för 1.70 återstår. Varken filterpåminnelsen eller en
okänd typ kan på egen hand utlösa indikeringen för kompressorstopp.

### Delräknare för värme och tid

Ett kort svar på `01:0365` innehåller alla fem delräknarna samtidigt.
`pcap_decode_v170.py` ger dem under `subcounters`. Långa läsningar
delar gruppen mellan två svar. Analysen hoppar över sådana grupper.

| Bank 01 | Format | Innehåll | Omslag |
|---|---|---|---|
| `0371` | U16 LE | Avgiven kompressorvärme | 36 000 Ws |
| `0373` | U16 LE | Tillskottsvärme | 36 000 Ws |
| `0377` | U16 LE | Värme till varmvatten | 36 000 Ws |
| `037b` | U8 | Kompressorns drifttid | 60 s |
| `037c` | U8 | Total drifttid | 60 s |

Orden vid `0375` och `0379` var genomgående noll. Tolkning saknas.
36 000 Ws motsvarar ett steg om 0,01 kWh i bank 05. Flera omslag kan
ske mellan två svar. En differens modulo 36 000 räcker därför för att
pröva en hypotes men ger ingen säker absolut energi på egen hand.

I `diagnostics_v170.py` redovisas kontrollerna i `subcounter_evidence`.
Av 133 436 prov i sju inspelningar gav 122 045 par ett användbart
intervall. De två svaren måste ligga minst en och mindre än 20 sekunder
isär i samma ström. Differensen i `037c` räknad modulo 60 ska vara positiv
och skilja mindre än 1,5 sekunder från inspelningstiden. Effekt, status,
utgångar och heltalsräknare paras var för sig med närmaste svar inom
två sekunder. Vid kontroll mot effekt krävs samma värde vid båda ändarna.
Effekten kan ändå ha varierat däremellan.

| Jämförelse med differens | Intervall | Därav aktiva | Avvikelser |
|---|---:|---:|---:|
| Kompressortid mot positiv frekvens och effekt | 93 278 | 18 360 | 0 |
| Kompressortid mot utgångsbit `01` | 87 490 | 12 583 | 0 |
| Tillskott mot watt × sekunder | 94 003 | 4 128 | 0 |
| Varmvatten mot total värmeeffekt med varmvattenbehov | 2 370 | 1 353 | 0 |
| Kompressorvärme mot avgiven effekt | 84 310 | 9 392 | 319 |

I 4 511 intervall gav avgiven effekt och eleffekt olika förutsägelser
med båda effekterna och tillskottet oförändrade vid ändpunkterna.
`0371` följde avgiven värme exakt i 4 457 fall och elförbrukning i noll.
En livstidsräknare för kompressorns el är därmed fortfarande okänd.
Vid kombination med hela minuter från bank 05 gav 2 080 av 90 100
intervall ett fel på en minut. Pumpen läser delarna vid olika tidpunkter.
Därför används delräknarna bara för analys av inspelningar.

### Utgångar vid växling

`01:0145` ger även `Hot water output flag` (mask `20`) och
`Compressor output flag` (mask `01`). De visas som utgångar i HA.
Avläsningen säger inget säkert om en fysisk ventil har hunnit röra sig.

Med lika bit `20` vid intervallets båda ändar följde varmvattenräknaren
summan av kompressorvärme och tillskott i 1 814 intervall. Den stod
stilla i 14 830 intervall där biten var av. Inga avvikelser hittades
modulo 36 000 Ws. Fall där båda möjliga svaren var noll uteslöts.
Behovsbiten `01:0018` mask `04` gav sju avvikelser bland 20 476
jämförbara intervall i sitt eget urval.

Den 29 november kl. 06.05.25 visade status varmvattenbehov.
Kl. 06.05.49 var utgångsordet fortfarande `3103` med 500 W tillskott
och varmvattenutgången av. Kl. 06.06.04 var ordet `3121` med
varmvattenutgången på. Vid nedvarvning syntes även omvänd ordning.
Utgångar, behov och uppmätt effekt behöver alltså kunna visas var för sig.

### Startförlopp i inspelningarna

Följande hypoteser används enbart i analysverktygen. Underlaget är samma
sju inspelningar. I 149 985 kända utgångsord var bit `0100` alltid satt när
kompressorbiten `0001` var satt. I 608 ord var bara den första av dessa
båda bitar satt. Vi kallar den kombinationen möjlig startförberedelse.
Det är antal prov. Samma start kan ge flera prov.

Av 530 sådana kombinationer med ett närliggande svar på `01:0365` visade
527 råvärdet 200. Av 526 med en konsekvent effektavläsning inom två
sekunder visade 520 stillastående kompressor och sex pågående drift.
Fyra avläsningar saknade en konsekvent effektbild. Ett enstaka
förberedelseprov räcker alltså inte för att avgöra om en start lyckas.

| Bank 01 | Avläsning | Belägg och begränsning |
|---|---|---|
| `0365` | U16 LE, möjligt ventilläge | Samma relativa plats som det andra expansionsventilläget i 1.60. Enheten är okänd |
| `0367` | U8, 0–10 s | När föregående tid var längre än provintervallet låg positivt läge kvar i 6 531 av 6 531 par. Själva tidräkningen avvek i sju par |
| `0368` | U8, 0–30 s | Med positivt läge i båda ändarna, föregående `036c` noll och föregående `0368` positiv räknade den ned till minst noll i samtliga 1 443 par |
| `036c` | U8, 0–5 s | Värdet 5 förekommer även i vila. När både läge och tid var positiva hade alla 436 prov läge 200 och stillastående kompressor |

Vid 367 övergångar från positiv `036c` till noll med positivt läge vid båda
ändarna följde kompressorns nya driftsekunder i 363 fall uttrycket
`max(0, förflutna sekunder − föregående 036c − 1)`. Det är en observerad
fördröjning. Den används inte för att styra en start.
Samma intervallkrav gäller som för delräknarna ovan.
Se `candidate_startup` i avkodaren och `startup_evidence` i diagnostiken.

### Möjlig styrsignal till cirkulationspumpen

En annan observation rör `01:02c9`. Detta fält kommer i **samma svar
som effekten**. I 150 087 svar hittades bara tre värden.

| Råvärde | Trolig styrsignal | Antal svar | Samtidig observation |
|---|---|---:|---|
| 300 | 30 % | 64 813 | Inga svar med kompressoreffekt, kompressorfrekvens eller tillskott |
| 550 | 55 % | 8 101 | Varmvatten, även vid drift med enbart elpatron |
| 1 000 | 100 % | 77 173 | Husvärmekrets, även vid väntan och under avfrostning |

Inställningen `00:033a` låg samtidigt på 1 000 vid varje avläsning.
De närliggande fälten `00:033c` och `00:03e8` låg på 300 respektive 550.
I EX50 G2-manualen från 2018 anges 30–100 procent för UV Pumphastighet
i avsnitt 14.1. Ingen har ändrat parametrarna som del av testet. Vi vet
ännu inte om signalen verkligen är en hastighetsorder. Varken flöde
eller fysiskt varvtal kan utläsas ur den här jämförelsen.

I 117 284 par med känt utgångsord inom två sekunder gällde exakt att
`02c9 = 550` när varmvattenbiten `0145 & 20` var satt och endast då.
Det gav 4 948 positiva par. Med samma klassning i intervallets ändpunkter
stämde fördelningen enligt värmeresterna i 2 291 varmvattenintervall och
20 216 övriga intervall. Nollfall utan information uteslöts som ovan.
De fem nya inspelningarna från kvällen gav enbart värdet 1 000. De
bekräftar därför bara det fallet.

För avkodning finns `candidate_circulation_command_pct`. Ändras en
inställning kan denna koppling till driftsätt försvinna helt. I
`comfortzone-protocol170.yaml` aktiverar `ex50_circuit_allocation`
fördelning av kompressorelen efter kontroll av alla tre inställningar
och effektvärdena. Motstridiga signaler ger ofördelad el. Det påverkar
varken styrningen eller elpatronens separata räknare. Se
[jämförelsen mot värmeräknarna](ENERGI-170.md#circulation-command-experiment)
och [testet av ESPHome-koden](ENERGI-170.md#ex50-allocation-in-esphome).

### Tryck och temperatur

För de 477 olika råtemperaturerna i `01:02cb` gav `01:02cd` alltid
samma tryck vid samma temperatur i samtliga 150 087 prov. Det är
förenligt med en beräkning eller en tabell. Två oberoende givare är
inte bekräftade. Använd därför larmloggen för att identifiera ett
trycklarm. En tröskel på detta uppskattade tryck har inte verifierats.

### Slutet på avfrostningen i EX50, 2026-12-14

I bank 01 verkar två intilliggande U16 LE-fält beskriva slutet av
avfrostningen. Tolkningen bygger på den här pumpens trafik. Den är
ännu en hypotes. [Analysverktyget](defrost_v170.py) använder bara
inspelade svar. Temperaturerna nedan är råvärden i tiondels grader.

* `033b` ser ut att ange en gräns för avluftstemperaturen TE7. När TE7
  är högst noll ser vi vanligen 999. Sambandet mellan 999 och TE7 ≤ 0
  hade 18 avvikelser i 124 934 par. Bland de övriga registervärdena
  (alla utom 999) stämde `(2 × TE3) // 5` i 84 603 av 84 613 par.
  TE3 är inomhusgivaren. Heltalsdivision avrundar nedåt.
* `0339` kan bli positivt redan under nedvarvning. Under avfrostning
  med TE7 under den beräknade gränsen låg det på `30000 // TE3` eller
  en sekund lägre i 14 567 av 14 567 par. Ett sådant värde kan ligga
  kvar i flera minuter.
* När TE7 når gränsen verkar nedräkningen börja. Vid 24,2 °C på TE3
  ger modellen 9,6 °C och 123 sekunder. Vid första passagen i de
  undersökta förloppen låg TE3 mellan 23,6 och 25,2 °C. Underlaget
  säger därför lite om andra inomhustemperaturer.

Vi kontrollerade CRC, höll isär filer och ändpunkter och jämförde
register med närmaste status inom mindre än två sekunder. Statusen
kommer från `0017–001b` enligt avsnittet om drift ovan. Ett komplett
förlopp kräver känd inaktiv status på båda sidor, känd status hela
vägen och högst 45 sekunder mellan statusproven. För prognosen tog vi
första avläsningen i spannet 1–110 sekunder för att undvika de små
variationerna kring startvärdet. Samtliga 3 615 sådana avläsningar
med närliggande status hörde till avfrostning.

Slutintervallet sträcker sig från sista aktiva till första inaktiva
statusprov. Dess medianbredd var 7,0 sekunder. Vi adderade det avlästa
antalet sekunder till svarstiden och fick ett beräknat slut med
103–110 sekunders framförhållning. Tabellen visar antalet träffar.
För temperaturmodellerna prövade vi om beräknat slut minus föreslagen
tid låg mellan de två prov som omsluter första gränspassagen, med en
sekunds marginal. Referensen för dessa modeller är alltså timerns
prognos. De två första resultatkolumnerna jämför den med statusen.

| Inspelning 2026 | Förlopp | Inom slutintervallet | Med ±1 s | TE3-modell | TE7 ≥ 10 °C + 120 s | TE7 > 10 °C + 120 s |
|---|---:|---:|---:|---:|---:|---:|
| 28 okt–4 nov | 94 | 85 | 94 | 94 | 87 | 75 |
| 28 nov–5 dec | 104 | 94 | 104 | 104 | 88 | 67 |
| 26–27 okt, separat kontroll | 12 | 11 | 12 | 12 | 12 | 12 |
| 28 okt, separat kontroll | 3 | 2 | 3 | 3 | 2 | 3 |
| **Totalt** | **213** | **192** | **213** | **213** | **189** | **157** |

De 15 separata förloppen är också förenliga med en fast tid efter
TE7 > 10 °C. Veckoinspelningarna ger starkare stöd för TE3-modellen.
Vi kan inte ange sluttiden med en sekunds precision utifrån glesa
avläsningar. När kompressorn startar igen är en separat fråga.

Kör från projektroten med de fyra filerna var för sig i samma kommando.
Den kortare filen från `comfortzone-status-20261027` överlappar den
första inspelningen och ingår därför inte.

```sh
python3 defrost_v170.py \
  ~/comfortzone-passive-20261026-bounded/capture.pcap \
  ~/comfortzone-long-20261028-001251/data/capture.pcap \
  ~/comfortzone-week-20261028-205459/data/capture.pcap \
  ~/comfortzone-kallprofiler-20261128/capture.pcap
```

### Kontroller i ESPHome

Vid återspelning av samma fyra filer med en sekunds mätintervall
registrerade C++-koden 217 starter. I den sista filen följdes fyra
starter av luckor på 99–3 253 sekunder i statusserien. De räknas vid
start men ingår inte i de 213 kompletta förloppen ovan. För de båda
veckorna blev elpatronens observerade energi under avfrostning
2 676 respektive 2 765 Wh. Detta ingår redan i registrerad tillsatsel.

Fasen `ramp_down` är en indikation på möjlig avfrostning. Den kräver
statusbyte två i `3a/3c/3e`, kompressor i drift, noll i `032f` och
118–127 i `0339`. Under återspelningen syntes den 155 gånger.
Den fångar bara en del av starterna. Använd driftflaggan för att
avgöra om avfrostning pågår.

`defrost_v170.py` gör en separat kontroll av förvarningen. Den parar
status och effekt inom mindre än två sekunder och mäter från det senare
svaret till första aktiva statusprov. Den första indikationen för varje
start räknas en gång. Inom 90 sekunder och med sammanhängande känd
status kunde vi koppla 154 av 217 starter till en förvarning (4, 2, 65
och 83 i filordning). Medianen var 31,4 sekunder och spannet 2,4–88,4.
Två ytterligare mätpar avsåg samma övergång i oktober. Där följdes
`28 3a 00 00 10` av okänd status `28 1a 00 00 10` före aktiv status
`28 1a 00 00 16`. Vi har därför behållit den okända statusen och
uteslutit den övergången ur tidsstatistiken.

### Tidig prognos för avfrostningsstart

Vi kan använda gångtidsräknaren `01:032f` tillsammans med kompressorns
frekvens för att uppskatta när en avfrostning kan börja. Det här är
en empirisk modell för vår EX50. Vi har valt villkoren efter att ha
studerat samma fyra inspelningar som används för jämförelsen.

I [HA-mallen](home-assistant-dashboard/ex50-defrost-outlook.yaml) visas
prognosen när pumpen har positiv frekvens och effekt, avfrostningen är
inaktiv, TE7 är högst −5 °C och räknaren står på 1–300 sekunder.
Tillägget för nedvarvning i sekunder är `(Hz − 27) × 2,5`, begränsat
till 10–85 sekunder. Exempelvis ger 51 Hz och 270 sekunder kvar på
räknaren en prognos på 330 sekunder. HA tar hänsyn till mätvärdets
ålder vid omräkning och visar okänt utanför prognosfönstret. När
räknaren når noll kan fasen `ramp_down` ge fortsatt vägledning.

`early` i [analysverktyget](defrost_v170.py) använder första matchande
effektsvar och närmast föregående status inom 45 sekunder. En ny prognos
kräver att räknaren först varit över 300 igen. Vi jämför med första
aktiva statusprovet. Utvärderingen avbryts vid okänd status, lucka
över 45 sekunder eller filslut innan utfallet är känt. Vi räknar en
miss om ingen aktiv status har setts när vi passerar räknarens tid
plus 120 sekunder med sammanhängande mätning.

| Inspelning | Observerade starter | Prognoser | Avbrutna | Bedömbara | Inom 30 s |
|---|---:|---:|---:|---:|---:|
| 26–27 okt | 12 | 8 | 3 | 5 | 4 |
| 28 okt | 3 | 3 | 0 | 3 | 3 |
| 28 okt–4 nov | 94 | 85 | 23 | 62 | 56 |
| 28 nov–5 dec | 108 | 100 | 19 | 81 | 80 |
| Totalt | 217 | 196 | 45 | 151 | 143 |

För de 151 bedömbara prognoserna var framförhållningen i median
329 sekunder. Alla följdes av avfrostning inom utvärderingsfönstret.
Medianen av absolutfelet var 4,7 sekunder och största felet 67,7
sekunder. Med ett fast tillägg på 35 sekunder blev medianen 17,1
sekunder och 131 hamnade inom 30 sekunder. Glesa statusprov begränsar
tidsupplösningen. Fler inspelningar behövs för en oberoende kontroll.
Använd prognosen endast för visning.
