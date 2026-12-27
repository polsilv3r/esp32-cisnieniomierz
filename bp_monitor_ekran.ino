#include <Arduino_GFX_Library.h>
#include <BLEDevice.h>
#include <BLEUtils.h>
#include <BLEScan.h>
#include <BLEAdvertisedDevice.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <ArduinoOTA.h>
#include <FFat.h>
#include <Preferences.h>
#include <Wire.h>
#include "esp_lcd_touch_axs5106l.h"
#include <math.h>
#include <time.h>

#define FW_VERSION "v2.1"

// ================= USTAWIENIA =================
const char* WIFI_SSID = "WPISZ_NAZWE_SIECI";   // siec 2,4 GHz
const char* WIFI_PASS = "WPISZ_HASLO";
const char* OTA_PASS  = "WPISZ_HASLO_OTA";    // haslo do wgrywania programu przez Wi-Fi (wymysl wlasne)
const char* HOSTNAME  = "cisnieniomierz";      // adres: http://cisnieniomierz.local

#define MAX_STORED 20000        // ile wynikow maksymalnie trzymac (najstarsze wypadaja)
#define BOOT_PIN 0
// ==============================================

// Pojedynczy wynik pomiaru (musi byc zdefiniowany przed pierwsza funkcja)
struct Reading {
  uint16_t year;
  uint8_t month, day, hour, minute, second;
  uint16_t sys, dia, pulse;
};

// ---------- ekran (ustawienia z przykladu Waveshare) ----------
// Domyslna orientacja: 1 lub 3 (poziomo, 3 = obrocone o 180 st.).
// Przycisk BOOT przelacza je w trakcie pracy i zapamietuje wybor.
#define DEFAULT_ROTATION 1
#define GFX_BL 46
#define LCD_RST 40

Arduino_DataBus *bus = new Arduino_ESP32SPI(45 /* DC */, 21 /* CS */, 38 /* SCK */, 39 /* MOSI */);

Arduino_GFX *gfx = new Arduino_ST7789(
  bus, 40 /* RST */, 0 /* rotation */, false /* IPS */,
  172 /* width */, 320 /* height */,
  34 /*col_offset1*/, 0 /*uint8_t row_offset1*/,
  34 /*col_offset2*/, 0 /*row_offset2*/);

// kolory RGB565
#define C_BLACK  0x0000
#define C_WHITE  0xFFFF
#define C_RED    0xF800
#define C_GREEN  0x07E0
#define C_CYAN   0x07FF
#define C_YELLOW 0xFFE0
#define C_GRAY   0x8410
#define C_LBLUE  0x551F

// uklad ekranu (poziomo 320 x 172): naglowek (3 linie) + lista 10 wynikow w 2 kolumnach po 5
#define SCR_W  320
#define SCR_H  172
#define COLS   2
#define ROWS   5
#define ROW_H  27
#define LIST_Y     34
#define SHOWN      (COLS * ROWS)
#define COL_W      (SCR_W / COLS)
#define LINE_CHARS ((SCR_W - 4) / 6)   // ile znakow (czcionka 6 px) miesci sie w linii naglowka

// piny dotyku (z przykladu Waveshare 03_lvgl_arduino_v8)
#define Touch_I2C_SDA 42
#define Touch_I2C_SCL 41
#define Touch_RST     47
#define Touch_INT     48
#define TOUCH_FLIP_X  0     // jesli dotyk lewa/prawa strona dziala odwrotnie, zmien na 1

int curPage = 0;                  // numer strony listy: 0 = najnowsze wyniki
unsigned long lastTouchMs = 0;    // kiedy ostatnio dotknieto ekranu
bool touchDebug = false;          // w Monitorze portu: d = wypisuj wspolrzedne dotyku

uint8_t rotation = DEFAULT_ROTATION;   // aktualna orientacja (1 lub 3)
Preferences prefs;                     // pamiec ustawien (zapamietuje orientacje)

