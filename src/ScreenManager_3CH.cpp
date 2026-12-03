#include "ScreenManager.h"
#include "SimTask.h"
#include "SensorMath.h"
#include "ResetLog.h"

#if SENSOR_COUNT == 3

static uint32_t lastGpsValidTime = 0;

// พิมพ์ข้อความเต็มแถว: ตัดที่ 20 ตัว + เติมช่องว่างให้ครบ (กันข้อความล้นไปแถวอื่น และกันตัวอักษรเก่าค้าง)
static void _printRow(LiquidCrystal_I2C& lcd, uint8_t row, const char* text) {
    char line[21];
    snprintf(line, sizeof(line), "%-20.20s", text);
    lcd.setCursor(0, row);
    lcd.print(line);
}

// ==========================================
// Constructor
// ==========================================
ScreenManager::ScreenManager(LiquidCrystal_I2C& lcd, StateMachine& sm)
    : _lcd(lcd), _sm(sm) {}

void ScreenManager::begin() {
    // เช็คก่อนว่ามีจอต่ออยู่ไหม ถ้าไม่มีจะไม่ init (กัน log error) แล้วให้ task ลองหาใหม่เอง
    _lcdOk = _probeLcd();
    _lcdLastProbe = millis();
    if (_lcdOk) {
        _lcd.init();
        _lcd.backlight();
        _lcd.clear();
    }
}

// ==========================================
// FreeRTOS Task Entry Point
// ==========================================
void ScreenManager::taskEntry(void* param) {
    ScreenManager* self = static_cast<ScreenManager*>(param);

    for (;;) {
        self->_updateData();

        // ไม่ได้ต่อจอ → ข้ามการวาดทั้งหมด ไม่เขียน I2C
        if (!self->_lcdReady()) {
            vTaskDelay(pdMS_TO_TICKS(DISPLAY_TASK_DELAY_MS));
            continue;
        }

        if (self->_sm.hasChanged()) {
            self->_lcd.clear();
        }

        switch (self->_sm.getState()) {
            case AppState::STARTUP:              self->_drawStartup();           break;
            case AppState::MAIN_SCREEN:          self->_drawMainScreen();        break;
            case AppState::MAIN_MENU:            self->_drawMainMenu();          break;
            case AppState::MONITOR_MENU:         self->_drawSensorSelectMenu();  break;
            case AppState::READ_GPS:             self->_drawReadGPS();           break;
            case AppState::THRESH_PARAM_MENU:    self->_drawSensorSelectMenu();  break;
            case AppState::THRESH_MENU:          self->_drawThreshMenu();        break;
            case AppState::EDIT_THRESH:          self->_drawEditThresh();        break;
            case AppState::CAL_PARAM_MENU:       self->_drawSensorSelectMenu();  break;
            case AppState::CAL_MENU:             self->_drawCalMenu();           break;
            case AppState::TEMP_CAL:             self->_drawTempCal();           break;
            case AppState::SYSTEM_INFO:          self->_drawSystemInfo();        break;
            case AppState::CAL_MANUAL:           self->_drawCalmanual();         break;
            case AppState::EDIT_CAL_MANUAL:      self->_drawEditCalManual();     break;
            case AppState::CAL_DI:               self->_drawCal1();             break;
            case AppState::CAL_SALT:             self->_drawCal2();           break;
            case AppState::CAL_FINISH:           self->_drawCalFinish();         break;
            case AppState::CAL_CANCEL_CONFIRM:   self->_drawCalCancelConfirm();  break;
            case AppState::SIM_SENDING:          self->_drawSimSending();        break;
            case AppState::SIM_RESULT:           self->_drawSimResult();         break;
            case AppState::NETWORK_STATUS:       self->_drawNetworkStatus();     break;
            case AppState::SYSTEM_SETUP:         self->_drawSystemSetup();       break;
            case AppState::OTA_CHECKING:         self->_drawOtaChecking();       break;
            case AppState::OTA_RESULT:           self->_drawOtaResult();         break;
            case AppState::OTA_UPDATING:         self->_drawOtaUpdating();       break;
            case AppState::EDIT_DEVICE_ID:       self->_drawEditDeviceId();      break;
            default: break;
        }

        vTaskDelay(pdMS_TO_TICKS(DISPLAY_TASK_DELAY_MS));
    }
}

