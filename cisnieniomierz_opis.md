# Ciśnieniomierz BLE + ESP32-S3 – opis projektu

Płytka z ekranem odbiera wyniki z ciśnieniomierza przez Bluetooth, zapisuje je w pamięci,
pokazuje 10 ostatnich na ekranie (z przewijaniem dotykiem) i udostępnia pełną listę na prostej stronie WWW.

Główny program: **bp_monitor_ekran.ino** (ten plik leży obok tego opisu).

---

## 1. Sprzęt

| Element | Model |
|---|---|
| Płytka | Waveshare ESP32-S3-Touch-LCD-1.47 (ESP32-S3, 16 MB flash, 8 MB PSRAM, ekran 172×320, dotyk, Wi-Fi, BLE) |
| Ciśnieniomierz | Medisana BU 580 connect (Bluetooth, standardowy profil BLE "Blood Pressure", usługa 0x1810) |

Ciśnieniomierz musi mieć **ustawiony zegar** (data i godzina). Zapis wyniku używa daty z ciśnieniomierza.
Po wymianie baterii ustaw ją od nowa.

## 2. Oprogramowanie i ustawienia Arduino IDE

- Arduino IDE 2.x
- Pakiet płytek: **esp32 by Espressif Systems** (u mnie 3.3.12)
- Biblioteki: **GFX Library for Arduino** (z Menedżera bibliotek) oraz **esp_lcd_touch_axs5106l**
  (z paczki przykładów Waveshare, folder `Arduino\libraries` → `Dokumenty\Arduino\libraries`).
  Wersje bibliotek i pakietu esp32 muszą do siebie pasować (patrz "Problemy").
- Menu **Narzędzia**:
  - Płytka: **ESP32S3 Dev Module**
  - USB CDC On Boot: **Enabled**
  - Flash Size: **16MB**
  - PSRAM: **OPI PSRAM**
  - Partition Scheme: **16M Flash (3MB APP/9.9MB FATFS)** (potrzebne do pliku z wynikami i do OTA)
  - Port: COM (USB) albo port sieciowy `cisnieniomierz` (OTA)

## 3. Ustawienia w programie (na początku pliku .ino)

| Nazwa | Znaczenie |
|---|---|
| `WIFI_SSID`, `WIFI_PASS` | nazwa i hasło sieci Wi-Fi 2,4 GHz |
| `OTA_PASS` | hasło do wgrywania programu przez Wi-Fi |
| `HOSTNAME` | nazwa płytki w sieci (domyślnie `cisnieniomierz`) |
| `MAX_STORED` | ile wyników trzymać (domyślnie 20 000; najstarsze wypadają) |
| `DEFAULT_ROTATION` | startowa orientacja ekranu: 1 lub 3 (poziomo) |
| `HIGH_SYS`, `HIGH_DIA`, `LOW_SYS`, `LOW_DIA` | progi dla liter H / L |
| `TOUCH_FLIP_X` | zmień na 1, jeśli dotyk lewo/prawo działa odwrotnie |

**Nie udostępniaj pliku .ino z wpisanymi hasłami** (ani nie wklejaj ich do czatu).

## 4. Jak to działa

1. Płytka stale szuka ciśnieniomierza przez Bluetooth (osobne zadanie, nie blokuje reszty).
2. Włączasz w ciśnieniomierzu Bluetooth i robisz pomiar – płytka łączy się i odbiera wynik.
3. Wynik trafia do pliku w pamięci flash (bez duplikatów) i na ekran.
4. Wyniki można czytać na ekranie albo na stronie WWW.

### Ocena H / N / L
- **H** – skurczowe ≥ 140 lub rozkurczowe ≥ 90
- **L** – skurczowe < 90 lub rozkurczowe < 60
- **N** – wszystko pomiędzy

To uproszczona etykieta pomocnicza, nie diagnoza. Litera jest liczona przy wyświetlaniu (nie jest zapisywana),
więc po zmianie progów zmieni się też ocena starych wyników. W razie niepokojących wyników decyduje lekarz.

## 5. Ekran (poziomo 320×172)

- Trzy linijki u góry: stan Bluetooth, liczba wyników i numer strony; stan Wi-Fi z adresem IP; komunikaty.
- Pod spodem 10 wyników w dwóch kolumnach po 5: data i godzina, numer wyniku (`#123`),
  ciśnienie (skurczowe/rozkurczowe), tętno i kolorowa litera oceny (H czerwona, N zielona, L niebieska).
- Najnowszy wynik ma największy numer. Numer to kolejność zapisu w pamięci (po wyczyszczeniu historii zaczyna się od 1).

### Obsługa
- **Dotyk:** przesunięcie palcem w lewo = starsze wyniki, w prawo = nowsze.
  Dotknięcie prawej trzeciej ekranu = starsze, lewej = nowsze, środka = wróć do najnowszych.
  Po nowym pomiarze lub po minucie bez dotyku lista wraca do najnowszych.
- **Przycisk BOOT:** krótkie naciśnięcie wraca do najnowszych wyników; długie (≥1,5 s) obraca ekran 1 ↔ 3 (płytka restartuje się, wybór jest zapamiętany).
- **Monitor portu** (tylko przez USB, 115200 baud):
  - `t` – dodaj sztuczny wynik (test)
  - `c` – wyczyść całą historię (trzeba wysłać dwa razy w ciągu 5 s)
  - `r` – zapomnij zapamiętany ciśnieniomierz (następne połączenie zapisze nowy)
  - `d` – włącz/wyłącz podgląd współrzędnych dotyku

