#include "StateMachine.h"
#include "SensorMath.h"
#include "SimTask.h"

#if SENSOR_COUNT == 3
// ==========================================
// Constructor
// ==========================================
StateMachine::StateMachine() {
    _current      = AppState::STARTUP;
    _prev         = AppState::STARTUP;
    _lastCalState = AppState::CAL_DI;
    _changed      = true;
}

void StateMachine::begin() {
    _goTo(AppState::MAIN_MENU);
}

// ==========================================
// hasChanged — true ครั้งแรกที่อ่าน แล้ว reset
// ==========================================
bool StateMachine::hasChanged() {
    if (_changed) {
        _changed = false;
        return true;
    }
    return false;
}

// ==========================================
// _goTo — เปลี่ยน State
// ==========================================
void StateMachine::_goTo(AppState next) {
    if (next == AppState::SIM_SENDING) {
        _returnState = _current;
    }
    _prev    = _current;
    _current = next;
    _changed = true;
}

// ==========================================
// handleEvent — จุดเข้าหลัก
// ==========================================
void StateMachine::handleEvent(ButtonEvent ev) {
    SensorData sensor{};
    xQueuePeek(sensorQueue, &sensor, 0);

    switch (_current) {
        case AppState::MAIN_SCREEN:         _handleMainScreen(ev);              break;
        case AppState::MAIN_MENU:           _handleMainMenu(ev);                break;
        case AppState::MONITOR_MENU:        _handleMonitorMenu(ev);             break;
        case AppState::READ_GPS:            _handleReadGPS(ev);                 break;
        case AppState::THRESH_PARAM_MENU:   _handleThreshParamMenu(ev);         break;
        case AppState::THRESH_MENU:         _handleThreshMenu(ev);              break;
        case AppState::EDIT_THRESH:         _handleEditThresh(ev);              break;
        case AppState::CAL_PARAM_MENU:      _handleCalParamMenu(ev);            break;
        case AppState::CAL_MENU:            _handleCalMenu(ev);                 break;
        case AppState::TEMP_CAL:            _handleTempCal(ev);                 break;
        case AppState::SYSTEM_INFO:         _handleSystemInfo(ev);              break;
        case AppState::CAL_MANUAL:          _handleCalManual(ev, sensor);       break;
        case AppState::EDIT_CAL_MANUAL:     _handleEditCalManual(ev);           break;
        case AppState::CAL_DI:              _handleCalDI(ev, sensor);           break;
        case AppState::CAL_SALT:            _handleCalSalt(ev, sensor);         break;
        // CAL_FINISH ไม่รอรับ Event เพื่อให้มันข้ามไปส่งข้อมูลโดยอัตโนมัติ
        case AppState::CAL_CANCEL_CONFIRM:  _handleCalCancelConfirm(ev);        break;
        case AppState::SIM_SENDING:         _handleSimSending(ev);              break;
        case AppState::SIM_RESULT:          _handleSimResult(ev);               break;
        case AppState::NETWORK_STATUS:      _handleNetworkStatus(ev);           break;
        case AppState::SYSTEM_SETUP:        _handleSystemSetup(ev);             break;
        case AppState::OTA_CHECKING:        _handleOtaChecking(ev);             break;
        case AppState::OTA_RESULT:          _handleOtaResult(ev);               break;
        case AppState::OTA_UPDATING:        _handleOtaUpdating(ev);             break;
        case AppState::EDIT_DEVICE_ID:      _handleEditDeviceId(ev);            break;
        default: break;
    }
}

// ==========================================
// MAIN_SCREEN (Displaying one sensor)
// ==========================================
void StateMachine::_handleMainScreen(ButtonEvent ev) {
    if (ev == ButtonEvent::SHORT_PRESS) {
        menuIndex = currentParam; // กลับไปเลือกเซ็นเซอร์เดิม
        requestSound(SoundEvent::BACK);
        _goTo(AppState::MONITOR_MENU);
    }
    else if (ev == ButtonEvent::LONG_PRESS) {
        if (NVSManager::config.networkMode == NET_MODE_SIM) {
            SimTask::requestSend(currentParam);
        } else {
            WifiTask::requestSend(currentParam);
        }
        requestSound(SoundEvent::SELECT);
        _goTo(AppState::SIM_SENDING);
    }
}