void ScreenManager::_updateData() {
    xQueuePeek(sensorQueue, &_sensor, 0);
    xQueuePeek(gpsQueue,    &_gps,    0);

    if (_gps.valid) {
        lastGpsValidTime = millis();
    }
}

void ScreenManager::_printPadded(float val, int decimals, int width) {
    char buf[16];
    dtostrf(val, width, decimals, buf);
    _lcd.print(buf);
}

// ==========================================
// Screens
// ==========================================
void ScreenManager::_drawStartup() {
    // ตกแต่งหน้าจอ Startup ให้สวยงามและอยู่กึ่งกลาง (จอ 20x4)
    _lcd.setCursor(1, 0);  // 17 ตัวอักษร (20-17)/2 = 1.5 -> เริ่มที่ช่อง 1
    _lcd.print("Water Quality BK.");
    
    _lcd.setCursor(4, 1);  // 12 ตัวอักษร -> ขยับมาที่ช่อง 4 จะอยู่ตรงกลางพอดี
    _lcd.print("System Ready");
    
    // โชว์เวอร์ชันของเฟิร์มแวร์บรรทัดล่างสุด (จัดกึ่งกลางอัตโนมัติ)
    String fwMsg = String("Version: ") + FW_VERSION;
    int startPos = (20 - fwMsg.length()) / 2;
    _lcd.setCursor(startPos < 0 ? 0 : startPos, 3);
    _lcd.print(fwMsg);
}

void ScreenManager::_drawMainScreen() {
    // Row 0 & 1: Values (ใช้ _printRow ทุกแถว กันตัวเลขยาวเกินแล้วล้นไปแถวอื่น)
    char row[32];
    const bool ok = _sensor.adsValid;
    if (_sm.currentParam == 0) {
        if (ok) snprintf(row, sizeof(row), "SAL : %5.2f ppt", _sensor.valPPT);
        else    snprintf(row, sizeof(row), "SAL : ERR");
        _printRow(_lcd, 0, row);
        if (ok) snprintf(row, sizeof(row), "EC  : %5.2f mS/cm", _sensor.valEC);
        else    snprintf(row, sizeof(row), "EC  : ERR");
        _printRow(_lcd, 1, row);
    } else if (_sm.currentParam == 1) {
        if (ok) snprintf(row, sizeof(row), "pH  : %5.2f pH", _sensor.valPH);
        else    snprintf(row, sizeof(row), "pH  : ERR");
        _printRow(_lcd, 0, row);
        if (ok) snprintf(row, sizeof(row), "Volt: %5.3f V", _sensor.voltPH);
        else    snprintf(row, sizeof(row), "Volt: ERR");
        _printRow(_lcd, 1, row);
    } else {
        if (ok) snprintf(row, sizeof(row), "DO  : %5.2f mg/L", _sensor.valDO);
        else    snprintf(row, sizeof(row), "DO  : ERR");
        _printRow(_lcd, 0, row);
        if (ok) snprintf(row, sizeof(row), "Volt: %5.3f V", _sensor.voltDO);
        else    snprintf(row, sizeof(row), "Volt: ERR");
        _printRow(_lcd, 1, row);
    }

    // Row 2: Temp  ((char)223 = สัญลักษณ์องศา °)
    if (_sensor.tempValid) snprintf(row, sizeof(row), "Temp: %5.1f %cC", _sensor.tempC, (char)223);
    else                   snprintf(row, sizeof(row), "Temp: ERR");
    _printRow(_lcd, 2, row);

    // Row 3: Network & GPS Status (Ported from 1CH)
    String netPrefix;
    String netStatus;
    
    if (NVSManager::config.networkMode == NET_MODE_SIM) {
        netPrefix = "SIM";
        if (SimTask::isConnected()) {
            netStatus = "OK " + String(SimTask::getSignalQuality());
        } else {
            netStatus = "Wait";
        }
    } else {
        netPrefix = "WIF"; 
        if (WifiTask::isConnected()) {
            netStatus = "OK " + String(WifiTask::getSignalQuality());
        } else {
            netStatus = "Wait";
        }
    }

    String gpsStatus;
    if (_gps.serialError) {
        gpsStatus = "ERR";
    } else if (_gps.valid) {
        gpsStatus = "OK " + String(_gps.satellites);
    } else if (millis() - lastGpsValidTime > 120000) {
        gpsStatus = "NO";
    } else {
        gpsStatus = "Wait";
    }

    char lcdBuf[21];
    snprintf(lcdBuf, sizeof(lcdBuf), "%-3.3s:%-6.6s|GPS:%-5.5s", 
            netPrefix.c_str(), netStatus.c_str(), gpsStatus.c_str());

    _lcd.setCursor(0, 3);
    _lcd.print(lcdBuf);
}