void lcd_reg_init(void) {
  static const uint8_t init_operations[] = {
    BEGIN_WRITE,
    WRITE_COMMAND_8, 0x11,  // 2: Out of sleep mode, no args, w/delay
    END_WRITE,
    DELAY, 120,

    BEGIN_WRITE,
    WRITE_C8_D16, 0xDF, 0x98, 0x53,
    WRITE_C8_D8, 0xB2, 0x23,

    WRITE_COMMAND_8, 0xB7,
    WRITE_BYTES, 4,
    0x00, 0x47, 0x00, 0x6F,

    WRITE_COMMAND_8, 0xBB,
    WRITE_BYTES, 6,
    0x1C, 0x1A, 0x55, 0x73, 0x63, 0xF0,

    WRITE_C8_D16, 0xC0, 0x44, 0xA4,
    WRITE_C8_D8, 0xC1, 0x16,

    WRITE_COMMAND_8, 0xC3,
    WRITE_BYTES, 8,
    0x7D, 0x07, 0x14, 0x06, 0xCF, 0x71, 0x72, 0x77,

    WRITE_COMMAND_8, 0xC4,
    WRITE_BYTES, 12,
    0x00, 0x00, 0xA0, 0x79, 0x0B, 0x0A, 0x16, 0x79, 0x0B, 0x0A, 0x16, 0x82,

    WRITE_COMMAND_8, 0xC8,
    WRITE_BYTES, 32,
    0x3F, 0x32, 0x29, 0x29, 0x27, 0x2B, 0x27, 0x28, 0x28, 0x26, 0x25, 0x17, 0x12, 0x0D, 0x04, 0x00, 0x3F, 0x32, 0x29, 0x29, 0x27, 0x2B, 0x27, 0x28, 0x28, 0x26, 0x25, 0x17, 0x12, 0x0D, 0x04, 0x00,

    WRITE_COMMAND_8, 0xD0,
    WRITE_BYTES, 5,
    0x04, 0x06, 0x6B, 0x0F, 0x00,

    WRITE_C8_D16, 0xD7, 0x00, 0x30,
    WRITE_C8_D8, 0xE6, 0x14,
    WRITE_C8_D8, 0xDE, 0x01,

    WRITE_COMMAND_8, 0xB7,
    WRITE_BYTES, 5,
    0x03, 0x13, 0xEF, 0x35, 0x35,

    WRITE_COMMAND_8, 0xC1,
    WRITE_BYTES, 3,
    0x14, 0x15, 0xC0,

    WRITE_C8_D16, 0xC2, 0x06, 0x3A,
    WRITE_C8_D16, 0xC4, 0x72, 0x12,
    WRITE_C8_D8, 0xBE, 0x00,
    WRITE_C8_D8, 0xDE, 0x02,

    WRITE_COMMAND_8, 0xE5,
    WRITE_BYTES, 3,
    0x00, 0x02, 0x00,

    WRITE_COMMAND_8, 0xE5,
    WRITE_BYTES, 3,
    0x01, 0x02, 0x00,

    WRITE_C8_D8, 0xDE, 0x00,
    WRITE_C8_D8, 0x35, 0x00,
    WRITE_C8_D8, 0x3A, 0x05,

    WRITE_COMMAND_8, 0x2A,
    WRITE_BYTES, 4,
    0x00, 0x22, 0x00, 0xCD,

    WRITE_COMMAND_8, 0x2B,
    WRITE_BYTES, 4,
    0x00, 0x00, 0x01, 0x3F,

    WRITE_C8_D8, 0xDE, 0x02,

    WRITE_COMMAND_8, 0xE5,
    WRITE_BYTES, 3,
    0x00, 0x02, 0x00,

    WRITE_C8_D8, 0xDE, 0x00,
    WRITE_C8_D8, 0x36, 0x00,
    WRITE_COMMAND_8, 0x21,
    END_WRITE,

    DELAY, 10,

    BEGIN_WRITE,
    WRITE_COMMAND_8, 0x29,  // 5: Main screen turn on, no args, w/delay
    END_WRITE
  };
  bus->batchOperation(init_operations, sizeof(init_operations));
}

void initDisplay() {
  pinMode(LCD_RST, OUTPUT);
  digitalWrite(LCD_RST, 0);
  delay(10);
  digitalWrite(LCD_RST, 1);

  if (!gfx->begin()) {
    Serial.println("gfx->begin() failed!");
  }
  lcd_reg_init();
  gfx->setRotation(rotation);
  gfx->fillScreen(C_BLACK);

  pinMode(GFX_BL, OUTPUT);
  digitalWrite(GFX_BL, HIGH);

  gfx->setTextSize(2);
  gfx->setTextColor(C_WHITE, C_BLACK);
  gfx->setCursor((SCR_W - 8 * 12) / 2, (SCR_H - 16) / 2);   // 8 znakow x 12 px, wysokosc 16 px
  gfx->print("Start...");
}

void initTouch() {
  Wire.begin(Touch_I2C_SDA, Touch_I2C_SCL);
  bsp_touch_init(&Wire, Touch_RST, Touch_INT, gfx->getRotation(), gfx->width(), gfx->height());
}

// ---------- dane i zapis ----------
#define REC_LEN 29              // stala dlugosc jednego wpisu w pliku (bajty)
const char* FILE_PATH = "/pomiary.txt";
const char* TMP_PATH  = "/tmp.txt";

static BLEUUID bpService((uint16_t)0x1810);
static BLEUUID bpMeasurement((uint16_t)0x2A35);

// Kolejka wynikow z BLE do loop(): kilka wynikow pod rzad nie nadpisze sie nawzajem
QueueHandle_t readingQueue = nullptr;
volatile uint32_t droppedReadings = 0;

BLEScan* scan;
BLEClient* client = nullptr;
BLEAdvertisedDevice* target = nullptr;
bool found = false;
bool wasConnected = false;

bool fsOk = false;
WebServer server(80);
bool webStarted = false;

// --- przycisk BOOT (tryb testowy) ---
bool btnDown = false;
bool longHandled = false;
unsigned long btnSince = 0;
uint16_t fakeCounter = 0;

// --- stan do wyswietlania na ekranie ---
const char* btState = "start";
uint32_t cachedCount = 0;
bool listDirty = true;
char msgText[32] = "";
uint16_t msgColor = C_GRAY;
unsigned long msgUntil = 0;

void setMsg(const char* t, uint16_t color) {
  strncpy(msgText, t, sizeof(msgText) - 1);
  msgText[sizeof(msgText) - 1] = 0;
  msgColor = color;
  msgUntil = millis() + 6000;
}

// ---------- BLE: format liczb SFLOAT ----------
float sfloat(uint16_t raw) {
  int16_t mant = raw & 0x0FFF;
  if (mant >= 0x0800) mant -= 0x1000;
  int8_t ex = raw >> 12;
  if (ex >= 0x08) ex -= 0x10;
  return mant * powf(10.0f, ex);
}

