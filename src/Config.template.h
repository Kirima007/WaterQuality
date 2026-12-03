#pragma once

// --- การตั้งค่า Pins ---
#define ENC_CLK 32
#define ENC_DT 33
#define ENC_SW 14
#define BUZZER 2
#define ONE_WIRE 18
#define GPS_RX 19
#define GPS_TX 25


#if SENSOR_COUNT == 1
    #define RGB_R 9
    #define RGB_G 13
    #define RGB_B 12
#else
    #define RGB_R 13
    #define RGB_G 12
    #define RGB_B 15
#endif

#define STARTUP_DELAY_MS 2000   // หน้า startup แสดงกี่ ms (เปลี่ยนเป็น 3000 = 3 วินาที)

#define SIM_APN         "internet"        // APN ของซิม: ทุกค่าย (AIS/True/dtac/NT) ใช้ "internet" — user/pass เลือกตามค่ายที่หน้า Network Status
#define HTTP_HOST       "xxx.xxx.xxx.xxx" // โฮสต์ปลายทาง
#define HTTP_PORT       80                // พอร์ต
#define HTTP_PATH       "/api/data"     // endpoint
#define HTTP_PATH_CALIB_SALINITY "/api/calibrate/salinity"
#define HTTP_PATH_CALIB_PH       "/api/calibrate/ph"
#define HTTP_PATH_CALIB_O2       "/api/calibrate/o2"
#define HTTP_PATH_OTA_VERSION    "/api/fw/version.json" // Path สำหรับเช็คอัปเดต OTA
#define DEVICE_ID       99           
#define FW_VERSION  "V1.5A"     // Version ของเฟิร์มแวร์


#define WIFI_SSID "wifi_ssid"    // ชื่อ Hotspot ที่ให้ผู้ใช้ตั้งตาม
#define WIFI_PASS "wifi_password"        // รหัสผ่าน Hotspot


#define NET_MODE_SIM  0             // โหมด 0 คือใช้ SIM800L
#define NET_MODE_WIFI 1             // โหมด 1 คือใช้ Wi-Fi