void StateMachine::_handleMainMenu(ButtonEvent ev) {
    if (ev == ButtonEvent::ROTATE_CW) {
        menuIndex = (menuIndex + 1) % 9; 
        requestSound(SoundEvent::SCROLL);
    } else if (ev == ButtonEvent::ROTATE_CCW) {
        menuIndex = (menuIndex - 1 + 9) % 9;
        requestSound(SoundEvent::SCROLL);
    } else if (ev == ButtonEvent::SHORT_PRESS) {
        switch (menuIndex) {
            case 0: 
                menuIndex = 0;
                _goTo(AppState::MONITOR_MENU);        requestSound(SoundEvent::SELECT); break;
            case 1:
                simOpSel = NVSManager::config.simOperator;
                _goTo(AppState::NETWORK_STATUS);      requestSound(SoundEvent::SELECT); break;
            case 2: _goTo(AppState::READ_GPS);        requestSound(SoundEvent::SELECT); break;
            case 3: 
                menuIndex = 0;
                _goTo(AppState::SYSTEM_SETUP);        requestSound(SoundEvent::SELECT); break;
            case 4: 
                menuIndex = 0;
                _goTo(AppState::CAL_PARAM_MENU);      requestSound(SoundEvent::SELECT); break;
            case 5: _goTo(AppState::TEMP_CAL);        requestSound(SoundEvent::SELECT); break;
            case 6: 
                menuIndex = 0;
                _goTo(AppState::THRESH_PARAM_MENU);   requestSound(SoundEvent::SELECT); break;
            case 7: 
                if (NVSManager::config.networkMode == NET_MODE_WIFI) {
                    WifiTask::requestCheckOta();
                } // else { SimTask::requestCheckOta(); }
                _goTo(AppState::OTA_CHECKING);    
                requestSound(SoundEvent::SELECT); break;
            case 8: _goTo(AppState::SYSTEM_INFO);     requestSound(SoundEvent::SELECT); break;
        }
    }
}

// ==========================================
// MONITOR_MENU (Select Sensor)
// ==========================================
void StateMachine::_handleMonitorMenu(ButtonEvent ev) {
    if (ev == ButtonEvent::ROTATE_CW) {
        menuIndex = (menuIndex + 1) % 4;
        requestSound(SoundEvent::SCROLL);
    } else if (ev == ButtonEvent::ROTATE_CCW) {
        menuIndex = (menuIndex - 1 + 4) % 4;
        requestSound(SoundEvent::SCROLL);
    } else if (ev == ButtonEvent::SHORT_PRESS) {
        if (menuIndex < 3) {
            currentParam = menuIndex; // 0=EC, 1=pH, 2=DO
            _goTo(AppState::MAIN_SCREEN);
            requestSound(SoundEvent::SELECT);
        } else {
            menuIndex = 0;
            _goTo(AppState::MAIN_MENU);
            requestSound(SoundEvent::BACK);
        }
    }
}

// ==========================================
// READ_GPS
// ==========================================
void StateMachine::_handleReadGPS(ButtonEvent ev) {
    if (ev == ButtonEvent::SHORT_PRESS) {
        requestSound(SoundEvent::BACK);
        menuIndex = 2;
        _goTo(AppState::MAIN_MENU);
    }
}

