#include "SensorMath.h"
#include "Shared.h"

// ==========================================
// Constants
// ==========================================
// const float SensorMath::TARGET_PPT = 6.35f;

// Helper ฟังก์ชันสำหรับคำนวณ DO Saturation ตามอุณหภูมิ (ลดการเขียนโค้ดซ้ำ)
static float getSaturationDO(float tempC) {
    return 14.46f - (0.38f * tempC) + (0.0054f * tempC * tempC);
}

float SensorMath::calcEC25(float volt, float tempC) {
    float ecBase = (19.47f * volt) - 0.008f;
    return ecBase / (1.0f + 0.01702f * (tempC - 25.0f));
}

float SensorMath::calcPHBase(float volt, float tempC) {
    float v_ph7 = 1.62f;   // แรงดันที่ pH 7.00
    float v_ph4 = 2.195f;  // แรงดันที่ pH 4.00
    float v_step_25 = (v_ph4 - v_ph7) / 3.0f; 
    float v_step_T = v_step_25 * ((tempC + 273.15f) / 298.15f); 
    return 7.0f - ((volt - v_ph7) / v_step_T);
}

float SensorMath::calcDOBase(float volt, float tempC) {
    float v0 = -0.032f;   // แรงดันที่ 0% DO
    float v100 = 1.365f; // แรงดันที่ 100% DO
    float percentDO = (volt - v0) / (v100 - v0);
    // percentDO = max(0.0f, percentDO); // ปลดล็อคให้แสดงค่า % ที่ติดลบได้เพื่อการตรวจเช็คสภาพเซ็นเซอร์
    float maxDO = getSaturationDO(tempC);
    return percentDO * maxDO; 
}

bool SensorMath::computeAlphaBeta(uint8_t currentParam, float v1, float t1, 
                                float v2, float t2, 
                                float &alphaOut, float &betaOut) {
    float m1 = 0, m2 = 0;
    float target1 = 0, target2 = 0;

    if (currentParam == 0) {
        target1 = 0.0f;
        target2 = 12.88f;
        m1 = calcEC25(v1, t1);
        m2 = calcEC25(v2, t2);
    } else if (currentParam == 1) {
        target1 = 4.01f; // ค่าน้ำยาขวดที่ 1
        target2 = 6.86f; // ค่าน้ำยาขวดที่ 2
        m1 = calcPHBase(v1, t1);
        m2 = calcPHBase(v2, t2);
    } else {
        target1 = 0.0f;
        // เป้าหมาย Std2 แปรผันตามอุณหภูมิน้ำขณะคาลิเบรตจุดที่ 2 (t2)
        target2 = getSaturationDO(t2);
        m1 = calcDOBase(v1, t1);
        m2 = calcDOBase(v2, t2);
    }

    if (fabsf(m2 - m1) < 0.000001f) return false; // ใช้ fabsf สำหรับทศนิยม float ป้องกัน Bug จากการแปลง Type

    alphaOut = (target2 - target1) / (m2 - m1);
    betaOut  = target1 - (alphaOut * m1);
    return true;
}

// ==========================================
// EC (mS/cm ที่ 25°C) → Salinity (ppt) ตาม PSS-78 + ส่วนขยายช่วงต่ำ Hill et al. (1986)
// - PSS-78 แม่นในช่วง 2–42 ppt, ส่วนขยายของ Hill ทำให้ช่วง 0–2 ppt ถูกต้องและ EC = 0 → 0 ppt พอดี
// - EC ถูกชดเชยอุณหภูมิเป็นค่าที่ 25°C แล้ว จึงคำนวณที่ T = 25°C
// - (เดิมใช้เส้นตรง 0.4803·EC + 0.1634 → EC 0 ได้ 0.16 ppt และต่ำกว่าจริง 12–27% ที่ 10–53 mS/cm)
// ==========================================
static float salinityFromEC25(float ec25) {
    if (!(ec25 > 0.0f)) return 0.0f;   // EC ≤ 0 (หรือ NaN) → 0 ppt (กัน sqrt ของค่าติดลบ)

    const float T      = 25.0f;
    const float C35_25 = 53.087f;       // EC ของน้ำทะเล S=35 ที่ 25°C (mS/cm) = 42.914 × rt(25)
    const float Rt     = ec25 / C35_25;
    const float r      = sqrtf(Rt);     // Rt^0.5

    // PSS-78: S = Σ a_i·Rt^(i/2) + ΔS(T)
    const float a[6] = { 0.0080f, -0.1692f, 25.3851f, 14.0941f, -7.0261f,  2.7081f };
    const float b[6] = { 0.0005f, -0.0056f, -0.0066f, -0.0375f,  0.0636f, -0.0144f };
    float sumA = 0.0f, sumB = 0.0f, p = 1.0f;
    for (int i = 0; i < 6; i++) {
        sumA += a[i] * p;
        sumB += b[i] * p;
        p *= r;
    }
    const float fT = (T - 15.0f) / (1.0f + 0.0162f * (T - 15.0f));
    float S = sumA + fT * sumB;

    // Hill et al. (1986): ลบพจน์คงที่ a0, b0 ออกอย่างนุ่มนวลในช่วงความเค็มต่ำ
    const float x = 400.0f * Rt;
    const float y = 100.0f * Rt;
    S -= a[0] / (1.0f + 1.5f * x + x * x);
    S -= fT * b[0] / (1.0f + sqrtf(y) + y * sqrtf(y));

    return (S > 0.0f) ? S : 0.0f;
}

