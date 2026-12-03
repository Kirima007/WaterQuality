// ============================================================
// Test firmware: ดึงไฟให้หนักที่สุด เพื่อทดสอบระบบไฟ (แบต / วงจรชาร์จ / step-up)
// Build: pio run -e Test_Stress -t upload && pio device monitor -b 115200
//
// โหลดที่สร้าง (ปิด/เปิดแต่ละอย่างได้ด้วย build flag ใน platformio.ini):
//   STRESS_SIM  : SIM800L วนสั่ง AT+CFUN=0 → AT+CFUN=1 ให้ "ค้นหา + ลงทะเบียนเครือข่าย" ซ้ำไปเรื่อยๆ
//                 (ช่วงนี้ SIM ส่งที่กำลังสูงสุด → กระแสพีค ~2A ที่ 4V ซึ่งเป็นจังหวะที่เครื่องรีเซตจริง)
//   STRESS_WIFI : WiFi กำลังส่งสูงสุด 19.5 dBm ยิง UDP broadcast รัวๆ (ถ้าต่อ hotspot ไม่ได้จะ scan วนแทน)
//   STRESS_CPU  : 2 core ทำงานเต็ม 240 MHz
//   + LCD backlight เปิดตลอด
//
// ผลที่ดู: LCD/Serial แสดงเวลาทำงาน + สาเหตุการบูตล่าสุด + จำนวนรีเซตผิดปกติ
//   ตัวนับเก็บแยกใน NVS namespace "stress" (ไม่ปนกับ Err ของเฟิร์มแวร์หลัก, ไม่แตะค่า calibrate)
//   กด EN/เปิดสวิตช์ = POWERON (ไม่นับ) | BROWNOUT / INT_WDT / PANIC ฯลฯ = นับ
//
// ⚠ ทดสอบเสร็จต้อง upload เฟิร์มแวร์หลัก (Sensor_3 / Sensor_1) กลับคืน
// ============================================================
#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <WiFiUdp.h>
#include <Preferences.h>
#include <esp_system.h>
#include <LiquidCrystal_I2C.h>
#include "Config.h"   // WIFI_SSID / WIFI_PASS

#ifndef STRESS_SIM
#define STRESS_SIM  1
#endif
#ifndef STRESS_WIFI
#define STRESS_WIFI 1
#endif
#ifndef STRESS_CPU
#define STRESS_CPU  1
#endif

// ---- ขา (T-Call V1.4) ----
#define PIN_SDA         21
#define PIN_SCL         22
#define MODEM_RX        26
#define MODEM_TX        27
#define MODEM_POWER_ON  23
#define MODEM_RST        5
#define MODEM_PWRKEY     4
#define LCD_ADDR      0x27

LiquidCrystal_I2C lcd(LCD_ADDR, 20, 4);
static bool lcdOk = false;

// ---- สถานะที่แสดงผล ----
static volatile const char* simState  = "OFF";
static volatile uint32_t    simCycles = 0;    // รอบค้นหาเครือข่ายทั้งหมด
static volatile uint32_t    simRegOk  = 0;    // รอบที่ลงทะเบียนสำเร็จ
static volatile int         simCsq    = -1;
static volatile const char* wifiState = "OFF";
static volatile uint32_t    wifiKB    = 0;

static esp_reset_reason_t bootReason;
static uint32_t boots = 0, abnormal = 0;

// ============================================================
// Reset log (namespace แยก "stress")
// ============================================================
static const char* rstName(esp_reset_reason_t r) {
    switch (r) {
        case ESP_RST_POWERON:   return "POWERON";
        case ESP_RST_EXT:       return "EXT";
        case ESP_RST_SW:        return "SW";
        case ESP_RST_PANIC:     return "PANIC";
        case ESP_RST_INT_WDT:   return "INT_WDT";
        case ESP_RST_TASK_WDT:  return "TASK_WDT";
        case ESP_RST_WDT:       return "WDT";
        case ESP_RST_DEEPSLEEP: return "DEEPSLP";
        case ESP_RST_BROWNOUT:  return "BROWNOUT";
        default:                return "OTHER";
    }
}