// ==========================================
// THRESH_PARAM_MENU
// ==========================================
void StateMachine::_handleThreshParamMenu(ButtonEvent ev) {
    if (ev == ButtonEvent::ROTATE_CW) {
        menuIndex = (menuIndex + 1) % 4;
        requestSound(SoundEvent::SCROLL);
    } else if (ev == ButtonEvent::ROTATE_CCW) {
        menuIndex = (menuIndex - 1 + 4) % 4;
        requestSound(SoundEvent::SCROLL);
    } else if (ev == ButtonEvent::SHORT_PRESS) {
        if (menuIndex < 3) {
            currentParam = menuIndex;
            menuIndex = 0;
            _goTo(AppState::THRESH_MENU);
            requestSound(SoundEvent::SELECT);
        } else {
            menuIndex = 6;
            _goTo(AppState::MAIN_MENU);
            requestSound(SoundEvent::BACK);
        }
    }
}

// ==========================================
// THRESH_MENU
// ==========================================
void StateMachine::_handleThreshMenu(ButtonEvent ev) {
    if (ev == ButtonEvent::ROTATE_CW) {
        requestSound(SoundEvent::SCROLL);
        menuIndex = (menuIndex + 1) % 4; // กลับมามี 4 เมนู (G, Y, R, Back)
    } else if (ev == ButtonEvent::ROTATE_CCW) {
        requestSound(SoundEvent::SCROLL);
        menuIndex = (menuIndex - 1 + 4) % 4;
    } else if (ev == ButtonEvent::SHORT_PRESS) {
        switch (menuIndex) {
            case 0: editingColor = 'G'; _goTo(AppState::EDIT_THRESH); requestSound(SoundEvent::SELECT); break;
            case 1: editingColor = 'Y'; _goTo(AppState::EDIT_THRESH); requestSound(SoundEvent::SELECT); break;
            case 2: editingColor = 'R'; _goTo(AppState::EDIT_THRESH); requestSound(SoundEvent::SELECT); break;
            case 3: 
                menuIndex = currentParam; // ชี้ที่เมนู LED Threshold ใน Main Menu
                _goTo(AppState::THRESH_PARAM_MENU);
                requestSound(SoundEvent::BACK);
                break;
        }
    }
}

// ==========================================
// EDIT_THRESH
// ==========================================
void StateMachine::_handleEditThresh(ButtonEvent ev) {
    if (ev == ButtonEvent::ROTATE_CW || ev == ButtonEvent::ROTATE_CCW) {
        requestSound(SoundEvent::SCROLL);
        
        static uint32_t lastRotMs = 0;
        static int fastCount = 0;
        uint32_t now = millis();
        
        float step = (ev == ButtonEvent::ROTATE_CW) ? 0.1f : -0.1f;
        
        if (now - lastRotMs < 200) {  // ถ้าหมุนติดๆ กันเร็วกว่า 200ms
            fastCount++;
            if (fastCount > 2) step *= 5.0f; // หมุนเร็วให้ก้าวกระโดดทีละ 1.0
        } else {
            fastCount = 0;
        }
        lastRotMs = now;
        
        ThreshData* t = nullptr;
        if (currentParam == 0) t = &NVSManager::threshEC;
        else if (currentParam == 1) t = &NVSManager::threshPH;
        else t = &NVSManager::threshDO;

        if (currentParam == 2) {
            // สำหรับ DO เป็นการเตือนขีดจำกัดล่าง (Red < Yellow < Green)
            if (editingColor == 'R') {
                t->red += step;
                t->red = constrain(t->red, 0.0f, t->yellow - 0.1f);
            } 
            else if (editingColor == 'Y') {
                t->yellow += step;
                t->yellow = constrain(t->yellow, t->red + 0.1f, t->green - 0.1f);
            }
            else {
                t->green += step;
                t->green = constrain(t->green, t->yellow + 0.1f, 100.0f);
            }
        } else {
            // สำหรับ Salinity และ pH เป็นการเตือนขีดจำกัดบน (Green < Yellow < Red)
            if (editingColor == 'G') {
                t->green += step;
                t->green = constrain(t->green, 0.0f, t->yellow - 0.1f);
            } 
            else if (editingColor == 'Y') {
                t->yellow += step;
                t->yellow = constrain(t->yellow, t->green + 0.1f, t->red - 0.1f);
            }
            else {
                t->red += step;
                t->red = constrain(t->red, t->yellow + 0.1f, 100.0f);
            }
        }
    } else if (ev == ButtonEvent::SHORT_PRESS) {
        requestSound(SoundEvent::BACK);
        NVSManager::saveThresh();
        // เซฟเสร็จแล้วให้กลับไปหน้าเลือกสี (Thresh Menu) เหมือนเดิม
        _goTo(AppState::THRESH_MENU);
    }
}