// SFLOAT: wartosci specjalne (NaN, NRes, +inf, -inf) oznaczaja brak danej
bool sfloatValid(uint16_t raw) {
  uint16_t mant = raw & 0x0FFF;
  return !(mant == 0x07FF || mant == 0x0800 || mant == 0x07FE || mant == 0x0802);
}

bool validTimestamp(const Reading& r) {
  return r.year >= 2024 && r.year <= 2100 &&
         r.month >= 1 && r.month <= 12 && r.day >= 1 && r.day <= 31 &&
         r.hour <= 23 && r.minute <= 59 && r.second <= 60;
}

// Zapasowy czas z NTP, gdy cisnieniomierz nie wyslal daty albo ma zle ustawiony zegar
bool fillFromNtp(Reading& r) {
  struct tm tmv;
  if (!getLocalTime(&tmv, 0)) return false;
  if (tmv.tm_year + 1900 < 2024) return false;
  r.year = tmv.tm_year + 1900;
  r.month = tmv.tm_mon + 1;
  r.day = tmv.tm_mday;
  r.hour = tmv.tm_hour;
  r.minute = tmv.tm_min;
  r.second = tmv.tm_sec;
  return true;
}

// Wywolywane przez BLE - tylko parsuje i wrzuca do kolejki, zapis robi loop()
void onData(BLERemoteCharacteristic* c, uint8_t* d, size_t len, bool isNotify) {
  if (len < 7) return;
  uint8_t flags = d[0];
  uint16_t rawSys = d[1] | (d[2] << 8);
  uint16_t rawDia = d[3] | (d[4] << 8);
  if (!sfloatValid(rawSys) || !sfloatValid(rawDia)) return;
  float sys = sfloat(rawSys);
  float dia = sfloat(rawDia);
  if (flags & 0x01) {           // jednostka kPa zamiast mmHg
    sys *= 7.50062f;
    dia *= 7.50062f;
  }
  Reading r = {};
  r.sys = (uint16_t)roundf(sys);
  r.dia = (uint16_t)roundf(dia);
  if (r.sys < 40 || r.sys > 300 || r.dia < 20 || r.dia > 200 || r.dia >= r.sys) {
    Serial.printf("Odrzucony wynik poza zakresem: %u/%u\n", r.sys, r.dia);
    return;
  }
  size_t i = 7;
  if ((flags & 0x02) && len >= i + 7) {
    r.year = d[i] | (d[i + 1] << 8);
    r.month = d[i + 2];
    r.day = d[i + 3];
    r.hour = d[i + 4];
    r.minute = d[i + 5];
    r.second = d[i + 6];
    i += 7;
  }
  if ((flags & 0x04) && len >= i + 2) {
    uint16_t rawPulse = d[i] | (d[i + 1] << 8);
    if (sfloatValid(rawPulse)) r.pulse = (uint16_t)roundf(sfloat(rawPulse));
    if (r.pulse > 250) r.pulse = 0;
    i += 2;
  }
  if (flags & 0x08) i += 1;     // User ID - pomijamy
  if ((flags & 0x10) && len >= i + 2) {
    uint16_t status = d[i] | (d[i + 1] << 8);
    if (status & 0x0001) Serial.println("Status: ruch ciala podczas pomiaru");
    if (status & 0x0002) Serial.println("Status: mankiet za luzno");
    if (status & 0x0004) Serial.println("Status: nieregularne tetno");
    if (status & 0x0008) Serial.println("Status: tetno poza zakresem");
    if (status & 0x0010) Serial.println("Status: zla pozycja ciala");
  }
  if (!validTimestamp(r)) fillFromNtp(r);   // bez daty z urzadzenia: czas z NTP, jesli jest
  if (readingQueue && xQueueSend(readingQueue, &r, 0) != pdTRUE) droppedReadings++;
}

// ---------- zapis w pliku ----------
// Jeden wpis = stala dlugosc 29 bajtow:  RRRR-MM-DD GG:MM;SSS;DDD;PPP\n
void formatRecord(const Reading& r, char* out) {   // out: min. REC_LEN+1 bajtow
  unsigned y = r.year > 9999 ? 9999 : r.year;
  unsigned s = r.sys > 999 ? 999 : r.sys;
  unsigned d = r.dia > 999 ? 999 : r.dia;
  unsigned p = r.pulse > 999 ? 999 : r.pulse;
  snprintf(out, REC_LEN + 1, "%04u-%02u-%02u %02u:%02u;%03u;%03u;%03u\n",
           y, (unsigned)r.month % 100, (unsigned)r.day % 100,
           (unsigned)r.hour % 100, (unsigned)r.minute % 100, s, d, p);
}

uint32_t recordCount() {
  if (!fsOk) return 0;
  File f = FFat.open(FILE_PATH, "r");
  if (!f) return 0;
  uint32_t n = (uint32_t)(f.size() / REC_LEN);
  f.close();
  return n;
}

// fromNewest = 0 to najnowszy wpis
bool readRecord(uint32_t fromNewest, char* out) {   // out: min. REC_LEN+1 bajtow
  if (!fsOk) return false;
  File f = FFat.open(FILE_PATH, "r");
  if (!f) return false;
  uint32_t total = (uint32_t)(f.size() / REC_LEN);
  if (fromNewest >= total) { f.close(); return false; }
  f.seek((size_t)(total - 1 - fromNewest) * REC_LEN);
  size_t got = f.read((uint8_t*)out, REC_LEN);
  f.close();
  out[REC_LEN] = 0;
  return got == REC_LEN;
}