float SensorMath::calculate(float volt, float tempC, float alpha, float beta) {
    float ecFinal = calculateEC(volt, tempC, alpha, beta);
    // ppt ไม่ต่ำกว่า 0 — ถ้าคาลิเบรตเพี้ยนจน EC ติดลบ ยังดูได้จากค่า EC (mS/cm) ที่แสดงแยก
    return salinityFromEC25(ecFinal);
}

float SensorMath::calculateEC(float volt, float tempC, float alpha, float beta) {
    float ec25_current = calcEC25(volt, tempC);
    float ecFinal = (alpha * ec25_current) + beta;
    return ecFinal;
}

float SensorMath::calculatePH(float volt, float tempC, float alpha, float beta) {
    float phBase = calcPHBase(volt, tempC);
    float phFinal = (alpha * phBase) + beta;
    return constrain(phFinal, -2.0f, 16.0f); // ขยายขอบเขตให้กว้างขึ้น เพื่อให้เห็นระยะ Drift
}

float SensorMath::calculateDO(float volt, float tempC, float alpha, float beta) {
    float doBase = calcDOBase(volt, tempC);
    float doFinal = (alpha * doBase) + beta;
    return doFinal;
}

// ==========================================
// Stability Tracker
// ==========================================
// Ring buffer ต่อเซ็นเซอร์ (เผื่อไว้ 3 ช่องเสมอ รุ่น 1 หัวใช้แค่ช่อง 0)
struct StabBuf {
    float   base[SensorMath::STABLE_WINDOW];
    float   volt[SensorMath::STABLE_WINDOW];
    float   temp[SensorMath::STABLE_WINDOW];
    uint8_t head;
    uint8_t count;
};
static StabBuf      s_stab[3] = {};
static portMUX_TYPE s_stabMux = portMUX_INITIALIZER_UNLOCKED; // กันอ่าน/เขียนชนกันข้าม Core

float SensorMath::stableThreshold(uint8_t param) {
    if (param == 1) return 0.03f;  // pH: แกว่งไม่เกิน 0.03 pH
    return 0.5f;                   // EC (mS/cm) / DO (mg/L): คงเกณฑ์เดิม
}

void SensorMath::pushSample(uint8_t param, float volt, float tempC) {
    if (param > 2) return;

    float baseVal;
    if (param == 0)      baseVal = calcEC25(volt, tempC);
    else if (param == 1) baseVal = calcPHBase(volt, tempC);
    else                 baseVal = calcDOBase(volt, tempC);

    portENTER_CRITICAL(&s_stabMux);
    StabBuf& b = s_stab[param];
    b.base[b.head] = baseVal;
    b.volt[b.head] = volt;
    b.temp[b.head] = tempC;
    b.head = (b.head + 1) % STABLE_WINDOW;
    if (b.count < STABLE_WINDOW) b.count++;
    portEXIT_CRITICAL(&s_stabMux);
}

void SensorMath::clearStability() {
    portENTER_CRITICAL(&s_stabMux);
    for (auto& b : s_stab) { b.head = 0; b.count = 0; }
    portEXIT_CRITICAL(&s_stabMux);
}

// คัดลอก buffer ออกมาก่อน แล้วค่อยคำนวณนอก critical section
static StabBuf _snapshot(uint8_t param) {
    StabBuf copy;
    portENTER_CRITICAL(&s_stabMux);
    copy = s_stab[param];
    portEXIT_CRITICAL(&s_stabMux);
    return copy;
}

SensorMath::StabilityInfo SensorMath::getStability(uint8_t param) {
    StabilityInfo info{0, 0.0f, false};
    if (param > 2) return info;

    StabBuf b = _snapshot(param);
    info.count = b.count;
    if (b.count == 0) return info;

    float minB = b.base[0], maxB = b.base[0];
    for (uint8_t i = 1; i < b.count; i++) {
        if (b.base[i] < minB) minB = b.base[i];
        if (b.base[i] > maxB) maxB = b.base[i];
    }
    info.range  = maxB - minB;
    info.stable = (b.count >= STABLE_WINDOW) && (info.range <= stableThreshold(param));
    return info;
}

bool SensorMath::captureStableValue(uint8_t currentParam, float &capturedVolt, float &capturedTemp) {
    if (currentParam > 2) return false;

    StabBuf b = _snapshot(currentParam);
    if (b.count < STABLE_WINDOW) return false;   // ยังเก็บค่าไม่ครบหน้าต่าง

    float minB = b.base[0], maxB = b.base[0];
    float sumVolt = 0.0f, sumTemp = 0.0f;
    for (uint8_t i = 0; i < STABLE_WINDOW; i++) {
        if (b.base[i] < minB) minB = b.base[i];
        if (b.base[i] > maxB) maxB = b.base[i];
        sumVolt += b.volt[i];
        sumTemp += b.temp[i];
    }

    if ((maxB - minB) > stableThreshold(currentParam)) {
        return false;                            // ยังแกว่งเกินเกณฑ์
    }

    capturedVolt = sumVolt / STABLE_WINDOW;
    capturedTemp = sumTemp / STABLE_WINDOW;
    return true;
}