// ==========================================
// CAL_PARAM_MENU
// ==========================================
void StateMachine::_handleCalParamMenu(ButtonEvent ev) {
    if (ev == ButtonEvent::ROTATE_CW) {
        menuIndex = (menuIndex + 1) % 4;
        requestSound(SoundEvent::SCROLL);
    } else if (ev == ButtonEvent::ROTATE_CCW) {
        menuIndex = (menuIndex - 1 + 4) % 4;
        requestSound(SoundEvent::SCROLL);
    } else if (ev == ButtonEvent::SHORT_PRESS) {
        if (menuIndex < 3) {
            currentParam = menuIndex;
            menuIndex = 0;
            _goTo(AppState::CAL_MENU);
            requestSound(SoundEvent::SELECT);
        } else {
            menuIndex = 4;
            _goTo(AppState::MAIN_MENU);
            requestSound(SoundEvent::BACK);
        }
    }
}

void StateMachine::_handleCalMenu(ButtonEvent ev) {
    if (ev == ButtonEvent::ROTATE_CW) {
        requestSound(SoundEvent::SCROLL);
        menuIndex = (menuIndex + 1) % 4;
    } else if (ev == ButtonEvent::ROTATE_CCW) {
        requestSound(SoundEvent::SCROLL);
        menuIndex = (menuIndex - 1 + 4) % 4;
    } else if (ev == ButtonEvent::SHORT_PRESS) {
        switch (menuIndex) {
            case 0: requestSound(SoundEvent::SELECT); _goTo(AppState::CAL_DI); break;
            case 1:
                requestSound(SoundEvent::SELECT);
                // สำรองค่าเดิมไว้ เผื่อผู้ใช้กด Cancel
                if (currentParam == 0)      _calibBackup = NVSManager::calibEC;
                else if (currentParam == 1) _calibBackup = NVSManager::calibPH;
                else                        _calibBackup = NVSManager::calibDO;
                menuIndex = 0;
                _goTo(AppState::CAL_MANUAL);
                break;
            case 2: 
                requestSound(SoundEvent::SELECT);
                if (NVSManager::config.networkMode == NET_MODE_SIM) SimTask::requestSendCalib(currentParam);
                else WifiTask::requestSendCalib(currentParam);
                _goTo(AppState::SIM_SENDING);
                break;
            case 3: 
                menuIndex = currentParam;
                _goTo(AppState::CAL_PARAM_MENU); 
                requestSound(SoundEvent::BACK); 
                break;
        }
    }
}

void StateMachine::_handleTempCal(ButtonEvent ev) {
    if (ev == ButtonEvent::ROTATE_CW || ev == ButtonEvent::ROTATE_CCW) {
        requestSound(SoundEvent::SCROLL);
        
        static uint32_t lastRotMs = 0;
        static int fastCount = 0;
        uint32_t now = millis();

        float step = (ev == ButtonEvent::ROTATE_CW) ? 0.1f : -0.1f;
        
        if (now - lastRotMs < 200) {
            fastCount++;
            if (fastCount > 2) step *= 5.0f; // ก้าวกระโดดทีละ 1.0
        } else { fastCount = 0; }
        lastRotMs = now;

        NVSManager::tempOffset += step;
        NVSManager::tempOffset = constrain(NVSManager::tempOffset, -10.0f, 10.0f);
    } else if (ev == ButtonEvent::SHORT_PRESS) {
        requestSound(SoundEvent::BACK);
        NVSManager::saveCalib(); // บันทึก Offset ลง NVS
        menuIndex = 5;           // กลับไปชี้ที่เมนู Temp Calibrate
        _goTo(AppState::MAIN_MENU);
    }
}