void ScreenManager::_drawMainMenu() {
    const int totalItems = 9; // ลบ Back ออก
    const char* items[totalItems] = { 
        "Monitor Data",
        "Network Status",
        "GPS Status",
        "Setting",
        "Sensor Calibrate",
        "Temp Calibrate",
        "Alarm Limits",
        "Firmware Update",
        "System Info" 
    };
    int startIdx = _sm.menuIndex <= 1 ? 0 : min(_sm.menuIndex - 1, totalItems - 4); 
    
    char pageStr[8];
    snprintf(pageStr, sizeof(pageStr), "%d/%d", _sm.menuIndex + 1, totalItems);
    int pageLen = strlen(pageStr);

    for (int i = 0; i < 4; i++) {
        int idx = startIdx + i;
        _lcd.setCursor(0, i);
        if (idx < totalItems) {
            const char* prefix = (_sm.menuIndex == idx) ? "> " : "  ";
            char buf[21]; 
            if (i == 0) {
                int nameSpace = 18 - pageLen;
                snprintf(buf, sizeof(buf), "%s%-*.*s%s", prefix, nameSpace, nameSpace, items[idx], pageStr);
                _lcd.print(buf);
            } else {
                snprintf(buf, sizeof(buf), "%s%-18.18s", prefix, items[idx]);
                _lcd.print(buf);
            }
        } else {
            _lcd.print("                    ");
        }
    }
}

void ScreenManager::_drawSensorSelectMenu() {
    const char* items[] = {"Salinity (EC)     ", "pH                ", "DO                ", "Back              "};
    
    // แสดงเมนูทั้ง 4 บรรทัด (เลื่อนหน้าถ้าเกิน)
    for (int i = 0; i < 4; i++) {
        int displayIdx = (_sm.menuIndex < 4) ? i : i + 1; // ในที่นี้มีแค่ 4 บรรทัด เลยไม่จำเป็นต้องเลื่อน แต่เผื่อไว้
        if (i < 4) {
            _lcd.setCursor(0, i);
            _lcd.print(_sm.menuIndex == i ? "> " : "  ");
            _lcd.print(items[i]);
        }
    }
}

void ScreenManager::_drawReadGPS() {
    char buf[21];
    _lcd.setCursor(0, 0); _lcd.print("--- GPS Status -----");
    if (_gps.valid) {
        _lcd.setCursor(0, 1); snprintf(buf, sizeof(buf), "Lat: %-14.5f", _gps.lat); _lcd.print(buf);
        _lcd.setCursor(0, 2); snprintf(buf, sizeof(buf), "Lon: %-14.5f", _gps.lng); _lcd.print(buf);
        _lcd.setCursor(0, 3); snprintf(buf, sizeof(buf), "Satellites: %-2d  [OK]", _gps.satellites); _lcd.print(buf);
    } else {
        _lcd.setCursor(0, 1); _lcd.print("Searching signal... ");
        _lcd.setCursor(0, 2); _lcd.print("Move to open sky.   ");
        _lcd.setCursor(0, 3); snprintf(buf, sizeof(buf), "Satellites: %-2d      ", _gps.satellites); _lcd.print(buf);
    }
}