// Zostawia tylko 'keep' najnowszych wpisow (i naprawia ewentualne ucieta koncowke)
void rewriteKeep(uint32_t keep) {
  File src = FFat.open(FILE_PATH, "r");
  if (!src) return;
  uint32_t total = (uint32_t)(src.size() / REC_LEN);
  if (keep > total) keep = total;
  uint32_t skip = total - keep;
  src.seek((size_t)skip * REC_LEN);
  File dst = FFat.open(TMP_PATH, "w");
  if (!dst) { src.close(); return; }
  size_t remaining = (size_t)keep * REC_LEN;
  uint8_t buf[512];
  while (remaining > 0) {
    size_t chunk = remaining > sizeof(buf) ? sizeof(buf) : remaining;
    size_t got = src.read(buf, chunk);
    if (got == 0) break;
    dst.write(buf, got);
    remaining -= got;
  }
  src.close();
  dst.close();
  FFat.remove(FILE_PATH);
  FFat.rename(TMP_PATH, FILE_PATH);
}

bool addReading(const Reading& r) {
  if (!fsOk) return false;
  char line[REC_LEN + 1];
  formatRecord(r, line);

  // odrzuc duplikat: ostatnie 20 wpisow czytane jednym otwarciem pliku
  uint32_t total = recordCount();
  if (total > 0) {
    File f = FFat.open(FILE_PATH, "r");
    if (f) {
      uint32_t check = total < 20 ? total : 20;
      f.seek((size_t)(total - check) * REC_LEN);
      char buf[20 * REC_LEN];
      size_t got = f.read((uint8_t*)buf, (size_t)check * REC_LEN);
      f.close();
      for (size_t off = 0; off + REC_LEN <= got; off += REC_LEN) {
        if (memcmp(buf + off, line, REC_LEN) == 0) return false;
      }
    }
  }

  File f = FFat.open(FILE_PATH, "a");
  if (!f) return false;
  size_t written = f.write((const uint8_t*)line, REC_LEN);
  f.close();
  if (written != REC_LEN) return false;

  if (total + 1 > MAX_STORED) rewriteKeep(MAX_STORED - 1000);  // usun 1000 najstarszych
  return true;
}

void clearHistory() {
  if (fsOk) FFat.remove(FILE_PATH);
  listDirty = true;
  curPage = 0;
  setMsg("[TEST] pamiec wyczyszczona", C_YELLOW);
  Serial.println("[TEST] Historia wyczyszczona.");
}

// ---------- ocena wyniku: H = wysokie, N = w normie, L = niskie ----------
// Progi mozna zmienic. Litera nie jest zapisywana - liczy sie z wartosci przy wyswietlaniu,
// wiec po zmianie progow zmieni sie ocena takze starych wynikow.
#define HIGH_SYS 140   // H, gdy skurczowe >= 140 lub rozkurczowe >= 90
#define HIGH_DIA 90
#define LOW_SYS  90    // L, gdy skurczowe < 90 lub rozkurczowe < 60
#define LOW_DIA  60

char bpClass(unsigned sys, unsigned dia) {
  if (sys >= HIGH_SYS || dia >= HIGH_DIA) return 'H';
  if (sys < LOW_SYS || dia < LOW_DIA) return 'L';
  return 'N';
}

// rec to wpis w formacie RRRR-MM-DD GG:MM;SSS;DDD;PPP
char classOfRecord(const char* rec) {
  unsigned s = 0, d = 0;
  sscanf(rec + 17, "%3u;%3u", &s, &d);
  return bpClass(s, d);
}

uint16_t classColor(char c) {
  if (c == 'H') return C_RED;
  if (c == 'L') return C_LBLUE;
  return C_GREEN;
}

void printLast(uint32_t n) {
  uint32_t total = recordCount();
  Serial.printf("===== WYNIKI W PAMIECI: %u (ostatnie %u) =====\n", (unsigned)total, (unsigned)n);
  char line[REC_LEN + 1];
  for (uint32_t i = 0; i < n && i < total; i++) {
    if (readRecord(i, line)) {
      line[REC_LEN - 1] = 0;  // bez znaku nowej linii
      Serial.printf("%s;%c\n", line, classOfRecord(line));
      delay(5);
    }
  }
  Serial.println("===========================");
}

// ---------- ekran: naglowek i lista ----------
String lastL1, lastL2, lastL3;
uint16_t lastC3 = 0;

void drawLine(int y, const String& text, uint16_t color) {
  // tekst wysrodkowany w linii; reszta dopelniona spacjami (zamazuje stary tekst bez migania)
  char buf[64];
  int len = (int)text.length();
  if (len > LINE_CHARS) len = LINE_CHARS;
  int left = (LINE_CHARS - len) / 2;
  memset(buf, ' ', LINE_CHARS);
  buf[LINE_CHARS] = 0;
  memcpy(buf + left, text.c_str(), len);
  gfx->setTextSize(1);
  gfx->setTextColor(color, C_BLACK);
  gfx->setCursor((SCR_W - LINE_CHARS * 6) / 2, y);
  gfx->print(buf);
}