void StateMachine::_handleSystemInfo(ButtonEvent ev) {
    if (ev == ButtonEvent::SUPER_LONG_PRESS) {
        requestSound(SoundEvent::SUCCESS); // หรือเสียงที่บ่งบอกว่าสำเร็จ
        NVSManager::reset();
        delay(500); // รอให้เสียงเล่นและบันทึกเสร็จ
        ESP.restart();
    } else if (ev == ButtonEvent::SHORT_PRESS) {
        ButtonEvent nextEv;
        int clicks = 1;
        uint32_t startWait = millis();
        
        // รอรับคลิกที่ 2 และ 3 ภายในระยะเวลาไม่เกิน 500ms
        while(millis() - startWait < 500) {
            if (xQueueReceive(inputQueue, &nextEv, pdMS_TO_TICKS(10)) == pdTRUE) {
                if (nextEv == ButtonEvent::SHORT_PRESS) {
                    clicks++;
                    startWait = millis(); 
                    if (clicks >= 3) break;
                }
            }
        }
        
        if (clicks >= 3) {
            tmpDeviceId = NVSManager::config.deviceId;
            requestSound(SoundEvent::SELECT);
            _goTo(AppState::EDIT_DEVICE_ID);
        } else {
            requestSound(SoundEvent::BACK);
            menuIndex = 8;
            _goTo(AppState::MAIN_MENU);
        }
    }
}

void StateMachine::_handleCalManual(ButtonEvent ev, const SensorData& sensor) {
    if (ev == ButtonEvent::ROTATE_CW) {
        requestSound(SoundEvent::SCROLL);
        menuIndex = (menuIndex + 1) % 4;
    } else if (ev == ButtonEvent::ROTATE_CCW) {
        requestSound(SoundEvent::SCROLL);
        menuIndex = (menuIndex - 1 + 4) % 4;
    } else if (ev == ButtonEvent::SHORT_PRESS) {
        switch (menuIndex) {
            case 0: editingColor = 'A'; _goTo(AppState::EDIT_CAL_MANUAL); requestSound(SoundEvent::SELECT); break;
            case 1: editingColor = 'B'; _goTo(AppState::EDIT_CAL_MANUAL); requestSound(SoundEvent::SELECT); break;
            case 2: 
                NVSManager::saveCalib(); // บันทึกลง NVS เมื่อกดปุ่ม Save And Send เท่านั้น
                if (NVSManager::config.networkMode == NET_MODE_SIM) SimTask::requestSendCalib(currentParam);
                else WifiTask::requestSendCalib(currentParam);
                _goTo(AppState::SIM_SENDING);
                _returnState = AppState::MAIN_MENU; // บังคับให้กลับหน้า Menu หลังส่ง Calib เสร็จ
                requestSound(SoundEvent::BACK);
                break;
            case 3:
                // คืนค่าเดิมจากที่สำรองไว้ (ไม่อ่าน NVS ใหม่ → เร็ว ไม่กิน stack ไม่ทับค่าอื่น)
                if (currentParam == 0)      NVSManager::calibEC = _calibBackup;
                else if (currentParam == 1) NVSManager::calibPH = _calibBackup;
                else                        NVSManager::calibDO = _calibBackup;
                menuIndex = 1;
                _goTo(AppState::CAL_MENU);
                requestSound(SoundEvent::BACK);
                break;
        }
    }
}