## 6. Strona WWW

Adres: `http://cisnieniomierz.local/` albo `http://<adres IP z ekranu>/` (urządzenie w tej samej sieci Wi-Fi).
Na części telefonów z Androidem nazwy `.local` nie działają – wtedy użyj numeru IP.

- `/` – ostatnie 100 wyników
- `/?n=500` – ostatnie 500
- `/?all=1` – wszystkie
- `/clear` (od v2.1) – strona z potwierdzeniem wyczyszczenia historii; kasuje dopiero przycisk na stronie

Format (czysty tekst, łatwy do skopiowania, np. do Excela):

```
nr;data_godzina;skurczowe;rozkurczowe;tetno;ocena
123;2026-11-16 21:25;126;085;082;N
```

Strona **nie ma hasła ani szyfrowania** – każdy w Twojej sieci Wi-Fi może ją otworzyć. Nie wystawiaj jej do internetu.

## 7. Zapis danych

Wyniki leżą w pliku `/pomiary.txt` w pamięci FATFS płytki. Każdy wpis ma stałą długość 29 bajtów:
`RRRR-MM-DD GG:MM;SSS;DDD;PPP`. Dzięki temu strona i ekran czytają od końca bez ładowania wszystkiego do pamięci.
Wyniki zostają po odłączeniu zasilania. Zmiana układu pamięci (Partition Scheme) lub formatowanie kasuje plik.

## 8. Wgrywanie programu

- **Przez USB:** port COM, przycisk Wgraj.
- **Przez Wi-Fi (OTA):** wybierz port sieciowy `cisnieniomierz`, kliknij Wgraj, wpisz `OTA_PASS`.
  Na ekranie pojawi się pasek postępu, po wgraniu płytka sama się zrestartuje.
  Pierwsze wgranie programu z obsługą OTA musi być przez kabel.
- Monitor portu szeregowego działa tylko przez USB (nie przez port sieciowy).

## 9. Piny (z przykładów Waveshare)

| Funkcja | GPIO |
|---|---|
| Ekran: DC / CS / SCK / MOSI | 45 / 21 / 38 / 39 |
| Ekran: reset / podświetlenie | 40 / 46 |
| Dotyk: SDA / SCL / RST / INT | 42 / 41 / 47 / 48 |
| Przycisk BOOT | 0 |

## 10. Problemy i rozwiązania

- **Płytka nie pojawia się jako port COM:** użyj kabla USB-C z transmisją danych; przytrzymaj BOOT, podłącz kabel i puść.
- **Błąd kompilacji "at end of input":** plik .ino jest ucięty. Otwórz oryginalny plik przez *Plik → Otwórz* zamiast wklejać go z czatu.
- **Błąd "Reading does not name a type":** struktura `Reading` musi być zdefiniowana przed pierwszą funkcją (w tej wersji już jest).
- **Błąd `spiFrequencyToClockDiv` w bibliotece GFX:** za stara wersja biblioteki dla pakietu esp32 3.3.x.
  Zainstaluj nowszą wersję GFX albo wróć do starszego pakietu esp32.
- **Brak komunikatu o partycji FATFS / wyniki się nie zapisują:** ustaw Partition Scheme 16M Flash (3MB APP/9.9MB FATFS).
- **Strona nie otwiera się:** sieć musi być 2,4 GHz; sprawdź adres IP na ekranie; spróbuj numeru IP zamiast nazwy `.local`.
- **Ciśnieniomierz się nie łączy:** włącz w nim tryb Bluetooth; wyłącz Bluetooth w telefonie z jego aplikacją
  (zwykle łączy się tylko jedno urządzenie); połóż płytkę blisko.
- **Dotyk działa odwrotnie:** `TOUCH_FLIP_X` na 1; podgląd współrzędnych przez `d` w Monitorze portu.
- **Port sieciowy nie pojawia się:** zezwól Arduino IDE w zaporze Windows na sieć prywatną.

## 11. Przywracanie fabrycznego programu

Przed pierwszym wgraniem wykonano kopię całego flasha (16 MB) narzędziem esptool w przeglądarce.
Przywrócenie: to samo narzędzie, adres `0x0`, wybierz plik kopii, **PROGRAM**.
Zachowaj plik kopii z folderu Pobrane.

## 12. Zmiany w v2

- Wyniki z BLE trafiają do kolejki — kilka pomiarów pod rząd nie nadpisze się nawzajem.
- Walidacja wartości i daty; gdy ciśnieniomierz nie wyśle daty albo ma źle ustawiony
  zegar, płytka używa czasu z internetu (NTP, strefa Polski). Obsługiwana jest też
  jednostka kPa i status pomiaru (luźny mankiet, ruch, nieregularne tętno — w Monitorze portu).
- Płytka łączy się tylko z zapamiętanym ciśnieniomierzem (pierwsze połączenie go zapisuje,
  reset poleceniem `r` w Monitorze portu).
- BOOT: krótkie naciśnięcie = najnowsze wyniki, długie = obrót ekranu.
  Czyszczenie historii wymaga dwukrotnego `c`.
- Po przerwie w Wi-Fi płytka sama próbuje się połączyć i odświeża nazwę `.local`.
- Format pliku z wynikami bez zmian — historia z v1 zostaje.

## 13. Możliwe rozszerzenia (nie zrobione)

- Wysyłanie wyników na Telegram lub e-mail
