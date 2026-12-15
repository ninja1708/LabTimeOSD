# LabTimeOSD

Stoper okrążeń FPV: bramka z dwóch płytek XIAO ESP32-C5 mierzy czas okrążenia drona i wysyła
wynik na ekran aparatury RadioMaster TX16S (EdgeTX, wbudowany ELRS) oraz na OSD drona (Betaflight).

> [!WARNING]
> **Projekt w trakcie. Bramka nie była jeszcze testowana na płytkach.**
> Firmware ESP A (`gate-rssi`) i ESP B (`gate-wifi`) kompiluje się, ale nie był jeszcze wgrany ani
> sprawdzony na prawdziwych XIAO ESP32-C5 z dronem. Progi detektora, połączenie UART i wysyłka do
> backpacka mogą wymagać poprawek. Na sprzęcie działa na razie tylko ścieżka komputer (Flask) →
> backpack → ekran aparatury.

```text
dron (VTX analog)
   │ 5,8 GHz
   ▼
ESP A  gate-rssi  ── skanuje R1 R3 R6 R7, wykrywa przeloty, liczy czasy
   │ UART: "R3 L2 23.41 B22.90"
   ▼
ESP B  gate-wifi  ── łączy się z Wi-Fi backpacka, POST http://10.0.0.1/text
   │ Wi-Fi
   ▼
backpack ELRS (firmware lap-text) ──> moduł ELRS ──> wejścia trenera EdgeTX
   ▼
widżet TxtTest (lista wiadomości) ──(opcja SendOSD)──> OSD Betaflight, element „Nazwa modelu”
```

**Stan testów:**

| Co | Stan |
|---|---|
| Tekst z komputera (Flask) → backpack → ekran aparatury | sprawdzone na sprzęcie |
| ESP A + ESP B (bramka z dwóch płytek) | zbudowane, **niesprawdzone na sprzęcie** |
| Wysyłanie tekstu z TxtTest na OSD (SendOSD) | **niesprawdzone na sprzęcie** |

**Informacje:**

- `esp32/gate-rssi` odbiera 5,8 GHz wbudowanym radiem ESP32-C5, bez modułu RX5808. Folder ma cały
  potrzebny kod i buduje się samodzielnie.
- Backpack ELRS potrzebuje zmienionego firmware z dodatkiem `POST /text`. Gotowe pliki są w
  `firmware/`; źródła (fork ExpressLRS Backpack, gałąź `lap-text`) nie są częścią tego repozytorium.
- Działa tylko z **analogowym** VTX na kanałach Raceband R1, R3, R6, R7.
- Licencja: CC BY-NC-SA 4.0, tylko użytek niekomercyjny (szczegóły w [LICENSE](LICENSE)).

---

## 1. Potrzebny sprzęt