void StateMachine::_handleEditCalManual(ButtonEvent ev) {
    if (ev == ButtonEvent::ROTATE_CW || ev == ButtonEvent::ROTATE_CCW) {
        requestSound(SoundEvent::SCROLL);
        
        static uint32_t lastRotMs = 0;
        static int fastCount = 0;
        uint32_t now = millis();

        float step = (ev == ButtonEvent::ROTATE_CW) ? 0.001f : -0.001f;
        
        if (now - lastRotMs < 200) {
            fastCount++;
            if (fastCount > 6) step *= 50.0f; // หมุนเร็วจัด! ก้าวกระโดดทีละ 0.100
            else if (fastCount > 2) step *= 10.0f; // หมุนเร็ว ก้าวกระโดดทีละ 0.010
        } else { fastCount = 0; }
        lastRotMs = now;

        CalibData* c = nullptr;
        if (currentParam == 0) c = &NVSManager::calibEC;
        else if (currentParam == 1) c = &NVSManager::calibPH;
        else c = &NVSManager::calibDO;

        if (editingColor == 'A') {
            c->alpha += step;
            if (fabsf(c->alpha) < 0.001f) {
                c->alpha = (step > 0) ? 0.001f : -0.001f;
            }
        } else {
            c->beta += step;
        }
    } 
    else if (ev == ButtonEvent::SHORT_PRESS) {
        requestSound(SoundEvent::BACK);
        _goTo(AppState::CAL_MANUAL);
    }
}

void StateMachine::_handleCalDI(ButtonEvent ev, const SensorData& sensor) {
    if (ev == ButtonEvent::LONG_PRESS) {
        if (SensorMath::captureStableValue(currentParam, tmp_v_di, tmp_t_di)) {
            requestSound(SoundEvent::SUCCESS);
            _goTo(AppState::CAL_SALT); // บังคับให้ทุกเซ็นเซอร์ไปคาลิเบรตจุดที่ 2
        } else {
            requestSound(SoundEvent::BACK); 
        }
    } else if (ev == ButtonEvent::SHORT_PRESS) {
        _lastCalState = AppState::CAL_DI;
        cancelSelect  = 1;
        requestSound(SoundEvent::SCROLL);
        _goTo(AppState::CAL_CANCEL_CONFIRM);
    }
}

void StateMachine::_handleCalSalt(ButtonEvent ev, const SensorData& sensor) {
    if (ev == ButtonEvent::LONG_PRESS) {
        if (SensorMath::captureStableValue(currentParam, tmp_v_salt, tmp_t_salt)) {
            
            float newAlpha, newBeta;
            calibSuccess = SensorMath::computeAlphaBeta(currentParam, tmp_v_di, tmp_t_di, tmp_v_salt, tmp_t_salt, newAlpha, newBeta);
            
            if (calibSuccess) {
                if (currentParam == 0) { NVSManager::calibEC.alpha = newAlpha; NVSManager::calibEC.beta = newBeta; }
                else if (currentParam == 1) { NVSManager::calibPH.alpha = newAlpha; NVSManager::calibPH.beta = newBeta; }
                else { NVSManager::calibDO.alpha = newAlpha; NVSManager::calibDO.beta = newBeta; }
                NVSManager::saveCalib();
                requestSound(SoundEvent::SUCCESS);
            } else {
                requestSound(SoundEvent::BACK);
            }

            _goTo(AppState::CAL_FINISH);
            vTaskDelay(pdMS_TO_TICKS(1500)); 
            xQueueReset(inputQueue);         

            if (calibSuccess) {
                if (NVSManager::config.networkMode == NET_MODE_SIM) SimTask::requestSendCalib(currentParam);
                else WifiTask::requestSendCalib(currentParam);
                _goTo(AppState::SIM_SENDING); 
                _returnState = AppState::MAIN_MENU; 
            } else {
                menuIndex = 0;
                _goTo(AppState::CAL_MENU);
            }
        } else {
            requestSound(SoundEvent::BACK); 
        }
    } else if (ev == ButtonEvent::SHORT_PRESS) {
        _lastCalState = AppState::CAL_SALT;
        cancelSelect  = 1;
        requestSound(SoundEvent::SCROLL);
        _goTo(AppState::CAL_CANCEL_CONFIRM);
    }
}