static void logBoot() {
    bootReason = esp_reset_reason();
    bool abn = !(bootReason == ESP_RST_POWERON || bootReason == ESP_RST_EXT ||
                 bootReason == ESP_RST_SW      || bootReason == ESP_RST_DEEPSLEEP);
    Preferences p;
    if (p.begin("stress", false)) {
        boots    = p.getUInt("boots", 0) + 1;
        abnormal = p.getUInt("abn", 0) + (abn ? 1 : 0);
        p.putUInt("boots", boots);
        p.putUInt("abn", abnormal);
        p.end();
    }
    Serial.printf("\n[STRESS] boot reason=%s%s | boots=%lu abnormal=%lu\n",
                  rstName(bootReason), abn ? " <-- ABNORMAL" : "",
                  (unsigned long)boots, (unsigned long)abnormal);
}

// ============================================================
// SIM800L: วนค้นหาเครือข่ายด้วย AT ตรงๆ
// ============================================================
static String at(const char* cmd, uint32_t timeoutMs = 1000) {
    while (Serial1.available()) Serial1.read();
    Serial1.println(cmd);
    String resp;
    uint32_t t0 = millis();
    while (millis() - t0 < timeoutMs) {
        while (Serial1.available()) resp += (char)Serial1.read();
        if (resp.indexOf("OK\r\n") >= 0 || resp.indexOf("ERROR") >= 0) break;
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    return resp;
}

static void readCsq() {
    String r = at("AT+CSQ");
    int i = r.indexOf("+CSQ:");
    if (i >= 0) simCsq = r.substring(i + 5).toInt();
}

static void simTask(void*) {
    pinMode(MODEM_PWRKEY, OUTPUT);
    pinMode(MODEM_RST, OUTPUT);
    pinMode(MODEM_POWER_ON, OUTPUT);
    digitalWrite(MODEM_PWRKEY, LOW);
    digitalWrite(MODEM_RST, HIGH);
    digitalWrite(MODEM_POWER_ON, HIGH);
    simState = "BOOT";
    vTaskDelay(pdMS_TO_TICKS(1000));
    Serial1.begin(9600, SERIAL_8N1, MODEM_RX, MODEM_TX);
    vTaskDelay(pdMS_TO_TICKS(3000));

    bool alive = false;
    for (int i = 0; i < 30 && !alive; i++) {
        alive = at("AT").indexOf("OK") >= 0;
        if (!alive) vTaskDelay(pdMS_TO_TICKS(500));
    }
    if (!alive) {
        simState = "NORESP";
        Serial.println("[SIM] no response to AT");
        vTaskDelete(nullptr);
    }
    at("ATE0");

    for (;;) {
        // เปิดวิทยุ → ค้นหา + ลงทะเบียน (กำลังส่งสูงสุด)
        simState = "SEARCH";
        simCycles++;
        at("AT+CFUN=1", 10000);
        bool reg = false;
        uint32_t t0 = millis();
        while (!reg && millis() - t0 < 90000) {
            String r = at("AT+CREG?");
            reg = (r.indexOf(",1") >= 0 || r.indexOf(",5") >= 0);
            readCsq();
            if (!reg) vTaskDelay(pdMS_TO_TICKS(1000));
        }
        if (reg) {
            simRegOk++;
            simState = "REG";
            Serial.printf("[SIM] registered in %lu ms (cycle %lu, CSQ %d)\n",
                          (unsigned long)(millis() - t0), (unsigned long)simCycles, simCsq);
            vTaskDelay(pdMS_TO_TICKS(5000));
        } else {
            Serial.printf("[SIM] not registered after 90 s (cycle %lu)\n", (unsigned long)simCycles);
        }
        // ปิดวิทยุ แล้ววนใหม่ เพื่อบังคับให้ค้นหาใหม่
        simState = "OFF";
        at("AT+CFUN=0", 10000);
        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}

// ============================================================
// WiFi: กำลังส่งสูงสุด ยิง UDP broadcast รัวๆ
// ============================================================
static void wifiTask(void*) {
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);
    WiFi.setTxPower(WIFI_POWER_19_5dBm);
    WiFi.begin(WIFI_SSID, WIFI_PASS);

    static uint8_t buf[1400];
    memset(buf, 0xA5, sizeof(buf));
    WiFiUDP udp;
    uint32_t bytes = 0, notConnSince = millis();

    for (;;) {
        if (WiFi.status() == WL_CONNECTED) {
            wifiState = "UDP";
            notConnSince = millis();
            for (int i = 0; i < 20; i++) {
                udp.beginPacket(IPAddress(255, 255, 255, 255), 9999);
                udp.write(buf, sizeof(buf));
                udp.endPacket();
                bytes += sizeof(buf);
            }
            wifiKB = bytes / 1024;
            vTaskDelay(1);
        } else if (millis() - notConnSince > 15000) {
            // ต่อ hotspot ไม่ได้ → active scan (ส่ง probe request) วนแทน แล้วลองต่อใหม่
            wifiState = "SCAN";
            WiFi.scanNetworks();
            WiFi.scanDelete();
            WiFi.begin(WIFI_SSID, WIFI_PASS);
            notConnSince = millis() - 10000;   // รอต่อ ~5 วิ ก่อน scan รอบถัดไป
        } else {
            wifiState = "CONN";
            vTaskDelay(pdMS_TO_TICKS(200));
        }
    }
}

// ============================================================
// CPU: วนเต็ม 2 core (priority 0 = เท่า IDLE จึงไม่ทำให้ watchdog ทำงาน)
// ============================================================
static void burnTask(void*) {
    volatile float x = 1.0001f;
    for (;;) {
        for (int i = 0; i < 10000; i++) x = x * 1.0000001f + 0.0000001f;
    }
}

// ============================================================
void setup() {
    Serial.begin(115200);
    setCpuFrequencyMhz(240);
    logBoot();

    Wire.begin(PIN_SDA, PIN_SCL);
    Wire.beginTransmission(LCD_ADDR);
    lcdOk = (Wire.endTransmission() == 0);
    if (lcdOk) { lcd.init(); lcd.backlight(); lcd.clear(); }

#if STRESS_SIM
    xTaskCreatePinnedToCore(simTask, "sim", 4096, nullptr, 2, nullptr, 0);
#else
    pinMode(MODEM_POWER_ON, OUTPUT);
    digitalWrite(MODEM_POWER_ON, LOW);
#endif
#if STRESS_WIFI
    xTaskCreatePinnedToCore(wifiTask, "wifi", 4096, nullptr, 2, nullptr, 0);
#else
    WiFi.mode(WIFI_OFF);
#endif
#if STRESS_CPU
    xTaskCreatePinnedToCore(burnTask, "burn0", 2048, nullptr, 0, nullptr, 0);
    xTaskCreatePinnedToCore(burnTask, "burn1", 2048, nullptr, 0, nullptr, 1);
#endif
}

static void lcdRow(uint8_t row, const char* text) {
    char line[21];
    snprintf(line, sizeof(line), "%-20.20s", text);
    lcd.setCursor(0, row);
    lcd.print(line);
}

void loop() {
    static uint32_t last = 0;
    if (millis() - last < 1000) { delay(20); return; }
    last = millis();

    uint32_t up = millis() / 1000;
    char r0[32], r1[32], r2[32], r3[32];
    snprintf(r0, sizeof(r0), "STRESS up %02lu:%02lu:%02lu",
             (unsigned long)(up / 3600), (unsigned long)(up / 60 % 60), (unsigned long)(up % 60));
    snprintf(r1, sizeof(r1), "Rst:%-8s Err:%lu", rstName(bootReason), (unsigned long)abnormal);
    snprintf(r2, sizeof(r2), "SIM:%-6s %lu/%lu Q%d", (const char*)simState,
             (unsigned long)simRegOk, (unsigned long)simCycles, (int)simCsq);
    snprintf(r3, sizeof(r3), "WiFi:%-4s %luKB", (const char*)wifiState, (unsigned long)wifiKB);

    if (lcdOk) { lcdRow(0, r0); lcdRow(1, r1); lcdRow(2, r2); lcdRow(3, r3); }
    Serial.printf("%s | %s | %s | %s\n", r0, r1, r2, r3);
}