void updateHeader() {
  char b[48];
  uint32_t pages = cachedCount ? (cachedCount + SHOWN - 1) / SHOWN : 1;
  snprintf(b, sizeof(b), "BT:%-9s Wyniki:%u  Str %d/%u", btState, (unsigned)cachedCount, curPage + 1, (unsigned)pages);
  String l1 = b;

  bool wifiOk = (WiFi.status() == WL_CONNECTED);
  String l2 = wifiOk ? ("WiFi: " + WiFi.localIP().toString()) : String("WiFi: laczenie...");

  String l3 = "";
  uint16_t c3 = C_GRAY;
  if (!fsOk) {
    l3 = "BLAD: brak partycji FATFS";
    c3 = C_RED;
  } else if (msgText[0] && millis() < msgUntil) {
    l3 = msgText;
    c3 = msgColor;
  } else if (wifiOk) {
    l3 = String(HOSTNAME) + ".local";
  }

  if (l1 != lastL1) { drawLine(1, l1, C_WHITE); lastL1 = l1; }
  if (l2 != lastL2) { drawLine(12, l2, wifiOk ? C_CYAN : C_YELLOW); lastL2 = l2; }
  if (l3 != lastL3 || c3 != lastC3) { drawLine(23, l3, c3); lastL3 = l3; lastC3 = c3; }
}

void drawList() {
  cachedCount = recordCount();
  uint32_t lastPage = cachedCount ? (cachedCount - 1) / SHOWN : 0;
  if ((uint32_t)curPage > lastPage) curPage = (int)lastPage;
  gfx->fillRect(0, LIST_Y, SCR_W, SCR_H - LIST_Y, C_BLACK);

  if (cachedCount == 0) {
    gfx->setTextSize(2);
    gfx->setTextColor(C_GRAY, C_BLACK);
    gfx->setCursor((SCR_W - 12 * 12) / 2, LIST_Y + (SCR_H - LIST_Y - 16) / 2);   // 12 znakow x 12 px, wysokosc 16 px
    gfx->print("Brak wynikow");
    return;
  }

  char line[REC_LEN + 1];
  char buf[24];
  uint32_t start = (uint32_t)curPage * SHOWN;
  File listFile = FFat.open(FILE_PATH, "r");
  for (uint32_t i = 0; i < SHOWN && start + i < cachedCount; i++) {
    bool ok = false;
    if (listFile) {
      listFile.seek((size_t)(cachedCount - 1 - (start + i)) * REC_LEN);
      ok = listFile.read((uint8_t*)line, REC_LEN) == REC_LEN;
      line[REC_LEN] = 0;
    }
    if (!ok) continue;
    unsigned y, mo, d, h, mi, s, di, p;
    if (sscanf(line, "%4u-%2u-%2u %2u:%2u;%3u;%3u;%3u", &y, &mo, &d, &h, &mi, &s, &di, &p) != 8) continue;
    char c = bpClass(s, di);
    int x0 = (int)(i / ROWS) * COL_W;
    int y0 = LIST_Y + (int)(i % ROWS) * ROW_H;

    // data i godzina (mala czcionka)
    gfx->setTextSize(1);
    gfx->setTextColor(C_GRAY, C_BLACK);
    gfx->setCursor(x0 + 4, y0 + 1);
    snprintf(buf, sizeof(buf), "%02u.%02u.%04u %02u:%02u", d, mo, y, h, mi);
    gfx->print(buf);

    // numer wyniku (kolejnosc zapisu: najnowszy ma najwiekszy numer), wyrownany do prawej
    snprintf(buf, sizeof(buf), "#%u", (unsigned)(cachedCount - (start + i)));
    gfx->setCursor(x0 + COL_W - 6 - (int)strlen(buf) * 6, y0 + 1);
    gfx->print(buf);

    // cisnienie (skurczowe/rozkurczowe)
    gfx->setTextSize(2);
    gfx->setTextColor(C_WHITE, C_BLACK);
    gfx->setCursor(x0 + 4, y0 + 10);
    snprintf(buf, sizeof(buf), "%u/%u", s, di);
    gfx->print(buf);

    // tetno
    gfx->setTextColor(C_CYAN, C_BLACK);
    gfx->setCursor(x0 + 92, y0 + 10);
    snprintf(buf, sizeof(buf), "%u", p);
    gfx->print(buf);

    // litera oceny
    gfx->setTextColor(classColor(c), C_BLACK);
    gfx->setCursor(x0 + 138, y0 + 10);
    gfx->print(c);

    gfx->drawFastHLine(x0, y0 + ROW_H - 1, COL_W - 1, 0x2104);
    if (COLS > 1 && x0 > 0) gfx->drawFastVLine(x0 - 1, LIST_Y, ROWS * ROW_H, 0x2104);
  }
  if (listFile) listFile.close();
}

// ---------- tryb testowy: przycisk BOOT ----------
void addFakeReading() {
  Reading r = {};
  r.year = 2026;
  r.month = 11;
  r.day = 16;
  r.hour = 8 + (fakeCounter / 60) % 12;
  r.minute = fakeCounter % 60;
  r.sys = random(110, 150);
  r.dia = random(70, 95);
  r.pulse = random(60, 90);
  fakeCounter += 7;
  if (addReading(r)) {
    Serial.println("[TEST] Dodano sztuczny wynik.");
    listDirty = true;
    curPage = 0;
    setMsg("[TEST] sztuczny wynik", C_YELLOW);
  }
  printLast(5);
}

// ---------- ekran postepu wgrywania programu przez Wi-Fi (OTA) ----------
int otaLastPct = -1;