- 2× Seeed Studio XIAO ESP32-C5 (ESP A i ESP B), np. [Amazon.pl](https://www.amazon.pl/dp/B0HHR52N6C).
  Musi to być wersja **C5**: tylko ona ma radio 5 GHz, którym ESP A odbiera sygnał drona.
- RadioMaster TX16S (MK3) z EdgeTX i wbudowanym modułem ELRS (backpack ESP8285).
- Dron z Betaflight, odbiornikiem ELRS i **analogowym** VTX na jednym z kanałów R1, R3, R6, R7.
- Kabel USB-C do wgrywania i zasilania, 2–3 przewody.

## 2. Połączenie płytek

| ESP A (gate-rssi) | ESP B (gate-wifi) | Uwagi |
|---|---|---|
| D4 (GPIO23, TX) | D5 (GPIO24, RX) | wyniki, 115200 baud, 3,3 V |
| GND | GND | obowiązkowo |
| 5V | 5V | tylko gdy obie płytki zasila jeden kabel USB |

Nie używaj D6/D7 (UART0, logi startowe).

## 3. Wgrywanie

Polecenia `pio` uruchamiaj w PowerShell lub cmd (nie w Git Bash) z głównego folderu tego
repozytorium. `COMx` to port płytki (Menedżer urządzeń).

### 3.1 Backpack (aparatura)

Backpack musi mieć firmware z dodatkiem `/text` (gałąź `lap-text`). Oryginalny go nie ma.

- **Przez stronę backpacka:** włącz Wi-Fi backpacka (ELRS Lua → WiFi Connectivity → Enable Backpack
  WiFi), połącz się z jego siecią, otwórz http://10.0.0.1 → Update → wybierz
  `firmware/ESP8285_TX_Backpack_text.bin`.
- **Albo przez ExpressLRS Configurator** (gdy masz źródła backpacka z gałęzią `lap-text`): zakładka
  Backpack → Local → ścieżka do folderu backpacka → cel „RadioMaster TX16S Internal 2.4GHz TX”.

Powrót do oryginału: ExpressLRS Configurator, oficjalne wydanie Backpacka.

### 3.2 ESP A i ESP B

```text
pio run -d esp32/gate-rssi -e xiaoc5 -t upload --upload-port COMx
pio run -d esp32/gate-wifi -t upload --upload-port COMy
```

Obie płytki działają od razu po włączeniu: nie trzeba niczego ustawiać ani zapisywać.

### 3.3 Widżet na kartę SD

Skopiuj folder `lua/WIDGETS` na kartę SD aparatury. Wyjdzie `/WIDGETS/TxtTest/main.lua`.

## 4. Ustawienia aparatury (EdgeTX)

1. **ELRS Lua → Backpack:**
   - **HT Enable = On**
   - **HT Start Channel = EdgeTX**
2. **ELRS Lua → Telem Ratio:** dowolna wartość **oprócz Off** (np. Std). Potrzebne tylko do OSD.
3. **Model → Trainer:** tryb **Master/CRSF**.
4. **Ekran główny:** długie przytrzymanie → dodaj widżet **TxtTest**. Najlepiej na cały ekran
   (mieści się wtedy co najmniej 10 linii).
5. **Opcje widżetu:**

| Opcja | Wartość | Opis |
|---|---|---|
| SendOSD | 0 / 1 | 1: każda nowa wiadomość (pierwsze 16 znaków) idzie też na OSD drona |

**Obsługa widżetu:** najnowsza wiadomość na dole, zielona. Długie ENTER albo dotknięcie ekranu czyści
listę. Na dole pasek diagnostyczny: liczba odebranych wiadomości, sekundy od ostatniej, liczba ramek
dobrych i błędnych, surowe wartości trn5–15.

## 5. Ustawienia Betaflight (OSD)

1. Betaflight Configurator → zakładka **OSD**.
2. Włącz element **„Nazwa modelu”** (po angielsku *Craft Name*): pierwszy kwadracik = profil OSD 1.
   To nie jest „Nazwa pilota”.
3. Ustaw go na podglądzie, kliknij **Zapisz**.

Port MSP nie jest potrzebny: tekst przychodzi przez odbiornik ELRS (Serial RX, CRSF).
Element mieści **16 znaków**: `R3 L2 23.41 B22.90` (18 znaków) zostanie ucięty do `R3 L2 23.41 B22.`.

## 6. Parametry

### ESP A: gate-rssi

| Parametr | Domyślnie | Zakres | Opis |
|---|---|---|---|
| Kanały | R1 5658, R3 5732, R6 5843, R7 5880 MHz | stałe | skanowane na zmianę, każdy ma własny detektor i własne okrążenia |
| enter | 10 dB | 2–40 | przelot zaczyna się, gdy sygnał jest tyle ponad tłem |
| exit | 5 dB | 1 – (enter − 0,5) | przelot kończy się, gdy sygnał spadnie do tej wartości |
| minlap | 5 s | 1–120 | przeloty szybsze niż tyle od ostatniego okrążenia są odrzucane |
| gain | 30 | stały | wzmocnienie odbiornika |
| UART | D4, 115200 baud | stały | jedna linia tekstu na wynik |

Zmiany `enter`, `exit`, `minlap` z konsoli działają do restartu. Na stałe zmienia się je w
`esp32/gate-rssi/src/main.cpp` (zmienne `enterDb`, `exitDb`, `minLapS`).

Dioda (GPIO27): świeci = skanuje, szybkie mruganie = zaliczone okrążenie, podwójny błysk = radio
nie wystartowało.

### ESP B: gate-wifi

| Parametr | Wartość | Opis |
|---|---|---|
| Sieć Wi-Fi | `ExpressLRS TX Backpack CD0CBD` | sieć backpacka tej aparatury |
| Hasło | `expresslrs` | domyślne hasło ELRS |
| Adres backpacka | `10.0.0.1` | wysyłka `POST /text` |
| UART | D5, 115200 baud | wejście z ESP A |
| Ponawianie | 3 próby, limit czasu 1,5 s | potem wiadomość liczona jako nieudana |
| Kolejka | 16 wiadomości | nadmiar liczony jako `dropped` |

Inna aparatura (inna nazwa sieci): zmień `kSsid`, `kWifiPass`, `kHost` w
`esp32/gate-wifi/src/main.cpp` i wgraj ponownie.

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
| SendOSD | patrz rozdział 4 |

## 7. Format wiadomości

| Wiadomość | Kiedy | Znaczenie |
|---|---|---|
| `READY` | ESP B połączyła się z Wi-Fi | bramka gotowa |
| `R3 L1 GO` | pierwszy przelot na kanale R3 | start pierwszego okrążenia |
| `R3 L2 23.41 B22.90` | kolejny przelot | kanał R3, ukończone okrążenie nr 2, czas 23,41 s, najlepszy 22,90 s |
| `R3 L5 1:42.3 B58.10` | okrążenie ≥ 100 s | czas w formacie min:s |

Numer `L` to liczba ukończonych okrążeń: po `R3 L1 GO` pierwszy wynik to `R3 L1 …`.
Dwa drony na różnych kanałach liczą się osobno.

## 8. Konsole USB (opcjonalne)

### ESP A (konsola ramkowa, przez `mp.py`)

Konsola używa ramek (znacznik `A5 5A`, długość, CRC-16), więc zwykły monitor portu jej nie obsłuży.
Narzędzia `mp.py` nie ma w tym repozytorium. Bez niego ESP A i tak działa normalnie, tylko nie da się
zmieniać progów w locie.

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

### ESP B (zwykły monitor, 115200)

```text
pio device monitor -b 115200 --port COMy
```

| Komenda | Opis |
|---|---|
| `status` | liczba linii z ESP A, ostatnia linia, stan Wi-Fi, wysłane / nieudane / odrzucone, ostatnia odpowiedź backpacka |
| `send TEKST` | wysyła dowolny tekst do backpacka |

## 9. Strojenie progów

1. Włącz drona na stole kilka metrów od bramki, wpisz `status` na ESP A: zapamiętaj „over floor”
   jego kanału.
2. Przeleć przez bramkę i znowu `status`: „peak since last status” to szczyt przelotu.
3. `enter` ustaw mniej więcej w połowie szczytu, `exit` o 3–5 dB niżej.
4. Liczba `rejected: too soon` rośnie, gdy jeden przelot liczy się kilka razy → zwiększ `minlap`
   albo `exit`. Brak przelotów → zmniejsz `enter`.
5. Dobre wartości wpisz na stałe w `gate-rssi/src/main.cpp`.

## 10. Test bez drona

1. Aparatura z widżetem włączona, Wi-Fi backpacka włączone.
2. ESP B: po chwili na radiu pojawia się `READY`.
3. ESP B: `send TEST` → na radiu `TEST`.
4. ESP A: dwa razy `pass R3` → `R3 L1 GO`, potem `R3 L1 …`.

### Strona testowa (Flask)

Wysyłanie dowolnego tekstu z komputera:

1. Komputer połącz z siecią `ExpressLRS TX Backpack CD0CBD` (hasło `expresslrs`).
2. ```text
   cd flask
   pip install -r requirements.txt     (tylko za pierwszym razem)
   python app.py                       ->  http://127.0.0.1:5000
   ```
3. Wpisz tekst (do 32 znaków) → „Wyślij”. Backpack odpowiada `ok N`.

Opcje: `--backpack ADRES` (domyślnie 10.0.0.1), `--host 0.0.0.0` (dostęp z innych urządzeń),
`--port N` (domyślnie 5000). ESP B i Flask mogą wysyłać jednocześnie.

## 11. Problemy

| Objaw | Co sprawdzić |
|---|---|
| Brak `READY` | Wi-Fi backpacka włączone? `status` na ESP B: „NOT connected” → nazwa sieci / hasło |
| `status` ESP B: 0 linii z ESP A | przewód D4→D5 i GND; ESP A ma zasilanie i świeci dioda |
| Widżet: „Czekam na tekst”, ramki 0 | HT Enable = On, HT Start Channel = EdgeTX, Trainer = Master/CRSF, backpack z firmware lap-text |
| Widżet: rosną `bledne` | Trainer musi być Master/CRSF; kanały trenera nie mogą być nadpisywane przez inne źródło |
| ESP B: odpowiedź `404` | backpack ma oryginalny firmware (brak `/text`) |
| Nic na OSD | SendOSD = 1, Telem Ratio ≠ Off, element „Nazwa modelu” włączony w aktywnym profilu OSD |
| Przeloty nie są liczone | dron na R1/R3/R6/R7? `status` na ESP A; zmniejsz `enter` |
| Jeden przelot liczony kilka razy | zwiększ `minlap` / `exit` |

### Backpack w sieci domowej

Backpack może łączyć się z istniejącą siecią (strona backpacka → sieć domowa, albo pola Wi-Fi w
ExpressLRS Configuratorze). Gdy przez 30 s nie połączy się, wraca do własnej sieci. W sieci domowej
nie ma już adresu 10.0.0.1: dostaje adres z routera (strona: http://elrs_txbp.local). Wtedy:
Flask uruchamiasz z `--backpack ADRES`, a ESP B wymaga zmiany `kSsid`, `kWifiPass`, `kHost`
(najprościej przypisać backpackowi stały adres w routerze).

## 12. Co jest w folderze

| Folder | Co to jest |
|---|---|
| `esp32/gate-rssi/` | **ESP A**: skaner R1/R3/R6/R7, wykrywanie przelotów, czasy, wyjście UART |
| `esp32/gate-wifi/` | **ESP B**: UART → Wi-Fi → backpack |
| `firmware/` | gotowe pliki backpacka z `POST /text`: `ESP8285_…` (TX16S), `ESP32C3_…` |
| `lua/WIDGETS/TxtTest/` | widżet EdgeTX: lista wiadomości, opcja SendOSD |
| `flask/` | strona testowa na komputer |