void ScreenManager::_drawThreshMenu() {
    const char* pfx = (_sm.currentParam == 0) ? "EC" : (_sm.currentParam == 1 ? "pH" : "DO");
    ThreshData* t = (_sm.currentParam == 0) ? &NVSManager::threshEC : (_sm.currentParam == 1 ? &NVSManager::threshPH : &NVSManager::threshDO);
    const char* unit = (_sm.currentParam == 0) ? " ppt" : (_sm.currentParam == 1 ? " pH " : " mgL");
    
    // Row 0: Green
    _lcd.setCursor(0, 0); _lcd.print(_sm.menuIndex == 0 ? "> " : "  "); 
    _lcd.print("Green : "); _printPadded(t->green, 1, 5); _lcd.print(unit);

    // Row 1: Yellow
    _lcd.setCursor(0, 1); _lcd.print(_sm.menuIndex == 1 ? "> " : "  "); 
    _lcd.print("Yellow: "); _printPadded(t->yellow, 1, 5); _lcd.print(unit);

    // Row 2: Red
    _lcd.setCursor(0, 2); _lcd.print(_sm.menuIndex == 2 ? "> " : "  "); 
    _lcd.print("Red   : "); _printPadded(t->red, 1, 5); _lcd.print(unit);

    // Row 3: Back + Sensor Name
    _lcd.setCursor(0, 3); _lcd.print(_sm.menuIndex == 3 ? "> " : "  ");
    _lcd.print("Back            "); 
    _lcd.setCursor(16, 3);
    _lcd.print("["); _lcd.print(pfx); _lcd.print("]");
}

void ScreenManager::_drawEditThresh() {
    _lcd.setCursor(0, 0); _lcd.print("--- Set Limit ---   ");
    
    ThreshData* t = (_sm.currentParam == 0) ? &NVSManager::threshEC : (_sm.currentParam == 1 ? &NVSManager::threshPH : &NVSManager::threshDO);
    float val = 0.0f;
    
    _lcd.setCursor(0, 1);
    const char* prefix = (_sm.currentParam == 2) ? "Min " : "Max ";
    
    if (_sm.editingColor == 'G') { _lcd.print(prefix); _lcd.print("Green (G) limit "); val = t->green; } 
    else if (_sm.editingColor == 'Y') { _lcd.print(prefix); _lcd.print("Yellow(Y) limit "); val = t->yellow; } 
    else { _lcd.print(prefix); _lcd.print("Red (R) limit   "); val = t->red; }

    char row[32];
    snprintf(row, sizeof(row), "      [%5.1f]", val);
    _printRow(_lcd, 2, row);
    _lcd.setCursor(0, 3); _lcd.print("   Click to Save    ");
}

void ScreenManager::_drawCalMenu() {
    const char* pfx = (_sm.currentParam == 0) ? "EC" : (_sm.currentParam == 1 ? "pH" : "DO");
    const char* items[] = { 
        "Auto Calibrate  ", 
        "Manual Calibrate", 
        "Send Calib Time ", 
        "Back            " 
    };
    
    for (int i = 0; i < 4; i++) {
        _lcd.setCursor(0, i);
        _lcd.print(_sm.menuIndex == i ? "> " : "  ");
        _lcd.print(items[i]);
    }

    // ชื่อเซ็นเซอร์มุมขวาล่าง
    _lcd.setCursor(16, 3);
    _lcd.print("["); _lcd.print(pfx); _lcd.print("]");
}

