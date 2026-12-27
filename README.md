# ESP32 ciśnieniomierz

Zbieracz wyników z ciśnieniomierza BLE (Medisana BU 580 connect) na płytce
Waveshare ESP32-S3-Touch-LCD-1.47: odbiera pomiary przez Bluetooth (profil
Blood Pressure 0x1810), zapisuje je w pamięci flash, pokazuje 10 ostatnich
na ekranie z przewijaniem dotykiem i udostępnia listę jako CSV na stronie WWW
w sieci lokalnej. Aktualizacja programu przez Wi-Fi (ArduinoOTA).

- Program: [`bp_monitor_ekran.ino`](bp_monitor_ekran.ino)
- Pełna instrukcja (sprzęt, ustawienia Arduino IDE, obsługa, problemy):
  [`cisnieniomierz_opis.md`](cisnieniomierz_opis.md)

Przed wgraniem wpisz w programie własną nazwę i hasło Wi-Fi oraz hasło OTA
(w repozytorium są tylko placeholdery). Strona WWW nie ma hasła — działa
tylko w sieci lokalnej, nie wystawiaj jej do internetu.