void StateMachine::_handleCalCancelConfirm(ButtonEvent ev) {
    if (ev == ButtonEvent::ROTATE_CW || ev == ButtonEvent::ROTATE_CCW) {
        cancelSelect = (cancelSelect == 0) ? 1 : 0;
        requestSound(SoundEvent::SCROLL);
    } else if (ev == ButtonEvent::SHORT_PRESS) {
        if (cancelSelect == 0) {
            requestSound(SoundEvent::SELECT);
            menuIndex = 0;
            _goTo(AppState::CAL_MENU);
        } else {
            requestSound(SoundEvent::BACK);
            _goTo(_lastCalState);
        }
    }
}

void StateMachine::_handleSimSending(ButtonEvent ev) {
    if (ev == ButtonEvent::SHORT_PRESS || ev == ButtonEvent::LONG_PRESS) {
        requestSound(SoundEvent::BACK);
        _goTo(_returnState);
    }
}

void StateMachine::_handleSimResult(ButtonEvent ev) {
    if (ev == ButtonEvent::SHORT_PRESS || ev == ButtonEvent::LONG_PRESS) {
        requestSound(SoundEvent::BACK);
        _goTo(_returnState);
    }
}

void StateMachine::onSimSendComplete(bool success, int httpCode) {
    simLastSuccess  = success;
    simLastHttpCode = httpCode;
    if (success) requestSound(SoundEvent::SUCCESS);
    else         requestSound(SoundEvent::BACK);
    _goTo(AppState::SIM_RESULT);
}

void StateMachine::_handleSystemSetup(ButtonEvent ev) {
    if (ev == ButtonEvent::ROTATE_CW || ev == ButtonEvent::ROTATE_CCW) {
        requestSound(SoundEvent::SCROLL);
        menuIndex = (ev == ButtonEvent::ROTATE_CW) ? (menuIndex + 1) % 3 : (menuIndex - 1 + 3) % 3;
    } else if (ev == ButtonEvent::SHORT_PRESS) {
        if (menuIndex == 0) {
            if (NVSManager::config.networkMode == NET_MODE_SIM) NVSManager::config.networkMode = NET_MODE_WIFI;
            else NVSManager::config.networkMode = NET_MODE_SIM;
            requestSound(SoundEvent::SELECT);
            NVSManager::saveConfig();
        } else if (menuIndex == 1) {
            NVSManager::config.isMuted = !NVSManager::config.isMuted;
            requestSound(SoundEvent::SELECT); 
            NVSManager::saveConfig();
        } else if (menuIndex == 2) {
            requestSound(SoundEvent::BACK);
            menuIndex = 3; // กลับไปชี้ที่เมนู System Setup ในหน้าหลัก
            _goTo(AppState::MAIN_MENU);
        }
    }
}

// โหมด WiFi: แสดงผลอย่างเดียว | โหมด SIM: หมุน = เลือกค่าย, กดสั้น = บันทึก+กลับ, กดค้าง = ยกเลิก+กลับ
void StateMachine::_handleNetworkStatus(ButtonEvent ev) {
    bool simMode = (NVSManager::config.networkMode == NET_MODE_SIM);

    if (simMode && ev == ButtonEvent::ROTATE_CW) {
        simOpSel = (simOpSel + 1) % SIM_OP_COUNT;
        requestSound(SoundEvent::SCROLL);
    } else if (simMode && ev == ButtonEvent::ROTATE_CCW) {
        simOpSel = (simOpSel + SIM_OP_COUNT - 1) % SIM_OP_COUNT;
        requestSound(SoundEvent::SCROLL);
    } else if (ev == ButtonEvent::SHORT_PRESS) {
        if (simMode && simOpSel != NVSManager::config.simOperator) {
            NVSManager::config.simOperator = simOpSel;
            NVSManager::saveConfig();
            SimTask::requestReconnect();
            requestSound(SoundEvent::SUCCESS);
        } else {
            requestSound(SoundEvent::BACK);
        }
        menuIndex = 1;
        _goTo(AppState::MAIN_MENU);
    } else if (ev == ButtonEvent::LONG_PRESS) {
        simOpSel = NVSManager::config.simOperator;   // ไม่บันทึก
        requestSound(SoundEvent::BACK);
        menuIndex = 1;
        _goTo(AppState::MAIN_MENU);
    }
}