void otaScreen(unsigned pct) {
  if ((int)pct == otaLastPct) return;
  if (otaLastPct < 0) {
    gfx->fillScreen(C_BLACK);
    gfx->drawRect(20, SCR_H / 2, SCR_W - 40, 18, C_WHITE);   // obrys paska
  }
  otaLastPct = (int)pct;

  char buf[32];
  snprintf(buf, sizeof(buf), "Aktualizacja: %3u%%", pct);    // stala dlugosc (18 znakow)
  gfx->setTextSize(2);
  gfx->setTextColor(C_WHITE, C_BLACK);
  gfx->setCursor((SCR_W - 18 * 12) / 2, SCR_H / 2 - 28);
  gfx->print(buf);

  int w = (SCR_W - 44) * (int)pct / 100;
  gfx->fillRect(22, SCR_H / 2 + 2, w, 14, C_GREEN);
}

void otaRestoreScreen() {
  otaLastPct = -1;
  gfx->fillScreen(C_BLACK);
  lastL1 = "";
  lastL2 = "";
  lastL3 = "";
  lastC3 = 0;
  listDirty = true;
}

void flipRotation() {
  rotation = (rotation == 1) ? 3 : 1;
  prefs.putUChar("rot", rotation);
  Serial.printf("Orientacja: %u - restart...\n", rotation);
  gfx->fillScreen(C_BLACK);
  delay(150);
  ESP.restart();   // po restarcie ekran i dotyk startuja od razu z nowa orientacja
}

// ---------- przewijanie dotykiem ----------
uint32_t pageCount() {
  return cachedCount ? (cachedCount + SHOWN - 1) / SHOWN : 1;
}

void setPage(int p) {
  if (p < 0) p = 0;
  int last = (int)pageCount() - 1;
  if (p > last) p = last;
  if (p != curPage) {
    curPage = p;
    listDirty = true;
  }
}

bool touchIsDown = false;
int touchX0 = 0, touchY0 = 0, touchXL = 0, touchYL = 0;
unsigned long touchDownAt = 0;

// Gesty: przesuniecie palcem w lewo = starsze wyniki, w prawo = nowsze.
// Dotkniecie: prawa trzecia ekranu = starsze, lewa = nowsze, srodek = wroc do najnowszych.
void handleTouch() {
  static unsigned long lastPoll = 0;
  unsigned long now = millis();
  if (now - lastPoll < 20) return;
  lastPoll = now;

  touch_data_t td;
  bsp_touch_read();
  bool pressed = bsp_touch_get_coordinates(&td);

  if (pressed) {
    int x = td.coords[0].x;
    int y = td.coords[0].y;
    if (TOUCH_FLIP_X) x = SCR_W - 1 - x;
    if (!touchIsDown) {
      touchIsDown = true;
      touchX0 = x;
      touchY0 = y;
      touchDownAt = now;
      if (touchDebug) Serial.printf("Dotyk start: x=%d y=%d\n", x, y);
    }
    touchXL = x;
    touchYL = y;
    lastTouchMs = now;
  } else if (touchIsDown) {
    touchIsDown = false;
    int dx = touchXL - touchX0;
    int dy = touchYL - touchY0;
    unsigned long dur = now - touchDownAt;
    if (touchDebug) Serial.printf("Dotyk koniec: x=%d y=%d dx=%d dy=%d czas=%lu ms\n", touchXL, touchYL, dx, dy, dur);

    if (abs(dx) > 40 && abs(dx) > abs(dy)) {          // przesuniecie
      if (dx < 0) setPage(curPage + 1);                 // palec w lewo -> starsze
      else        setPage(curPage - 1);                 // palec w prawo -> nowsze
    } else if (dur < 800) {                             // dotkniecie
      if (touchXL > (SCR_W * 2) / 3)      setPage(curPage + 1);
      else if (touchXL < SCR_W / 3)       setPage(curPage - 1);
      else                                setPage(0);
    }
  }
}

// BOOT: dlugie nacisniecie (>=1,5 s) = obroc ekran (1 <-> 3, z restartem);
// krotkie = wroc do najnowszych wynikow. Dzieki temu przypadkowe dotkniecie nie restartuje plytki.
void handleButton() {
  bool down = (digitalRead(BOOT_PIN) == LOW);
  unsigned long now = millis();

  if (down && !btnDown) {
    btnDown = true;
    btnSince = now;
    return;
  }
  if (!down && btnDown) {
    btnDown = false;
    unsigned long held = now - btnSince;
    if (held >= 1500) flipRotation();
    else if (held > 50) setPage(0);
  }
}

// Polecenia z Monitora portu: t = sztuczny wynik (test), c = wyczysc cala historie, d = podglad dotyku
unsigned long clearArmUntil = 0;

void handleSerial() {
  while (Serial.available()) {
    char ch = Serial.read();
    if (ch == 't') {
      addFakeReading();
    } else if (ch == 'c') {
      if (millis() < clearArmUntil) {          // drugie 'c' w ciagu 5 s kasuje historie
        clearArmUntil = 0;
        clearHistory();
        printLast(5);
      } else {
        clearArmUntil = millis() + 5000;
        Serial.println("Na pewno wyczyscic historie? Wyslij 'c' jeszcze raz w ciagu 5 s.");
      }
    } else if (ch == 'r') {
      prefs.remove("bp_mac");
      Serial.println("Zapomniano zapamietany cisnieniomierz; nastepne polaczenie zapisze nowy.");
    } else if (ch == 'd') {
      touchDebug = !touchDebug;
      Serial.printf("Podglad wspolrzednych dotyku: %s\n", touchDebug ? "wlaczony" : "wylaczony");
    }
  }
}