void ScreenManager::_drawTempCal() {
    _lcd.setCursor(0, 0); _lcd.print("--- Temp Calib ---  ");
    
    _lcd.setCursor(0, 1); _lcd.print(" Offset : [");
    _printPadded(NVSManager::tempOffset, 1, 5); _lcd.print("]  ");
    
    _lcd.setCursor(0, 2);
    _lcd.print(" Current: ");
    if (_sensor.tempValid) {
        _printPadded(_sensor.tempC, 1, 5);
        _lcd.print(" ");
        _lcd.print((char)223); // สัญลักษณ์องศา (°)
        _lcd.print("C  ");
    } else {
        _lcd.print("ERR       ");
    }
    
    _lcd.setCursor(0, 3); _lcd.print("   Click to Save    ");
}

// หน้าจอ Calibrate (ใช้ร่วมกันทั้งจุดที่ 1 และ 2)
//  Row0: 1.Calib pH  Std 4.01
//  Row1: Volt: 2.1934 V
//  Row2:  25.3C WAIT +-0.06  |  ** STABLE **
//  Row3: Hold:Save Clk:Cancel
static void _drawCalLive(LiquidCrystal_I2C& lcd, const SensorData& s, uint8_t param, uint8_t step) {
    static const char* pfx[]      = { "EC", "pH", "DO" };
    static const char* stdStep1[] = { "Std 0.00", "Std 4.01", "Std 0%"   };
    static const char* stdStep2[] = { "Std 12.88", "Std 6.86", "Std 100%" };
    if (param > 2) param = 0;

    char buf[32];

    // Row 0: ขั้นตอน + ค่าน้ำยามาตรฐาน
    snprintf(buf, sizeof(buf), "%u.Calib %s%10s", step, pfx[param],
             (step == 1) ? stdStep1[param] : stdStep2[param]);
    _printRow(lcd, 0, buf);

    // Row 1: แรงดันดิบอย่างเดียว (ไม่แสดงค่า pH/EC/DO สด เพราะคำนวณจาก α/β ชุดเก่า ทำให้ผู้ใช้สับสน)
    if (s.adsValid) {
        float volt = (param == 0) ? s.voltEC : (param == 1 ? s.voltPH : s.voltDO);
        snprintf(buf, sizeof(buf), "Volt: %6.4f V", volt);
    } else {
        snprintf(buf, sizeof(buf), "Volt: ERR (ADS)");
    }
    _printRow(lcd, 1, buf);

    // Row 2: อุณหภูมิ + สถานะความนิ่ง
    char tempStr[8];
    if (s.tempValid) snprintf(tempStr, sizeof(tempStr), "%5.1fC", s.tempC);
    else             snprintf(tempStr, sizeof(tempStr), "T:ERR");

    SensorMath::StabilityInfo st = SensorMath::getStability(param);
    char status[16];
    // แสดงช่วงแกว่ง (+-) ตั้งแต่เริ่ม แม้ยังเก็บไม่ครบ 15 ค่า (range คิดจากค่าที่มีอยู่)
    // STABLE จะขึ้นก็ต่อเมื่อครบ 15 ค่า และแกว่งไม่เกินเกณฑ์ (ตรรกะเดิมใน SensorMath)
    if (st.count < 2) {
        snprintf(status, sizeof(status), "WAIT +- ...");
    } else if (!st.stable) {
        snprintf(status, sizeof(status), "WAIT +-%.2f", st.range);
    } else {
        snprintf(status, sizeof(status), "** STABLE **");
    }
    snprintf(buf, sizeof(buf), "%s %s", tempStr, status);
    _printRow(lcd, 2, buf);

    // Row 3: วิธีใช้งาน
    _printRow(lcd, 3, "Hold:Save Clk:Cancel");
}

void ScreenManager::_drawCal1() {
    _drawCalLive(_lcd, _sensor, _sm.currentParam, 1);
}

void ScreenManager::_drawCal2() {
    _drawCalLive(_lcd, _sensor, _sm.currentParam, 2);
}

