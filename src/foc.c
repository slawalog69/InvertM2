//==============================================================================
// foc.c — векторное управление (FoC):
//   АЦП -> Кларк -> Парк -> ПИ(id,iq) -> обратный Парк -> SVPWM -> CMPA.
//
// ВЫПОЛНЯЕТСЯ В ПРЕРЫВАНИИ ADCINT1 (10 кГц, триггер от ePWM1 SOCA).
// Кодовой секции ramfuncs — исполняется из RAM (0 ожиданий, детерминированно).
//==============================================================================
#include "F2806x_Device.h"
#include "params.h"
#include "foc.h"
#include <math.h>

static FOC_VARS foc;
static float32  temp_c = 0.0f;      // последняя температура, °C
static float32  theta_prev = 0.0f;  // для оценки скорости

//------------------------------------------------------------------------------
// Инициализация структур FoC (безопасное состояние: ШИМ 50 %, моменты 0)
//------------------------------------------------------------------------------
void Foc_Init(void)
{
    foc.ia = 0.0f;  foc.ib = 0.0f;  foc.ic = 0.0f;
    foc.theta = 0.0f;
    foc.sin_t = 0.0f;
    foc.cos_t = 1.0f;
    foc.speed_rpm = 0.0f;
    foc.id = 0.0f;  foc.iq = 0.0f;
    foc.id_ref = DEFAULT_ID_REF;
    foc.iq_ref = DEFAULT_IQ_REF;
    foc.vd = 0.0f;  foc.vq = 0.0f;
    foc.id_integ = 0.0f;
    foc.iq_integ = 0.0f;
    foc.da = 0.5f;  foc.db = 0.5f;  foc.dc = 0.5f;
    temp_c = 0.0f;
    theta_prev = 0.0f;
}

//------------------------------------------------------------------------------
void Foc_SetRefs(float32 id_ref, float32 iq_ref)
{
    if (id_ref >  ID_REF_MAX) id_ref =  ID_REF_MAX;
    if (id_ref < -ID_REF_MAX) id_ref = -ID_REF_MAX;
    if (iq_ref >  IQ_REF_MAX) iq_ref =  IQ_REF_MAX;
    if (iq_ref < -IQ_REF_MAX) iq_ref = -IQ_REF_MAX;
    foc.id_ref = id_ref;
    foc.iq_ref = iq_ref;
}

//------------------------------------------------------------------------------
// Аварийное обнуление: выходы ШИМ в 50 % (равносильно нулевому вектору),
// интегралы ПИ сброшены. Вызывается из state.c при переходе в OFF/FAULT.
//------------------------------------------------------------------------------
void Foc_ForceOff(void)
{
    foc.da = 0.5f;  foc.db = 0.5f;  foc.dc = 0.5f;
    foc.id_integ = 0.0f;
    foc.iq_integ = 0.0f;
    foc.id_ref = 0.0f;
    foc.iq_ref = 0.0f;
    EPwm1Regs.CMPA.half.CMPA = PWM_PERIOD / 2;
    EPwm2Regs.CMPA.half.CMPA = PWM_PERIOD / 2;
    EPwm3Regs.CMPA.half.CMPA = PWM_PERIOD / 2;
}

float32 Foc_GetTempC(void)   { return temp_c;        }
void Foc_SetTempC(float32 t) { temp_c = t;           }
float32 Foc_GetIq(void)      { return foc.iq;        }
float32 Foc_GetId(void)      { return foc.id;        }
float32 Foc_GetIa(void)      { return foc.ia;        }
float32 Foc_GetIb(void)      { return foc.ib;        }
float32 Foc_GetIc(void)      { return foc.ic;        }
float32 Foc_GetSpeedRpm(void){ return foc.speed_rpm; }

//------------------------------------------------------------------------------
// ПИ-регулятор с ограничением и анти-windup (условное интегрирование):
// пока выход в насыщении — интеграл не наращивается.
//------------------------------------------------------------------------------
static float32 pi_step(float32 ref, float32 fb, float32 Kp, float32 Ki,
                       float32 *integ, float32 limit)
{
    float32 err = ref - fb;
    float32 out = Kp * err + *integ;

    if (out >  limit) {
        out = limit;
    } else if (out < -limit) {
        out = -limit;
    } else {
        *integ += Ki * err;
        if (*integ >  limit) *integ =  limit;
        if (*integ < -limit) *integ = -limit;
    }
    return out;
}