// ---------- strona WWW (czysty tekst, latwy do skopiowania) ----------
// Adresy:  /            ostatnie 100 wynikow
//          /?n=500      ostatnie 500
//          /?all=1      wszystkie
void handleRoot() {
  File f;
  uint32_t total = 0;
  if (fsOk) {
    f = FFat.open(FILE_PATH, "r");
    if (f) total = (uint32_t)(f.size() / REC_LEN);
  }
  uint32_t n = 100;
  if (server.hasArg("n")) { long v = server.arg("n").toInt(); n = v > 0 ? (uint32_t)v : 0; }
  if (server.hasArg("all")) n = total;
  if (n > total) n = total;

  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "text/plain; charset=utf-8", "");
  server.sendContent("nr;data_godzina;skurczowe;rozkurczowe;tetno;ocena\n");

  char rec[REC_LEN + 1];
  String chunk;
  chunk.reserve(900);
  for (uint32_t i = 0; i < n; i++) {
    f.seek((size_t)(total - 1 - i) * REC_LEN);
    if (f.read((uint8_t*)rec, REC_LEN) != REC_LEN) continue;
    rec[REC_LEN - 1] = 0;          // bez znaku nowej linii
    chunk += String((unsigned long)(total - i));   // numer wyniku
    chunk += ';';
    chunk += rec;
    chunk += ';';
    chunk += classOfRecord(rec);
    chunk += '\n';
    if ((i % 20) == 19) {          // wysylaj porcjami po 20 wpisow
      server.sendContent(chunk);
      chunk = "";
    }
  }
  if (chunk.length() > 0) server.sendContent(chunk);
  if (f) f.close();
  server.sendContent("");
}

// ---------- czyszczenie historii przez WWW (v2.1) ----------
// GET /clear pokazuje strone z potwierdzeniem, dopiero POST kasuje historie,
// zeby przypadkowe wejscie na adres niczego nie usunelo.
void handleClearConfirm() {
  String html = "<!DOCTYPE html><html lang=\"pl\"><head><meta charset=\"utf-8\">"
    "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">"
    "<title>Wyczysc historie</title></head><body style=\"font-family:sans-serif\">"
    "<h2>Wyczyscic historie pomiarow?</h2>"
    "<p>Usunie to wszystkie zapisane wyniki z plytki. Operacji nie da sie cofnac.</p>"
    "<form method=\"POST\" action=\"/clear\">"
    "<button type=\"submit\" style=\"font-size:1.2em;padding:0.5em 1em\">Tak, wyczysc</button>"
    "</form><p><a href=\"/\">Anuluj, wroc do listy wynikow</a></p>"
    "</body></html>";
  server.send(200, "text/html; charset=utf-8", html);
}

void handleClearDo() {
  clearHistory();
  String html = "<!DOCTYPE html><html lang=\"pl\"><head><meta charset=\"utf-8\">"
    "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">"
    "<title>Historia wyczyszczona</title></head><body style=\"font-family:sans-serif\">"
    "<h2>Historia wyczyszczona.</h2>"
    "<p><a href=\"/\">Wroc do listy wynikow</a></p>"
    "</body></html>";
  server.send(200, "text/html; charset=utf-8", html);
}

bool wifiWasConnected = false;
unsigned long wifiDownSince = 0;

void handleWifi() {
  bool connected = (WiFi.status() == WL_CONNECTED);
  if (!connected) {
    if (wifiWasConnected) { wifiWasConnected = false; wifiDownSince = millis(); }
    else if (wifiDownSince && millis() - wifiDownSince > 30000) {
      wifiDownSince = millis();
      WiFi.reconnect();
    }
  } else if (!wifiWasConnected) {
    wifiWasConnected = true;
    wifiDownSince = 0;
    configTzTime("CET-1CEST,M3.5.0,M10.5.0/3", "pool.ntp.org", "time.google.com");  // czas PL z zmiana czasu
    if (webStarted) { MDNS.end(); MDNS.begin(HOSTNAME); }       // odswiez mDNS po zmianie IP
  }
  if (connected && !webStarted) {
    server.on("/", handleRoot);
    server.on("/clear", HTTP_GET, handleClearConfirm);
    server.on("/clear", HTTP_POST, handleClearDo);
    server.begin();
    MDNS.begin(HOSTNAME);

    ArduinoOTA.setHostname(HOSTNAME);
    ArduinoOTA.setPassword(OTA_PASS);
    ArduinoOTA.onStart([]() { otaLastPct = -1; otaScreen(0); });
    ArduinoOTA.onProgress([](unsigned int done, unsigned int total) { otaScreen(total ? (done * 100ULL / total) : 0); });
    ArduinoOTA.onError([](ota_error_t err) { otaRestoreScreen(); setMsg("Blad aktualizacji OTA", C_RED); });
    ArduinoOTA.begin();

    webStarted = true;
    Serial.printf("Wi-Fi OK. Strona: http://%s/  oraz http://%s.local/\n",
                  WiFi.localIP().toString().c_str(), HOSTNAME);
  }
  if (webStarted) {
    server.handleClient();
    ArduinoOTA.handle();
  }
}