void ScreenManager::_drawCalFinish() {
    _lcd.setCursor(0, 0); 
    _lcd.print("--- Calibration --- ");
    
    if (_sm.calibSuccess) {
        _lcd.setCursor(0, 1); 
        _lcd.print("  Calibrate Finish! ");
        _lcd.setCursor(0, 2); 
        _lcd.print("     Success!!!     ");
    } else {
        _lcd.setCursor(0, 1); 
        _lcd.print("  Calibrate Failed! ");
        _lcd.setCursor(0, 2); 
        _lcd.print("    Math Error!!    ");
    }
    
    _lcd.setCursor(0, 3); 
    _lcd.print("   Please Wait...   ");
}

void ScreenManager::_drawCalCancelConfirm() {
    _lcd.setCursor(0, 0); _lcd.print("--- Confirm? ---    ");
    _lcd.setCursor(0, 1); _lcd.print(" Cancel Calibration?");
    _lcd.setCursor(0, 2); _lcd.print("                    ");
    _lcd.setCursor(0, 3);
    if (_sm.cancelSelect == 0) _lcd.print("  > YES        NO   ");
    else                       _lcd.print("    YES      > NO   ");
}

void ScreenManager::_drawCalmanual() {
    const char* pfx = (_sm.currentParam == 0) ? "EC" : (_sm.currentParam == 1 ? "pH" : "DO");
    CalibData* c = (_sm.currentParam == 0) ? &NVSManager::calibEC : (_sm.currentParam == 1 ? &NVSManager::calibPH : &NVSManager::calibDO);
    
    char row[32];
    snprintf(row, sizeof(row), "%sAlpha : %5.3f", _sm.menuIndex == 0 ? "> " : "  ", c->alpha);
    _printRow(_lcd, 0, row);
    snprintf(row, sizeof(row), "%sBeta  : %5.3f", _sm.menuIndex == 1 ? "> " : "  ", c->beta);
    _printRow(_lcd, 1, row);
    _lcd.setCursor(0, 2); _lcd.print(_sm.menuIndex == 2 ? "> Save And Send     " : "  Save And Send     ");
    _lcd.setCursor(0, 3); _lcd.print(_sm.menuIndex == 3 ? "> Cancel            " : "  Cancel            ");

    // ชื่อเซ็นเซอร์มุมขวาล่าง (ใส่ก้ามปู)
    _lcd.setCursor(16, 3);
    _lcd.print("["); _lcd.print(pfx); _lcd.print("]");
}

void ScreenManager::_drawEditCalManual() {
    _lcd.setCursor(0, 0); _lcd.print("--- Adjust Value ---");
    _lcd.setCursor(0, 1);
    if (_sm.editingColor == 'A') _lcd.print("  Alpha (A) Multi.  ");
    else _lcd.print("   Beta (B) Offset  ");
    
    CalibData* c = (_sm.currentParam == 0) ? &NVSManager::calibEC : (_sm.currentParam == 1 ? &NVSManager::calibPH : &NVSManager::calibDO);
    float val = (_sm.editingColor == 'A') ? c->alpha : c->beta;
    char row[32];
    snprintf(row, sizeof(row), "      [%6.3f]", val);
    _printRow(_lcd, 2, row);
    
    _lcd.setCursor(0, 3); _lcd.print("  Click to Confirm  ");
}

void ScreenManager::_drawSimSending() {
    _lcd.setCursor(0, 0); _lcd.print("--- Sending... ---  ");
    _lcd.setCursor(0, 1); _lcd.print(" Uploading data...  ");
    _lcd.setCursor(0, 2); _lcd.print(" Please wait...     ");
    _lcd.setCursor(0, 3); _lcd.print("                    ");
}

