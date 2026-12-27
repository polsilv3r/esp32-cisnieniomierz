# ESP32 ciśnieniomierz

Mały, samodzielny zbieracz wyników z ciśnieniomierza Bluetooth — bez aplikacji
producenta, bez konta i bez chmury.

## Po co to powstało

Aplikacja producenta ciśnieniomierza jest duża, a potrzebna w zasadzie tylko do
jednego: żeby odczytać wyniki pomiarów i mieć ich historię. Ten projekt robi
dokładnie to i nic więcej:

- płytka ESP32-S3 z ekranem stoi na stałe podłączona do ładowarki i zbiera
  wyniki pomiarów przez Bluetooth,
- na wyświetlaczu widać, czy płytka jest podłączona do sieci (adres IP, stan
  Bluetooth), ostatnie pomiary oraz wstępną ocenę każdego wyniku:
  **H** = za wysoko, **N** = w normie, **L** = za nisko,
- pełna historia pomiarów jest dostępna w sieci lokalnej jako prosty plik CSV,
  który można otworzyć w przeglądarce albo wkleić do arkusza kalkulacyjnego.

Jeśli masz podobny ciśnieniomierz z Bluetooth (standardowy profil BLE
"Blood Pressure") i płytkę ESP32 z ekranem, możesz pobrać projekt i dostosować
go do swojego sprzętu — piny ekranu i dotyku są opisane w instrukcji.

## Sprzęt

| Element | Model |
|---|---|
| Płytka | Waveshare ESP32-S3-Touch-LCD-1.47 (ESP32-S3, 16 MB flash, 8 MB PSRAM, ekran 172×320, dotyk, Wi-Fi, BLE) |
| Ciśnieniomierz | Medisana BU 580 connect (Bluetooth, profil BLE "Blood Pressure", usługa 0x1810) |

Inne ciśnieniomierze z tym samym profilem BLE powinny działać bez zmian w kodzie.

## Wersja v1 — podstawowa

Pierwsza działająca wersja:

- odbiór pomiarów przez Bluetooth (profil Blood Pressure 0x1810/0x2A35),
  bez aplikacji producenta,
- zapis do 20 000 wyników w pamięci flash płytki, bez duplikatów,
  najstarsze wypadają po przekroczeniu limitu,
- ekran: 10 ostatnich wyników w dwóch kolumnach, przewijanie dotykiem,
  kolorowa ocena H/N/L, adres IP i stan Bluetooth/Wi-Fi w nagłówku,
- strona WWW w sieci lokalnej z listą wyników jako CSV
  (`/` — ostatnie 100, `/?n=500`, `/?all=1` — wszystkie),
- aktualizacja programu przez Wi-Fi (ArduinoOTA, z hasłem),
- przycisk BOOT obraca ekran o 180°, polecenia testowe w Monitorze portu.

## Wersja v2 — poprawki niezawodności

Ta sama funkcjonalność i wygląd co v1, bez zmian w oszczędzaniu energii
(ekran i skanowanie Bluetooth działają jak wcześniej). Format pliku
z wynikami bez zmian, więc historia z v1 zostaje. Poprawione:

- **Kolejka wyników Bluetooth** — kilka pomiarów wysłanych pod rząd nie
  nadpisze się nawzajem przed zapisem.
- **Walidacja daty i zapasowy czas z internetu (NTP)** — gdy ciśnieniomierz
  ma źle ustawiony zegar (np. po wymianie baterii) albo nie wyśle daty,
  płytka używa czasu z NTP (strefa Polski, ze zmianą czasu). Koniec
  z wpisami `0000-00-00`.
- **Walidacja wartości** — wyniki poza zakresem są odrzucane, a specjalne
  wartości formatu SFLOAT (brak danej) nie zapiszą się jako 999.
- **Jednostka kPa** — jeśli ciśnieniomierz jest przestawiony na kPa,
  wartości są przeliczane na mmHg.
- **Status pomiaru** — luźny mankiet, ruch ciała, nieregularne tętno
  i zła pozycja są zgłaszane w Monitorze portu.
- **Zapamiętany ciśnieniomierz** — płytka łączy się tylko z pierwszym
  zapamiętanym urządzeniem, a nie z każdym ogłaszającym profil ciśnienia
  (reset poleceniem `r` w Monitorze portu).
- **Przycisk BOOT** — krótkie naciśnięcie wraca do najnowszych wyników,
  długie (≥1,5 s) obraca ekran; przypadkowe dotknięcie nie restartuje płytki.
- **Czyszczenie historii** wymaga dwukrotnego wysłania `c`
  w Monitorze portu (ochrona przed pomyłką).
- **Wi-Fi** — po przerwie w sieci płytka sama próbuje się połączyć
  i odświeża nazwę `cisnieniomierz.local` po zmianie adresu IP.
- **Mniej otwierania pliku** z wynikami przy zapisie i rysowaniu listy
  (szybciej, mniej zużycia pamięci flash).

## Wersja v2.1

- **Czyszczenie historii przez stronę WWW** — adres `/clear` pokazuje stronę
  z potwierdzeniem, dopiero przycisk kasuje wszystkie wyniki. Przypadkowe
  wejście na adres niczego nie usuwa. Strona nie ma hasła, więc każdy
  w sieci lokalnej może ją otworzyć.

## Jak uruchomić

- Program: [`bp_monitor_ekran.ino`](bp_monitor_ekran.ino)
- Pełna instrukcja (sprzęt, ustawienia Arduino IDE, biblioteki, obsługa,
  strona WWW, wgrywanie przez USB i OTA, typowe problemy):
  [`cisnieniomierz_opis.md`](cisnieniomierz_opis.md)

Przed wgraniem wpisz w programie własną nazwę i hasło Wi-Fi oraz hasło OTA
(w repozytorium są tylko placeholdery). Strona WWW nie ma hasła — działa
tylko w sieci lokalnej, nie wystawiaj jej do internetu.

Ocena H/N/L to uproszczona etykieta pomocnicza (H: ≥140/90, L: <90/60),
nie diagnoza. W razie niepokojących wyników decyduje lekarz.