// ---------- BLE: szukanie i laczenie ----------
class MyCallbacks : public BLEAdvertisedDeviceCallbacks {
  void onResult(BLEAdvertisedDevice d) {
    if (d.haveServiceUUID() && d.isAdvertisingService(bpService)) {
      // laczymy sie tylko z zapamietanym cisnieniomierzem (pierwsze polaczenie go zapisuje;
      // reset przez 'r' w Monitorze portu)
      String knownMac = prefs.getString("bp_mac", "");
      String mac = d.getAddress().toString().c_str();
      if (knownMac.length() && knownMac != mac) return;
      if (!knownMac.length()) prefs.putString("bp_mac", mac);
      Serial.printf("Znaleziono: %s (%s)\n", d.getName().c_str(), d.getAddress().toString().c_str());
      if (target) delete target;
      target = new BLEAdvertisedDevice(d);
      found = true;
      BLEDevice::getScan()->stop();
    }
  }
};

bool connectToDevice() {
  btState = "lacze";
  if (!client) client = BLEDevice::createClient();
  Serial.println("Lacze...");
  if (!client->connect(target)) {
    Serial.println("Nie udalo sie polaczyc");
    btState = "szukam";
    return false;
  }
  BLERemoteService* svc = client->getService(bpService);
  if (!svc) { client->disconnect(); btState = "szukam"; return false; }
  BLERemoteCharacteristic* ch = svc->getCharacteristic(bpMeasurement);
  if (!ch) { client->disconnect(); btState = "szukam"; return false; }

  if (ch->canIndicate())    ch->registerForNotify(onData, false);
  else if (ch->canNotify()) ch->registerForNotify(onData, true);
  else { client->disconnect(); btState = "szukam"; return false; }

  Serial.println("Polaczono, czekam na dane...");
  btState = "polaczony";
  setMsg("Polaczono - czekam na wynik", C_CYAN);
  return true;
}

// ---------- setup / loop ----------
void setup() {
  Serial.begin(115200);
  delay(500);
  pinMode(BOOT_PIN, INPUT_PULLUP);

  prefs.begin("ui", false);
  rotation = prefs.getUChar("rot", DEFAULT_ROTATION);
  if (rotation != 1 && rotation != 3) rotation = DEFAULT_ROTATION;

  initDisplay();
  initTouch();
  delay(800);

  Serial.printf("Start... wersja %s\n", FW_VERSION);
  fsOk = FFat.begin(true);   // przy pierwszym uruchomieniu formatuje pamiec (kilka sekund)
  if (!fsOk) {
    Serial.println("BLAD: brak partycji FATFS. Ustaw Narzedzia -> Partition Scheme: 16M Flash (3MB APP/9.9MB FATFS)");
  } else {
    File f = FFat.open(FILE_PATH, "r");
    if (f) {
      size_t sz = f.size();
      f.close();
      if (sz % REC_LEN) rewriteKeep((uint32_t)(sz / REC_LEN));        // napraw ucieta koncowke
      else if (sz / REC_LEN > MAX_STORED) rewriteKeep(MAX_STORED);    // przytnij do limitu
    }
    printLast(5);
  }
  Serial.println("BOOT: krotko = obroc ekran. Monitor portu: t = sztuczny wynik, c = wyczysc historie");

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS);

  readingQueue = xQueueCreate(10, sizeof(Reading));
  BLEDevice::init("");
  scan = BLEDevice::getScan();
  scan->setAdvertisedDeviceCallbacks(new MyCallbacks());
  scan->setActiveScan(true);

  btState = "szukam";
  listDirty = true;

  // Bluetooth dziala w osobnym zadaniu, zeby skanowanie nie blokowalo dotyku, ekranu i strony WWW
  xTaskCreate(bleTask, "ble", 8192, NULL, 1, NULL);
}

// Zadanie Bluetooth: szuka cisnieniomierza, laczy sie i odbiera wyniki
void bleTask(void* param) {
  for (;;) {
    if (client && client->isConnected()) {
      wasConnected = true;
      btState = "polaczony";
      vTaskDelay(pdMS_TO_TICKS(50));
      continue;
    }

    if (wasConnected) {  // wlasnie sie rozlaczyl
      wasConnected = false;
      found = false;
      btState = "szukam";
      Serial.println("Rozlaczono. Czekam na nastepny pomiar...");
    }

    if (!found) {
      btState = "szukam";
      scan->start(1, false);   // skan 1 s (blokuje tylko to zadanie)
      scan->clearResults();
      continue;
    }

    if (!connectToDevice()) {
      found = false;
      vTaskDelay(pdMS_TO_TICKS(500));
    } else {
      wasConnected = true;
    }
  }
}

void loop() {
  handleButton();
  handleSerial();
  handleWifi();
  handleTouch();

  // nowe wyniki z ciśnieniomierza (kolejka: obslugujemy wszystkie, nic sie nie nadpisuje)
  Reading r;
  while (readingQueue && xQueueReceive(readingQueue, &r, 0) == pdTRUE) {
    if (addReading(r)) {
      Serial.println("Zapisano nowy wynik.");
      listDirty = true;
      curPage = 0;
      setMsg("Zapisano nowy wynik", C_GREEN);
    } else {
      Serial.println("Ten wynik juz jest w pamieci (albo brak pamieci plikow).");
      setMsg("Wynik juz zapisany", C_YELLOW);
    }
    printLast(5);
  }

  // po minucie bez dotyku wroc do najnowszych wynikow
  if (curPage > 0 && millis() - lastTouchMs > 60000) {
    curPage = 0;
    listDirty = true;
  }

  if (listDirty) {
    listDirty = false;
    drawList();
  }
  updateHeader();

  delay(10);
}