void ScreenManager::_drawSimResult() {
    _lcd.setCursor(0, 0); _lcd.print("--- Result ---      ");
    if (_sm.simLastSuccess) {
        _lcd.setCursor(0, 1); _lcd.print(" Send Success!  OK  ");
        _lcd.setCursor(0, 2);
        char buf[21];
        snprintf(buf, sizeof(buf), " HTTP: %-12d", _sm.simLastHttpCode);
        _lcd.print(buf);
    } else {
        _lcd.setCursor(0, 1); _lcd.print(" Send Failed!  X    ");
        _lcd.setCursor(0, 2);
        char buf[21];
        snprintf(buf, sizeof(buf), " HTTP: %-5d Retry  ", _sm.simLastHttpCode);
        _lcd.print(buf);
    }
    _lcd.setCursor(0, 3); _lcd.print(" Click to go back   ");
}

void ScreenManager::_drawSystemSetup() {
    _lcd.setCursor(0, 0);
    _lcd.print("----- SETTING ------"); 

    _lcd.setCursor(0, 1);
    _lcd.print(_sm.menuIndex == 0 ? "> " : "  ");
    _lcd.print("Net Mode : [");
    _lcd.print(NVSManager::config.networkMode == NET_MODE_SIM ? "SIM]  " : "WIFI] ");

    _lcd.setCursor(0, 2);
    _lcd.print(_sm.menuIndex == 1 ? "> " : "  ");
    _lcd.print("Buzzer   : [");
    _lcd.print(NVSManager::config.isMuted ? "OFF]  " : "ON ]  ");

    _lcd.setCursor(0, 3);
    _lcd.print(_sm.menuIndex == 2 ? "> " : "  ");
    _lcd.print("Back              ");
}

void ScreenManager::_drawNetworkStatus() {
    char buf[21]; 
    if (NVSManager::config.networkMode == NET_MODE_WIFI) {
        _lcd.setCursor(0, 0); _lcd.print("--- WIFI STATUS ----");
        _lcd.setCursor(0, 1); snprintf(buf, sizeof(buf), "SSID:%-15.15s", WIFI_SSID); _lcd.print(buf);
        _lcd.setCursor(0, 2); snprintf(buf, sizeof(buf), "PASS:%-15.15s", WIFI_PASS); _lcd.print(buf);
        _lcd.setCursor(0, 3);
        if (WifiTask::isConnected()) snprintf(buf, sizeof(buf), "Stat:OK    RSSI:%-3d", WifiTask::getSignalQuality());
        else snprintf(buf, sizeof(buf), "Stat:WAIT  RSSI:-- ");
        _lcd.print(buf);
    } else {
        _lcd.setCursor(0, 0); _lcd.print("--- SIM STATUS -----");
        // แถว 1: ค่ายที่เลือก (หมุนเปลี่ยน) — AUTO แสดงค่ายที่อ่านได้จากซิมต่อท้าย, '*' = ยังไม่บันทึก
        char opLabel[12];
        if (_sm.simOpSel == SIM_OP_AUTO) {
            uint8_t det = SimTask::getDetectedOperator();
            snprintf(opLabel, sizeof(opLabel), "AUTO:%s", det == SIM_OP_AUTO ? "--" : SimTask::operatorName(det));
        } else {
            snprintf(opLabel, sizeof(opLabel), "%s", SimTask::operatorName(_sm.simOpSel));
        }
        snprintf(buf, sizeof(buf), "Net :< %s >%s", opLabel,
                 _sm.simOpSel != NVSManager::config.simOperator ? "*" : "");
        _printRow(_lcd, 1, buf);
        snprintf(buf, sizeof(buf), "APN :%-15.15s", SIM_APN);
        _printRow(_lcd, 2, buf);
        _lcd.setCursor(0, 3);
        if (SimTask::isConnected()) snprintf(buf, sizeof(buf), "Stat:OK    CSQ :%-2d ", SimTask::getSignalQuality());
        else snprintf(buf, sizeof(buf), "Stat:WAIT  CSQ :--  ");
        _lcd.print(buf);
    }
}

