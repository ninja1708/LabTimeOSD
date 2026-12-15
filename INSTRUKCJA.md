# Instrukcja: od zera do latania

Wszystko, czego potrzebujesz, jest w tym folderze. Nic nie trzeba programować. Rozdziały 1–6 robisz
**raz**. Przy każdym lataniu wystarczy [rozdział 8](#8-każde-latanie).

> [!WARNING]
> **Całość była testowana tylko na aparaturze RadioMaster TX16S MK3.** Na żadnej innej (Pocket, Boxer, Zorro,
> TX12, TX15, starszy TX16S i pozostałe) nikt jej jeszcze nie uruchamiał. Według listy ELRS programy do nich
> pasują, a skrypt LapT działa w symulacji, ale robisz to na własne ryzyko.

| Plik | Do czego |
|---|---|
| `WGRAJ.bat` | wgrywa programy do obu płytek i do backpacka aparatury (Windows) |
| `firmware/esp-rssi/`, `firmware/esp-wifi/` | programy płytek, `WGRAJ.bat` bierze je sam |
| `firmware/ESP32C3_TX_Backpack_text.bin` | program backpacka: TX16S **MK3**, TX15 |
| `firmware/ESP8285_TX_Backpack_text.bin` | program backpacka: Pocket, Boxer, Zorro, TX12, starszy TX16S (z wewnętrznym ELRS) |
| `lua/WIDGETS/TxtTest/` | widżet na kartę SD: aparatury z **kolorowym** ekranem (TX16S, TX15) |
| `lua/SCRIPTS/TELEMETRY/LapT.lua` | skrypt na kartę SD: aparatury z **czarno-białym** ekranem (Pocket, Boxer, Zorro, TX12) |

Bramka to dwie płytki XIAO ESP32-**C5**:

- **ESP RSSI** – mierzy sygnał drona. Wisi przy miejscu przelotu.
- **ESP WiFi** – robi sieć `LabTimer` ze stroną na telefon i wysyła czasy do aparatury.

Sieć: `LabTimer`, hasło: `labtimer1`, strona: http://192.168.4.1

Pełna lista sprzętu i szczegóły techniczne są w [README](README.md).

## 1. Wgraj programy do płytek

1. Naklej na płytki kawałki taśmy z napisami **RSSI** i **WiFi**.
2. Uruchom `WGRAJ.bat`. Za pierwszym razem może pobrać narzędzie do wgrywania (60 MB), więc komputer
   musi mieć internet.
3. Podłącz kablem USB **tylko** płytkę RSSI i naciśnij **„Wgraj ESP RSSI”**. Poczekaj na „Gotowe!”.
4. Odłącz ją, podłącz płytkę WiFi i naciśnij **„Wgraj ESP WiFi”**. Poczekaj na „Gotowe!”.

Program nie widzi płytki? Użyj kabla, który przesyła dane (nie tylko ładuje), albo podłącz płytkę,
trzymając na niej wciśnięty przycisk **B**.

Tak samo wgrywasz później nowe wersje. Zapisane czasy i kalibracja zostają.

## 2. Połącz płytki przewodami

Najpierw odłącz zasilanie. Przewody D4 i D5 idą **na krzyż**:

| ESP RSSI | ESP WiFi |
|---|---|
| D4 | D5 |
| D5 | D4 |
| GND | GND |
| VBUS | VBUS (**tylko** gdy obie zasila jeden kabel USB) |

Podłącz też antenę do każdej płytki.

## 3. Wgraj program backpacka w aparaturze

Backpack to mały moduł Wi-Fi wbudowany w aparaturę z ELRS. Robi się to przez Wi-Fi, bez kabla. Wyłącz na
ten czas bramkę.

1. Na radiu: ELRS Lua → WiFi Connectivity → **Enable Backpack WiFi**.
2. Połącz komputer z siecią `ExpressLRS TX Backpack` (hasło `expresslrs`). Nie ma ona internetu, to
   normalne.
3. Uruchom `WGRAJ.bat` i naciśnij **„Wgraj backpack”**. Potwierdź nazwę swojej aparatury. Nie wyłączaj radia,
   aż zobaczysz „Program wgrany”.
4. Poczekaj 20 s, powtórz punkty 1 i 2 i naciśnij **„Wgraj backpack” drugi raz**. Teraz backpack dostaje
   sieć `LabTimer`. Ma się pojawić „Gotowe!”.

Ten przycisk był sprawdzony tylko w symulacji, jeszcze na żadnej prawdziwej aparaturze. Gdyby zawiódł,
wgraj plik ręcznie: [README, rozdział 3.1](README.md#31-backpack-aparatura).

Program sam dobiera plik do aparatury, a backpack odrzuca niepasujący. Potrzebne są ELRS z backpackiem
i EdgeTX.

Powrót do oryginału: ExpressLRS Configurator, oficjalne wydanie Backpacka.

## 4. Ustaw aparaturę

1. Skopiuj na kartę SD plik pasujący do ekranu i uruchom radio ponownie:
   - ekran kolorowy: folder `lua/WIDGETS`, ma powstać `/WIDGETS/TxtTest/main.lua`,
   - ekran czarno-biały: folder `lua/SCRIPTS`, ma powstać `/SCRIPTS/TELEMETRY/LapT.lua`.
2. ELRS Lua → **Backpack**: HT Enable = **On**, HT Start Channel = **EdgeTX**, Telemetry = **WiFi**.
3. ELRS Lua → **Telem Ratio**: **1:4**. Potem wyjdź z menu ELRS.
4. Model → **Trainer**: **Master/CRSF**.
5. Pokaż czasy na ekranie:
   - **kolorowy:** na ekranie głównym przytrzymaj długo i dodaj widżet **TxtTest**, najlepiej na cały ekran.
     W jego opcjach ustaw **OSD = 1**. Na dole powinno być `OSD v7`.
   - **czarno-biały** (nietestowane na prawdziwej aparaturze): Model → **Display** → Screen 1 = **Script**, wybierz **LapT**. Potem na ekranie głównym
     otwórz ekran telemetrii (przycisk TELE albo przytrzymaj PAGE). Zobaczysz `LapT v2` i „Czekam na bramke”.

Skrypt LapT działa też w tle, więc nie musisz mieć go otwartego. Pokazuje ostatni czas, najlepszy (Naj),
średnią (Sr) i na dole stan OSD.

## 5. Ustaw OSD drona

W Betaflight Configurator włącz telemetrię, a w zakładce **OSD** włącz:

- Betaflight 2025.12 i nowszy: **Custom Message 1–4**,
- starszy (od 4.4): **Nazwa modelu** (*Craft Name*), nie „Nazwa pilota”.

Ustaw napisy na podglądzie i kliknij **Zapisz**.

## 6. Pierwsze uruchomienie

1. Zamocuj ESP RSSI na środku górnej poprzeczki bramki, tak żeby dron przelatywał tuż pod nią.
2. Ustaw na dronie kanał **R1, R3, R6 albo R7** i taką moc VTX, z jaką będziesz latać. W pokoju
   wybierz najniższą.
3. Włącz bramkę i aparaturę. Połącz telefon z siecią `LabTimer` i otwórz stronę. Telefon może
   ostrzec, że sieć nie ma internetu: zostań w niej.
4. Wybierz swój kanał na górze strony. Telefon go zapamięta.
5. Poczekaj do minuty na napis **„Aparatura połączona”**.
6. Na dole strony otwórz „OSD, test i dane” i ustaw **kanał na OSD** na kanał swojego drona.
7. W tym samym miejscu wpisz `TEST` i naciśnij „Wyślij”. Napis powinien pojawić się na aparaturze,
   a przy podłączonym dronie także na OSD.
8. Wybierz swoją aparaturę, żeby bramka łączyła się z nią także wtedy, gdy radio włączysz pierwsze:
   wyłącz bramkę, odczekaj minutę przy włączonym radiu, włącz bramkę. Na stronie otwórz **„Aparatura”**,
   naciśnij „Szukaj aparatur” i wybierz swoją z listy. Do tego czasu włączaj bramkę przed radiem.
9. Zrób kalibrację (rozdział 7).

## 7. Kalibracja

Zrób ją na nowym torze i po każdej zmianie mocy VTX, anteny albo miejsca czujnika.
Wystarczy nosić włączonego drona w ręce. **Zdejmij śmigła.**

1. Wybierz kanał drona i otwórz **„Czułość bramki (kalibracja)”**.
2. Naciśnij **„Zmierz tor bez bramki”**. Przez 20 s noś drona po całym torze, także tuż obok bramki
   z czujnikiem, ale **nie przez nią**.
3. Naciśnij **„Zmierz w bramce”** i przenieś drona raz przez środek bramki.
4. Strona zaproponuje próg. Ustaw **„Najkrótsze okrążenie”** trochę poniżej swojego najlepszego czasu.
5. Naciśnij **„Zapisz”** i poczekaj na „Bramka działa z progiem … dB”.

Ustawienia zostają po wyłączeniu zasilania. Każdy kanał ma własne.

| Wynik | Co to znaczy |
|---|---|
| w bramce co najmniej 10 dB więcej niż na torze | bardzo dobrze |
| 4–10 dB więcej | powinno działać, sprawdź w locie |
| mniej niż 4 dB więcej | za mało, bramka będzie się mylić |
| strona pisze o przesterowaniu | sygnał za mocny |

W dwóch ostatnich przypadkach zmniejsz moc VTX. Jeśli to nie pomoże, odłącz zasilanie, odepnij antenę
od **ESP RSSI** (ta płytka tylko odbiera) i zmierz ponownie. Nie odpinaj anten ESP WiFi ani drona.

## 8. Każde latanie

1. Włącz bramkę i aparaturę, potem podłącz baterię drona.
2. Na stronie sprawdź kanał i napis „Aparatura połączona”.
3. Po założeniu nowej baterii naciśnij **„Nowa bateria”**. Na kanale OSD pełna bateria zwykle wykrywa się
   sama i przycisk jest wtedy nieaktywny.
4. Leć. **Pierwszy przelot to start** (na aparaturze `R1 L1 GO`), czasy liczą się od drugiego.
5. Po locie zobacz na stronie ranking, najlepsze okrążenie oraz 2 i 3 okrążenia pod rząd.

**Fałszywy czas?** Bramka złapała drona, który był tylko obok? Na stronie w „Ta bateria” naciśnij **„Usuń”** przy
tym okrążeniu. Jego czas doliczy się do następnego, np. 5, **1**, 6 s zmieni się w 5, **7** s. Gdy usuniesz ostatnie,
jego czas doliczy się do okrążenia, które dopiero przelecisz. Nie da się tego cofnąć. Usuwać można tylko
w bieżącej baterii.

Na OSD zobaczysz np. (Betaflight 2025.12 i nowszy; starszy pokazuje jedną linię, np. `L3 12.48 B11.92`):

| Linia | Znaczenie |
|---|---|
| `L3 12.48` | trzecie okrążenie, 12,48 s |
| `BEST 11.92` | najlepsze na tej baterii |
| `AVG 12.30` | średnia |
| `LAPS 3` | liczba okrążeń |

Napis pojawia się z opóźnieniem kilku sekund. Nie wpływa to na zmierzony czas.

## 9. Kilka osób naraz

- Każda osoba lata na innym kanale (R1, R3, R6, R7) i wybiera go na swoim telefonie.
- Do sieci może wejść 7 telefonów.
- Bramka wysyła czasy tylko do **jednej** aparatury naraz.
- Na OSD i aparaturę idzie tylko **jeden** kanał, wspólny dla wszystkich: „OSD, test i dane”.
- „Usuń wszystkie czasy” kasuje wyniki **wszystkich** kanałów. Najpierw pobierz plik CSV.

## 10. Gdy coś nie działa

| Objaw | Co zrobić |
|---|---|
| Liczy drona, który jest tylko obok | podnieś próg o 2–3 dB, fałszywy czas usuń na stronie (rozdział 8) |
| Nie liczy przelotów | obniż próg o 2–3 dB, sprawdź kanał drona |
| Gubi tylko szybkie okrążenia | zmniejsz „Najkrótsze okrążenie” |
| Liczy jeden przelot dwa razy | zwiększ „Najkrótsze okrążenie” |
| Strona: „Brak danych z ESP RSSI” | zasilanie ESP RSSI, przewód RSSI D4 → WiFi D5, GND |
| Strona: „Bramka nie potwierdziła ustawień” | przewód WiFi D4 → RSSI D5 |
| Strona: „Nie widzę aparatury” | włącz radio, poczekaj minutę, sprawdź Wi-Fi backpacka |
| Czasy są na stronie, ale nie na OSD | sprawdź kanał na OSD i linię `OSD` na dole widżetu albo skryptu |
| Widżet: „brak odpowiedzi”, skrypt: „cisza, Telem Ratio?” | ELRS Lua → Telem Ratio 1:4, zamknij menu ELRS |

Więcej w [README, rozdział „Problemy”](README.md#11-problemy).