// ==========================================
// OTA UPDATE HANDLERS
// ==========================================
void StateMachine::_handleOtaChecking(ButtonEvent ev) {
    if (ev == ButtonEvent::SHORT_PRESS) {
        requestSound(SoundEvent::BACK);
        menuIndex = 7;
        _goTo(AppState::MAIN_MENU);
    }
}

void StateMachine::_handleOtaResult(ButtonEvent ev) {
    if (ev == ButtonEvent::SUPER_LONG_PRESS && otaHasUpdate) {
        if (NVSManager::config.networkMode == NET_MODE_SIM) {
            requestSound(SoundEvent::BACK); // ยังไม่ให้ SIM อัปเดตไฟล์ใหญ่
        } else {
            requestSound(SoundEvent::SUCCESS);
            otaProgress = 0;
            WifiTask::requestStartOta(otaDownloadUrl);
            _goTo(AppState::OTA_UPDATING);
        }
    } else if (ev == ButtonEvent::SHORT_PRESS) {
        requestSound(SoundEvent::BACK);
        menuIndex = 7;
        _goTo(AppState::MAIN_MENU);
    }
}

void StateMachine::_handleOtaUpdating(ButtonEvent ev) {
    // บล็อคไม่ให้ทำอะไรเลยระหว่าง Update จนกว่าจะเสร็จแล้วเครื่องรีสตาร์ทเอง
}

void StateMachine::onOtaCheckComplete(bool success) {
    otaCheckSuccess = success;
    if (success) requestSound(SoundEvent::SUCCESS);
    else requestSound(SoundEvent::BACK);
    _goTo(AppState::OTA_RESULT);
}

void StateMachine::onOtaDownloadFailed() {
    requestSound(SoundEvent::BACK); // เล่นเสียง Error
    menuIndex = 7;                  // กลับไปชี้ที่เมนู Firmware Update
    _goTo(AppState::MAIN_MENU);
}

// ==========================================
// EDIT_DEVICE_ID
// ==========================================
void StateMachine::_handleEditDeviceId(ButtonEvent ev) {
    if (ev == ButtonEvent::ROTATE_CW || ev == ButtonEvent::ROTATE_CCW) {
        requestSound(SoundEvent::SCROLL);
        static uint32_t lastRotMs = 0;
        static int fastCount = 0;
        uint32_t now = millis();
        int step = (ev == ButtonEvent::ROTATE_CW) ? 1 : -1;
        
        if (now - lastRotMs < 200) {
            fastCount++;
            if (fastCount > 6) step *= 5;
            else if (fastCount > 3) step *= 2;
        } else { fastCount = 0; }
        lastRotMs = now;
        int newId = (int)tmpDeviceId + step;
        if (newId > 65535) newId = 65535;
        if (newId < 0) newId = 0;
        tmpDeviceId = (uint16_t)newId;
    } else if (ev == ButtonEvent::SHORT_PRESS) {
        requestSound(SoundEvent::SUCCESS);
        NVSManager::config.deviceId = tmpDeviceId;
        NVSManager::saveConfig();
        _goTo(AppState::SYSTEM_INFO);
    } else if (ev == ButtonEvent::LONG_PRESS) {
        requestSound(SoundEvent::BACK);
        _goTo(AppState::SYSTEM_INFO);
    }
}

#endif