//------------------------------------------------------------------------------
// Один шаг FoC. Вызывается из ISR каждые 100 мкс.
//------------------------------------------------------------------------------
#pragma CODE_SECTION(Foc_Step, "ramfuncs");
void Foc_Step(void)
{
    float32 ia, ib, ic;
    float32 s_raw, c_raw;
    float32 ialpha, ibeta;
    float32 id, iq;
    float32 vd, vq;
    float32 valpha, vbeta;
    float32 va, vb, vc;
    float32 vmax, vmin, voffset;
    float32 vdc;
    float32 da, db, dc;
    float32 dth;

    //--- 1. Фазные токи (12-бит, right-justified, центр шкалы = 0 А) ---------
    ia = ((float32)(AdcResult.ADCRESULT0 & 0x0FFF) - I_OFFSET) * I_SCALE;
    ib = ((float32)(AdcResult.ADCRESULT1 & 0x0FFF) - I_OFFSET) * I_SCALE;
    ic = -(ia + ib);                       // 3-проводная схема: ia+ib+ic = 0
    foc.ia = ia;  foc.ib = ib;  foc.ic = ic;

    //--- 2. Угол ротора из sin/cos датчика положения -------------------------
    s_raw = (float32)(AdcResult.ADCRESULT2 & 0x0FFF) - ANG_OFFSET;
    c_raw = (float32)(AdcResult.ADCRESULT3 & 0x0FFF) - ANG_OFFSET;
    foc.theta = atan2f(s_raw, c_raw);      // -pi..pi (перенос не критичен:
                                           // дальше только sin/cos угла)

    // Оценка скорости (для CAN-отчёта): производная угла с переносом 2pi
    dth = foc.theta - theta_prev;
    if (dth >  3.14159265f) dth -= 6.28318531f;
    if (dth < -3.14159265f) dth += 6.28318531f;
    theta_prev = foc.theta;
    // dth за 1/PWM_FREQ_HZ сек; рад/мин = dth * fPWM * 60; об/мин = /2pi
    foc.speed_rpm += SPEED_LP_ALPHA *
        ((dth * (float32)PWM_FREQ_HZ * 60.0f / 6.28318531f) - foc.speed_rpm);

    foc.sin_t = sinf(foc.theta);
    foc.cos_t = cosf(foc.theta);

    //--- 4. Преобразование Кларка (a,b -> alpha,beta) ------------------------
    ialpha = ia;
    ibeta  = (ia + 2.0f * ib) * 0.577350269f;   // 1/sqrt(3)

    //--- 5. Преобразование Парка (alpha,beta -> d,q) --------------------------
    id =  ialpha * foc.cos_t + ibeta * foc.sin_t;
    iq = -ialpha * foc.sin_t + ibeta * foc.cos_t;
    foc.id = id;  foc.iq = iq;

    //--- 6. ПИ-регуляторы токов ----------------------------------------------
    vd = pi_step(foc.id_ref, id, KP_ID, KI_ID, &foc.id_integ, V_DQ_LIMIT);
    vq = pi_step(foc.iq_ref, iq, KP_IQ, KI_IQ, &foc.iq_integ, V_DQ_LIMIT);
    foc.vd = vd;  foc.vq = vq;

    //--- 7. Обратный Парк (d,q -> alpha,beta) ---------------------------------
    valpha = vd * foc.cos_t - vq * foc.sin_t;
    vbeta  = vd * foc.sin_t + vq * foc.cos_t;

    //--- 8. SVPWM через инжекцию нулевой последовательности (min-max) --------
    va = valpha;
    vb = -0.5f * valpha + 0.866025404f * vbeta;
    vc = -0.5f * valpha - 0.866025404f * vbeta;

    vmax = va;  if (vb > vmax) vmax = vb;  if (vc > vmax) vmax = vc;
    vmin = va;  if (vb < vmin) vmin = vb;  if (vc < vmin) vmin = vc;
    voffset = -(vmax + vmin) * 0.5f;           // центрирование в полном диапазоне

    va += voffset;
    vb += voffset;
    vc += voffset;

    //--- 9. Нормировка к напряжению шины -> заполнения 0..1 ------------------
    vdc = VDC_NOMINAL;                         // см. примечание в params.h
    da = 0.5f + va / vdc;
    db = 0.5f + vb / vdc;
    dc = 0.5f + vc / vdc;

    if (da < 0.0f) da = 0.0f;  if (da > 1.0f) da = 1.0f;
    if (db < 0.0f) db = 0.0f;  if (db > 1.0f) db = 1.0f;
    if (dc < 0.0f) dc = 0.0f;  if (dc > 1.0f) dc = 1.0f;

    foc.da = da;  foc.db = db;  foc.dc = dc;

    //--- 10. Запись в компараторы ePWM (тень, загрузка на TBCTR=0) -----------
    // Конвенция AQ: заполнение верхнего ключа = CMPA / TBPRD.
    EPwm1Regs.CMPA.half.CMPA = (Uint16)((float32)PWM_PERIOD * da);
    EPwm2Regs.CMPA.half.CMPA = (Uint16)((float32)PWM_PERIOD * db);
    EPwm3Regs.CMPA.half.CMPA = (Uint16)((float32)PWM_PERIOD * dc);
}