void ScreenManager::_drawSystemInfo() {
    char buf[21];
    _lcd.setCursor(0, 0); _lcd.print("--- System Info ----");
    _lcd.setCursor(0, 1); snprintf(buf, sizeof(buf), "Dev ID  : %-9d", NVSManager::config.deviceId); _lcd.print(buf);
    _lcd.setCursor(0, 2); snprintf(buf, sizeof(buf), "Firmware: %-10.10s", FW_VERSION); _lcd.print(buf);

    // Row 3: สลับทุก 3 วินาที ระหว่างเครดิตเดิม กับ สาเหตุรีเซตรอบนี้ + จำนวนรีเซตผิดปกติสะสม
    if ((millis() / 3000) % 2 == 0) {
        _lcd.setCursor(0, 3); _lcd.print("By AIOT LAB (KMITL) ");
    } else {
        char row[32];
        snprintf(row, sizeof(row), "Rst:%-8.8s Err:%lu", ResetLog::reasonName(), (unsigned long)ResetLog::errorCount());
        _printRow(_lcd, 3, row);
    }
}

// ==========================================
// OTA UPDATE SCREENS
// ==========================================
void ScreenManager::_drawOtaChecking() {
    _lcd.setCursor(0, 0); _lcd.print("--- FW Update ------");
    _lcd.setCursor(0, 1); _lcd.print("Connecting server...");
    _lcd.setCursor(0, 2); _lcd.print("Checking version... ");
    _lcd.setCursor(0, 3); _lcd.print("Please wait...      ");
}

void ScreenManager::_drawOtaResult() {
    _lcd.setCursor(0, 0); _lcd.print("--- FW Update ------");
    char row[32];
    if (!_sm.otaCheckSuccess) {
        _lcd.setCursor(0, 1); _lcd.print("Check Failed!       ");
        _lcd.setCursor(0, 2); _lcd.print("Cannot connect svr. ");
        _lcd.setCursor(0, 3); _lcd.print("Click to go back    ");
    } else if (_sm.otaHasUpdate) {
        // เวอร์ชันมาจาก server ความยาวไม่แน่นอน → ตัดที่ 15 ตัว
        snprintf(row, sizeof(row), "New: %.15s", _sm.otaLatestVersion.c_str()); _printRow(_lcd, 1, row);
        snprintf(row, sizeof(row), "Cur: %.15s", FW_VERSION);                    _printRow(_lcd, 2, row);
        _lcd.setCursor(0, 3); _lcd.print("Hold 10s to Update! ");
    } else {
        _lcd.setCursor(0, 1); _lcd.print("System is up to date");
        snprintf(row, sizeof(row), "Cur: %.15s", FW_VERSION);                    _printRow(_lcd, 2, row);
        _lcd.setCursor(0, 3); _lcd.print("Click to go back    ");
    }
}

void ScreenManager::_drawOtaUpdating() {
    _lcd.setCursor(0, 0); _lcd.print("--- Downloading ----");
    _lcd.setCursor(0, 1); _lcd.print("DO NOT POWER OFF!   ");
    
    char buf[21];
    snprintf(buf, sizeof(buf), "Progress: %d%%       ", _sm.otaProgress);
    _lcd.setCursor(0, 2); _lcd.print(buf);

    _lcd.setCursor(0, 3);
    int bars = (_sm.otaProgress * 20) / 100;
    for (int i = 0; i < 20; i++) {
        if (i < bars) _lcd.print((char)0xFF); // พิมพ์บล็อกสี่เหลี่ยมทึบ
        else _lcd.print(".");
    }
}

void ScreenManager::_drawEditDeviceId() {
    _lcd.setCursor(0, 0); _lcd.print("--- Set Device ID --");
    char buf[21];
    snprintf(buf, sizeof(buf), " ID : [%-5d]       ", _sm.tmpDeviceId);
    _lcd.setCursor(0, 1); _lcd.print(buf);
    _lcd.setCursor(0, 2); _lcd.print("                    ");
    _lcd.setCursor(0, 3); _lcd.print("  Click to Confirm  ");
}

#endif