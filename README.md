# LabTimeOSD

Stoper okrążeń FPV: bramka z dwóch płytek XIAO ESP32-C5 mierzy czas okrążenia drona i wysyła
wynik na ekran aparatury z EdgeTX i wbudowanym ELRS oraz na OSD drona (Betaflight).

**Zacznij od [INSTRUKCJI](INSTRUKCJA.md):** wgranie gotowych programów, przewody, ustawienia, kalibracja,
latanie, krok po kroku. Ten plik opisuje szczegóły techniczne.

> [!WARNING]
> **Testowane tylko na aparaturze RadioMaster TX16S MK3.** Na żadnej innej projekt nie był jeszcze uruchamiany:
> pliki dla Pocketa, Boxera, Zorro, TX12, TX15 i starszego TX16S są, ale niesprawdzone.
>
> Projekt w trakcie. Próg czułości trzeba dobrać na miejscu, na swoim torze
> ([kalibracja](INSTRUKCJA.md#7-kalibracja)).

```text
dron (VTX analog)
   │ 5,8 GHz
   ▼
ESP RSSI  gate-rssi  ── skanuje R1 R3 R6 R7, wykrywa przeloty, liczy czasy
   │ UART: "R3 L2 23.41 B22.90"
   ▼
ESP WiFi  gate-wifi  ── własna sieć Wi-Fi „LabTimer”, strona na telefon, POST /text do backpacka
   │ Wi-Fi (backpack łączy się z siecią ESP WiFi)
   ▼
backpack ELRS (firmware lap-text) ──> moduł ELRS ──> wejścia trenera EdgeTX
   ▼
widżet TxtTest albo skrypt LapT ──(MSP2_SET_TEXT)──> OSD Betaflight
```

**Stan testów:**

| Co | Stan |
|---|---|
| ESP RSSI: odbiór czterech kanałów, wykrywanie przelotów, czasy | sprawdzone na sprzęcie |
| Połączenie płytek w obie strony, próg z ESP WiFi trafia do ESP RSSI | sprawdzone na sprzęcie |
| ESP WiFi → backpack → ekran aparatury | sprawdzone na TX16S MK3 |
| Wysyłanie z widżetu na OSD (`MSP2_SET_TEXT`) | sprawdzone na dronie, z TX16S MK3 |
| Strona: kalibracja i obliczenia | przebieg sprawdzony w symulacji; dokładność progu zależy od toru |
| Przycisk „Wgraj backpack” i wybór aparatury na stronie | sprawdzone w symulacji, **niesprawdzone na prawdziwej aparaturze** |
| `WGRAJ.bat`: wgrywanie płytek | ESP WiFi sprawdzona; ESP RSSI i start przez dwuklik **niesprawdzone** |
| Skrypt LapT na czarno-białe ekrany | sprawdzony w symulacji, **niesprawdzony na prawdziwej aparaturze** |
| Inne aparatury niż TX16S MK3 | **niesprawdzone** |
| Kilka telefonów i kilka dronów naraz | niesprawdzone |

**Informacje:**

- `esp32/gate-rssi` odbiera 5,8 GHz wbudowanym radiem ESP32-C5, bez modułu RX5808. Folder ma cały
  potrzebny kod i buduje się samodzielnie.
- Backpack ELRS potrzebuje zmienionego firmware z dodatkiem `POST /text`. Gotowe pliki są w
  `firmware/`; źródła (fork ExpressLRS Backpack, gałąź `lap-text`) nie są częścią tego repozytorium.
- Działa tylko z **analogowym** VTX na kanałach Raceband R1, R3, R6, R7.
- Licencja: CC BY-NC-SA 4.0, tylko użytek niekomercyjny. Firmware ESP RSSI bazuje na FPVGate C5MK
  (Louis Hitchcock), a pliki backpacka są na licencji GPL-3.0. Szczegóły w [LICENSE](LICENSE).

---

## 1. Potrzebny sprzęt

- 2× Seeed Studio XIAO ESP32-C5 (ESP RSSI i ESP WiFi), np. [Amazon.pl](https://www.amazon.pl/dp/B0HHR52N6C).
  Musi to być wersja **C5**: tylko ona ma radio 5 GHz, którym ESP RSSI odbiera sygnał drona.
- Aparatura z EdgeTX i wbudowanym modułem ELRS z backpackiem:
  - **RadioMaster TX16S MK3** (backpack ESP32-C3): jedyna przetestowana,
  - TX15 (ESP32-C3), starszy TX16S, Pocket, Boxer, Zorro, TX12 (ESP8285): nietestowane.
- Dron z Betaflight, odbiornikiem ELRS i **analogowym** VTX na jednym z kanałów R1, R3, R6, R7.
- Kabel USB-C do wgrywania (z przesyłaniem danych, nie tylko do ładowania) i 3–4 przewody.

## 2. Połączenie płytek

| ESP RSSI (gate-rssi) | ESP WiFi (gate-wifi) | Uwagi |
|---|---|---|
| D4 (GPIO23, TX) | D5 (GPIO24, RX) | wyniki, 115200 baud, 3,3 V |
| D5 (GPIO24, RX) | D4 (GPIO23, TX) | ustawienia czułości z telefonu |
| GND | GND | obowiązkowo |
| VBUS (5 V) | VBUS (5 V) | tylko gdy obie płytki zasila jeden kabel USB |

Przewody D4 i D5 idą na krzyż. Nie łącz VBUS–VBUS, gdy obie płytki mają własny kabel USB.
Nie używaj D6/D7 (UART0, logi startowe).

## 3. Wgrywanie

ESP RSSI i ESP WiFi najprościej wgrać programem [WGRAJ.bat](WGRAJ.bat) (3.2). PlatformIO jest potrzebny tylko
do własnych zmian w kodzie.

Polecenia `pio` uruchamiaj w PowerShell lub cmd (nie w Git Bash) z głównego folderu tego
repozytorium. Potrzebny jest [PlatformIO](https://platformio.org/install/cli). `COMx` to port płytki
(Menedżer urządzeń). Gdy płytka się nie pojawia: zmień kabel albo przytrzymaj przycisk B (BOOT) przy
podłączaniu.

### 3.1 Backpack (aparatura)

Backpack musi mieć firmware z dodatkiem `/text` (gałąź `lap-text`). Oryginalny go nie ma.

- **Programem `WGRAJ.bat`** (Windows): przycisk „Wgraj backpack”, krok po kroku w
  [INSTRUKCJI, rozdział 3](INSTRUKCJA.md#3-wgraj-program-backpacka-w-aparaturze). Ustawia też sieć z 3.3.
- **Przez stronę backpacka:** włącz Wi-Fi backpacka (ELRS Lua → WiFi Connectivity → Enable Backpack
  WiFi), połącz się z jego siecią, otwórz http://10.0.0.1 → Update → wybierz
  `firmware/ESP32C3_TX_Backpack_text.bin` (TX16S MK3) albo `firmware/ESP8285_TX_Backpack_text.bin` (Pocket,
  Boxer, Zorro, TX12, starszy TX16S). Przy komunikacie o niezgodności (*mismatch*) nie wymuszaj wgrania.
- **Albo przez ExpressLRS Configurator** (gdy masz źródła backpacka z gałęzią `lap-text`): zakładka
  Backpack → Local → ścieżka do folderu backpacka → cel swojej aparatury, np. „RadioMaster TX16S MK3 Internal TX”.

Powrót do oryginału: ExpressLRS Configurator, oficjalne wydanie Backpacka.

### 3.2 ESP RSSI i ESP WiFi

**Windows, bez PlatformIO:**

1. Pobierz całe repozytorium (na GitHubie: Code → Download ZIP) i je rozpakuj.
2. Uruchom `WGRAJ.bat`. Jeśli Windows ostrzeże o nieznanym pliku, możesz najpierw obejrzeć skrypt:
   `wgrywanie/wgraj.ps1`.
3. Podłącz jedną płytkę i naciśnij „Wgraj ESP RSSI” albo „Wgraj ESP WiFi”.
4. Poczekaj na „Gotowe!”, podłącz drugą płytkę i wgraj jej drugi program.

Program zapamiętuje, która płytka jest która, i ostrzega przed pomyłką. Używa `esptool` firmy Espressif:
bierze go z PlatformIO, a gdy go nie ma, pobiera raz z GitHuba (60 MB, potrzebny internet). Zapisane czasy
i kalibracja zostają w płytce.

**Ręcznie, dowolny system** (`esptool` 5, pliki z folderu `firmware`; adresy są ważne):

```text
esptool --chip esp32c5 --port COMx write-flash 0x2000 firmware/esp-rssi/bootloader.bin 0x8000 firmware/esp-rssi/partitions.bin 0x10000 firmware/esp-rssi/firmware.bin
esptool --chip esp32c5 --port COMy write-flash 0x2000 firmware/esp-wifi/bootloader.bin 0x8000 firmware/esp-wifi/partitions.bin 0xe000 firmware/esp-wifi/boot_app0.bin 0x10000 firmware/esp-wifi/firmware.bin
```

**Z kodu (PlatformIO):**

```text
pio run -d esp32/gate-rssi -e xiaoc5 -t upload --upload-port COMx
pio run -d esp32/gate-wifi -t upload --upload-port COMy
```

Po zmianie kodu skopiuj nowy `firmware.bin` z `esp32/gate-…/.pio/build/xiaoc5/` do `firmware/esp-…/`,
inaczej `WGRAJ.bat` wgra starą wersję.

Najwygodniej podłączać po jednej płytce, wtedy nie da się ich pomylić. Płytek nie trzeba ustawiać. Backpackowi trzeba raz podać sieć ESP WiFi (niżej).

### 3.3 Backpack w sieci ESP WiFi (raz)

1. Włącz ESP WiFi: tworzy sieć `LabTimer` (hasło `labtimer1`).
2. Połącz telefon lub komputer z siecią backpacka, otwórz http://10.0.0.1.
3. W części o sieci domowej (*home network*) wybierz `LabTimer`, wpisz hasło i zapisz z połączeniem.
4. Połącz telefon z siecią `LabTimer` i otwórz http://192.168.4.1. Po chwili strona pokaże
   „Aparatura połączona”.

Kolejność włączania jest dowolna. Backpack, który nie znajdzie sieci, tworzy własną; ESP WiFi po 15 s
wchodzi do niej i każe mu przejść do `LabTimer`. Robi to tylko z aparaturą wybraną na stronie w części
„Aparatura” (albo komendą `radio NAZWA`), żeby nie ruszać cudzych. Bez wyboru włączaj bramkę przed radiem.

### 3.4 Widżet albo skrypt na kartę SD

Aparatury z czarno-białym ekranem (Pocket, Boxer, Zorro, TX12): skopiuj folder `lua/SCRIPTS`. Wyjdzie
`/SCRIPTS/TELEMETRY/LapT.lua`. Włącza się go w Model → Display → Screen 1 = Script. Wysyła na OSD to samo co
widżet; tryb OSD (0/1/2) zmienia się na początku pliku.

Aparatury z kolorowym ekranem: skopiuj folder `lua/WIDGETS` na kartę SD aparatury. Wyjdzie `/WIDGETS/TxtTest/main.lua`.

## 4. Ustawienia aparatury (EdgeTX)

1. **ELRS Lua → Backpack:**
   - **HT Enable = On**
   - **HT Start Channel = EdgeTX**
   - **Telemetry = WiFi** (napięcie drona na stronie i samoczynne wykrywanie nowej baterii)
2. **ELRS Lua → Telem Ratio:** **1:4** (lub 1:2). Potrzebne do OSD: przy Std
   teksty idą do drona bardzo wolno i widżet pokazuje brak odpowiedzi.
3. **Model → Trainer:** tryb **Master/CRSF**.
4. **Ekran główny** (kolorowy; dla czarno-białego patrz 3.4): długie przytrzymanie → dodaj widżet **TxtTest**. Najlepiej na cały ekran
   (mieści się wtedy co najmniej 10 linii).
5. **Opcje widżetu:**

| Opcja | Wartość | Opis |
|---|---|---|
| OSD | 0 / 1 / 2 | 0: wyłączone; 1: cztery linie w Custom Message 1–4 (Betaflight 2025.12+), a na starszym jedna linia w Craft Name; 2: tylko jedna linia w Craft Name (Betaflight 4.4+) |

**Obsługa widżetu:** najnowsza wiadomość na dole, zielona. Długie ENTER albo dotknięcie ekranu czyści
listę. Na dole linia `OSD v7:` (czy dron przyjął tekst) i pasek diagnostyczny: liczba odebranych wiadomości, sekundy od ostatniej, liczba ramek
dobrych i błędnych, surowe wartości trn5–15.

## 5. Ustawienia Betaflight (OSD)

1. Betaflight Configurator → zakładka **OSD**.
2. Betaflight 2025.12 i nowszy (opcja widżetu OSD = 1): włącz elementy **Custom Message 1–4**.
   Przed pierwszym tekstem pokazują `CUSTOM_MSG1` itd.
3. Starszy Betaflight albo opcja OSD = 2: włącz **„Nazwa modelu”** (po angielsku *Craft Name*).
   To nie jest „Nazwa pilota”.
4. Ustaw elementy na podglądzie (pierwszy kwadracik = profil OSD 1), kliknij **Zapisz**.

Port MSP nie jest potrzebny: tekst przychodzi przez odbiornik ELRS (Serial RX, CRSF).

Jedna linia mieści **16 znaków**, więc wynik idzie bez kanału: `L2 23.41 B22.90`. Cztery linie:
`L2 23.41`, `BEST 22.90`, `AVG 23.15`, `LAPS 2`. Litery są zamieniane na wielkie, bo w czcionce
OSD pod małymi są symbole.

## 6. Parametry

### ESP RSSI: gate-rssi

| Parametr | Domyślnie | Zakres | Opis |
|---|---|---|---|
| Kanały | R1 5658, R3 5732, R6 5843, R7 5880 MHz | stałe | skanowane na zmianę, każdy ma własny detektor i własne okrążenia |
| enter | 30 dB | 2–60 | przelot zaczyna się, gdy sygnał osiągnie ten poziom (szum to ok. −2 dB, przesterowanie ok. 54 dB) |
| exit | 25 dB | 1 – (enter − 0,5) | przelot kończy się, gdy sygnał spadnie do tej wartości |
| minlap | 5 s | 1–120 | przeloty szybsze niż tyle od ostatniego okrążenia są odrzucane |
| gain | 30 | stały | wzmocnienie odbiornika |
| UART | D4 i D5, 115200 baud | stały | D4: linia na wynik, poziom sygnału 10 razy/s (`#V`), ustawienia (`#S`); D5: nowe ustawienia (`SET`) |

`enter`, `exit` i `minlap` ustawia się osobno dla każdego kanału na stronie w telefonie (rozdział 9).
Pamięta je ESP WiFi i wysyła do ESP RSSI po każdym włączeniu. Zmiany z konsoli ESP RSSI działają do restartu.

Dioda (GPIO27): świeci = skanuje, szybkie mruganie = zaliczone okrążenie, podwójny błysk = radio
nie wystartowało.

### ESP WiFi: gate-wifi

| Parametr | Wartość | Opis |
|---|---|---|
| Sieć Wi-Fi | `LabTimer`, hasło `labtimer1` | własna sieć ESP WiFi, 2,4 GHz, kanał 6 |
| Strona | http://192.168.4.1 | kanał, ranking, baterie, 2 i 3 okrążenia pod rząd, kalibracja, aparatura, CSV, test |
| Zapis | 4000 zdarzeń w pamięci flash | zostaje po wyłączeniu; wszystkie 4 kanały, także niewybrane |
| Adres backpacka | wykrywany sam | ESP WiFi pyta urządzenia w swojej sieci o `/config` |
| UART | D5 i D4, 115200 baud | D5: wyniki i poziom sygnału z ESP RSSI; D4: ustawienia do niej |
| Przerwa między tekstami | ok. 0,8–3,2 s, zależnie od długości | nowy tekst przerywałby poprzedni |
| Ponawianie | aż backpack wróci do sieci | po 3 odpowiedziach z błędem tekst liczony jako nieudany |
| Kolejka | 16 wiadomości | przy pełnej wypada najstarsza (`dropped`) |

Nazwę i hasło sieci zmienisz w `esp32/gate-wifi/src/main.cpp` (`kSsid`, `kWifiPass`, min. 8 znaków).

**Strona z wynikami.** Do sieci może wejść backpack i 7 telefonów. Każdy telefon wybiera na górze swój
kanał (R1, R3, R6, R7) i go pamięta. Kanał wysyłany na OSD to osobne, wspólne ustawienie: na dole strony
„OSD, test i dane”.
Dla każdej baterii strona liczy najlepsze okrążenie oraz
najlepszą sumę 2 i 3 okrążeń **pod rząd**. „Ranking” to 3 najszybsze okrążenia kanału ze wszystkich
baterii, z najszybszym czasem na górze.

**Usuwanie okrążenia** (bieżąca bateria, przycisk „Usuń”): przelot przestaje się liczyć, a jego czas przechodzi na
następne okrążenie (5, 1, 6 → 5, 7). Ranking, rekordy, CSV i OSD liczą się od nowa. W pliku zostaje jako `M`.

**Nowa bateria** zaczyna numerację okrążeń od 1. Na kanale OSD wykrywana jest sama: dron znika na ponad 3 s i wraca
z wyższym napięciem, co najmniej 4,05 V na ogniwo. Wymaga to **ELRS Lua → Backpack → Telemetry = WiFi**
i włączonej telemetrii w Betaflight; strona pokazuje wtedy napięcie drona. Bez tego, i na
pozostałych kanałach, naciśnij przycisk „Nowa bateria” po zmianie baterii, przed startem. Pierwszy przelot po zmianie to start, nie okrążenie.

### Backpack (lap-text)

| Parametr | Wartość |
|---|---|
| Adres | `POST http://10.0.0.1/text`, pole `t` |
| Długość tekstu | 1–32 znaki ASCII |
| Odpowiedź | `200 ok N`; `400` przy pustym lub błędnym tekście |
| Przesyłanie | tekst dzielony na części po 7 znaków, każda trzymana ok. 300 ms, całość 3 razy |

### Widżet TxtTest

| Parametr | Wartość |
|---|---|
| Pamiętane wiadomości | 20 ostatnich |
| Czcionka | normalna, mała gdy nie mieści się 10 linii |
| OSD | patrz rozdział 4 |

### Skrypt LapT (czarno-białe ekrany)

| Parametr | Wartość |
|---|---|
| Ekran | kanał i numer okrążenia, ostatni czas, najlepszy (Naj), średnia (Sr), stan OSD |
| Praca w tle | tak, ekran nie musi być otwarty |
| OSD | `local OSD = 1` na początku pliku: 0, 1 lub 2 jak w widżecie |

## 7. Format wiadomości

| Wiadomość | Kiedy | Znaczenie |
|---|---|---|
| `R3 READY` | ESP WiFi znalazła backpack, zmiana kanału OSD albo nowa bateria | bramka gotowa na kanale R3 |
| `R3 L1 GO` | pierwszy przelot na kanale R3 | start pierwszego okrążenia |
| `R3 L2 23.41 B22.90` | kolejny przelot | kanał R3, ukończone okrążenie nr 2, czas 23,41 s, najlepszy 22,90 s |
| `R3 L2 7.00 B5.00 A6.00` | po usunięciu okrążenia na stronie | jak wyżej, dodatkowo średnia baterii (`A`); potrzebny widżet v7 albo LapT v2 |
| `R3 L5 1:42.3 B58.10` | okrążenie ≥ 100 s | czas w formacie min:s |

Numer `L` to liczba ukończonych okrążeń: po `R3 L1 GO` pierwszy wynik to `R3 L1 …`.
Dwa drony na różnych kanałach liczą się osobno.

## 8. Konsole USB (opcjonalne)

### ESP RSSI (konsola ramkowa, przez `mp.py`)

Konsola używa ramek (znacznik `A5 5A`, długość, CRC-16), więc zwykły monitor portu jej nie obsłuży.
Narzędzia `mp.py` nie ma w tym repozytorium. Bez niego ESP RSSI działa normalnie, a progi zmienia się
na stronie w telefonie (rozdział 9).

```text
python mp.py --port COMx console
```

| Komenda | Opis |
|---|---|
| `status` | radio, odczyty/s na kanał, dla każdego kanału: poziom, ponad tłem, szczyt, w przelocie, okrążenia |
| `enter DB`, `exit DB`, `minlap S` | progi detektora (do restartu) |
| `clear` | nowa sesja na wszystkich kanałach, wysyła `READY` |
| `pass R3` | udawany przelot na kanale (bez kanału: R1) |
| `restart` | pełny restart |

### ESP WiFi (zwykły monitor, 115200)

```text
pio device monitor -b 115200 --port COMy
```

| Komenda | Opis |
|---|---|
| `status` | liczba linii z ESP RSSI, ostatnia linia, adres backpacka, wysłane / nieudane / odrzucone / czekające, ostatnia odpowiedź backpacka |
| `send TEKST` | wysyła dowolny tekst do backpacka |
| `line R3 L2 23.41 B22.90` | udaje linię z ESP RSSI (wynik się zapisuje) |
| `gate R1 33.5 5` | zapisuje próg (dB) i najkrótsze okrążenie (s) kanału, jak strona |
| `laps R1`, `delete R1 2` | czasy bieżącej baterii (ms), usunięcie okrążenia |
| `pins` | sprawdza przewody: przy dobrym połączeniu D4 = 1 i D5 = 1, reszta 0 |
| `radio NAZWA` | sieć backpacka, do którego bramka może wejść; bez nazwy: żadna |
| `new` / `clear` | nowa bateria / usunięcie wszystkich czasów |

## 9. Kalibracja czułości z telefonu

Krok po kroku: [INSTRUKCJA, rozdział 7](INSTRUKCJA.md#7-kalibracja). Strona mierzy najwyższy sygnał na torze
i w bramce, a próg proponuje w połowie między nimi. Potrzebny jest przewód ESP WiFi D4 → ESP RSSI D5.

Wyższy próg = mniejsza czułość. Bramka liczy jeszcze za daleko → podnieś próg. Gubi przeloty → obniż.
Próg końca przelotu (`exit`) jest zawsze 5 dB niżej. Przeloty w czasie pomiaru nie są okrążeniami,
następny przelot zaczyna liczenie od nowa.

Próg to stały poziom sygnału, więc po zmianie mocy VTX, anteny albo miejsca czujnika zrób kalibrację
od nowa. Gdy oba pomiary są prawie równe albo strona pisze o przesterowaniu (częste na małym torze
w pokoju), ustaw najniższą moc VTX albo odepnij antenę od ESP RSSI: ta płytka tylko odbiera. Anteny ESP WiFi
i drona zostaw.

Najkrótsze okrążenie ustaw poniżej swojego najlepszego czasu: szybsze przeloty są odrzucane.

## 10. Test bez drona

1. Włącz ESP WiFi, potem aparaturę z widżetem (Wi-Fi backpacka włączone).
2. Po chwili na radiu pojawia się np. `R1 READY`.
3. Na stronie http://192.168.4.1 wpisz `TEST` → „Wyślij” (albo konsola ESP WiFi: `send TEST`) → na radiu `TEST`.
4. Okrążenia na niby: konsola ESP WiFi, `line R1 L1 GO`, potem `line R1 L1 12.34 B12.34`. Zapisują się jak
   prawdziwe. Z konsoli ESP RSSI: dwa razy `pass R3` w odstępie ponad 5 s → `R3 L1 GO`, potem `R3 L1 …`.

## 11. Problemy

| Objaw | Co sprawdzić |
|---|---|
| Brak `READY`, strona: „Nie widzę aparatury” | Wi-Fi backpacka włączone? Aparatura wybrana na stronie w części „Aparatura”? Poczekaj ok. 30 s; nazwa sieci i hasło jak w 3.3 |
| `status` ESP WiFi: 0 linii z ESP RSSI | przewód D4→D5 i GND; ESP RSSI ma zasilanie i świeci dioda |
| Widżet: „Czekam na tekst”, ramki 0 | HT Enable = On, HT Start Channel = EdgeTX, Trainer = Master/CRSF, backpack z firmware lap-text |
| Widżet: rosną `bledne` | Trainer musi być Master/CRSF; kanały trenera nie mogą być nadpisywane przez inne źródło |
| ESP WiFi: odpowiedź `404` | backpack ma oryginalny firmware (brak `/text`) |
| Nic na OSD, widżet: „OK, dron przyjal” | element (Craft Name albo Custom Message) włączony w aktywnym profilu OSD i zapisany |
| Widżet: „brak odpowiedzi” / „brak polaczenia z dronem” | dron zasilony i połączony, Telem Ratio 1:4 lub 1:2, telemetria włączona w Betaflight, zamknięte menu ELRS i Betaflight Lua |
| Widżet: „dron odrzucil” | Betaflight starszy niż 4.4 |
| Przeloty nie są liczone | dron na R1/R3/R6/R7? zmniejsz próg (rozdział 9) |
| Jeden przelot liczony kilka razy | zwiększ najkrótsze okrążenie (rozdział 9) |
| Bramka liczy drona, który jest obok | kalibracja (rozdział 9) |
| „Bramka nie potwierdziła ustawień” | przewód ESP WiFi D4 → ESP RSSI D5; komenda `pins` na ESP WiFi |

## 12. Co jest w folderze

| Folder | Co to jest |
|---|---|
| `esp32/gate-rssi/` | **ESP RSSI**: skaner R1/R3/R6/R7, wykrywanie przelotów, czasy, wyjście UART |
| `esp32/gate-wifi/` | **ESP WiFi**: UART → własna sieć Wi-Fi → backpack, strona na telefon |
| `WGRAJ.bat`, `wgrywanie/` | okno do wgrywania obu płytek i backpacka (Windows) |
| `firmware/esp-rssi/`, `firmware/esp-wifi/` | gotowe programy płytek |
| `firmware/ESP32C3_…`, `firmware/ESP8285_…` | gotowe pliki backpacka z `POST /text` (lista aparatur w 3.1) |
| `lua/SCRIPTS/TELEMETRY/LapT.lua` | skrypt EdgeTX: czasy i wysyłanie na OSD dla czarno-białych ekranów (Pocket, Boxer, Zorro, TX12) |
| `lua/WIDGETS/TxtTest/` | widżet EdgeTX: lista wiadomości, wysyłanie na OSD |
| `INSTRUKCJA.md` | krok po kroku: wgrywanie, przewody, ustawienia, kalibracja, latanie |
