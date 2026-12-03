#pragma once
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include "shared.h"
#include "NVSManager.h"
#include "Config.h"

// ==========================================
// ตั้งค่า Server
// ==========================================


// SIM800L Pins (T-Call V1.4 built-in)
#define MODEM_RX        26
#define MODEM_TX        27
#define MODEM_POWER_ON  23
#define MODEM_RST        5
#define MODEM_PWRKEY     4


class SimTask {
public:
    static void taskEntry(void* param);
    static bool isConnected();  // SIM/GPRS ต่ออยู่ไหม
    static int  getSignalQuality();
    static void requestSend(uint8_t sensorIndex = 0); // เรียกจาก StateMachine เมื่ออยากส่งข้อมูล
    static void requestSendCalib(uint8_t sensorIndex = 0); // เรียกจาก StateMachine เมื่ออยากส่งข้อมูลการปรับค่า

    // ค่ายมือถือ (SIM_OP_* ใน NVSManager.h)
    static const char* operatorName(uint8_t op);   // "AUTO", "AIS", "TRUE", "DTAC", "NT"
    static uint8_t     getDetectedOperator();      // ค่ายที่อ่านได้จาก IMSI (SIM_OP_AUTO = ยังไม่รู้)
    static void        requestReconnect();         // ตัด GPRS แล้วต่อใหม่ด้วย user/pass ของค่ายที่เลือก

private:
    static volatile uint8_t _detectedOp;
    static volatile bool    _reconnectRequested;
    static volatile bool _connected;
    static volatile bool _sendRequested;
    static volatile bool _sendCalibRequested;
    static volatile uint8_t _reqSensorIdx;
    static volatile uint8_t _reqCalibIdx;
    static volatile int  _signalQuality;
    
    

    // สร้าง JSON payload
    static String _buildJson(const SensorData& sensor, const GPSData& gps);
    static String _buildCalibJson();
};