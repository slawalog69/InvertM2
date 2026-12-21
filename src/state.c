//==============================================================================
// state.c — конечный автомат инвертора, защиты, лимиты BMS, блокировка.
//
// Два уровня защиты:
//   БЫСТРЫЙ (ISR ADCINT1, 10 кГц): перегрузка по току, компаратор GPIO13,
//     перегрев — немедленный вызов State_FaultFromIsr().
//   МЕДЛЕННЫЙ (State_Update, main-цикл): таймауты CAN, блокировка, лимиты.
//==============================================================================
#include "F2806x_Device.h"
#include "params.h"
#include "state.h"
#include "foc.h"

static SysMode  mode = MODE_OFF;
static Uint32   last_cmd_ms = 0;      // время последней команды момента
static float32  torque_cmd = 0.0f;    // задание момента от CAN, Н·м
static float32  iq_cmd = 0.0f;        // сглаженное задание iq, А
static float32  i_max_bms = 100.0f;   // лимит BMS (общий), А
static Uint16   fault_flags = 0;      // биты аварий (для CAN-отчёта)
static Uint16   lock_flag = 0;        // 1 = заблокирован (0x1011EFA1)

extern volatile Uint32 g_ms_tick;     // 1 мс тик (наращивается в ISR)

//------------------------------------------------------------------------------
void State_Init(void)
{
    mode = MODE_OFF;
    last_cmd_ms = 0;
    torque_cmd = 0.0f;
    iq_cmd = 0.0f;
    i_max_bms = 100.0f;
    fault_flags = 0;
    lock_flag = 0;
}

SysMode State_GetMode(void)      { return mode; }
float32 State_GetTorqueEstimate(void) { return iq_cmd * KT_NM_PER_A; }
Uint16  State_GetFaultFlags(void){ return fault_flags; }
Uint16  State_IsLocked(void)     { return lock_flag; }

//------------------------------------------------------------------------------
// Глушение/разрешение выходов ШИМ.
//   Выключено: AQCSFRC принудительно тянет все шесть ключей в "0".
//   Включено:  AQCSFRC=0, форма сигнала — по AQ/DB (см. App_InitEPwm).
//------------------------------------------------------------------------------
static void Pwm_ForceOutputs(Uint16 off)
{
    if (off) {
        EPwm1Regs.AQCSFRC.bit.CSFA = 1;   // принудительно низкий
        EPwm1Regs.AQCSFRC.bit.CSFB = 1;
        EPwm2Regs.AQCSFRC.bit.CSFA = 1;
        EPwm2Regs.AQCSFRC.bit.CSFB = 1;
        EPwm3Regs.AQCSFRC.bit.CSFA = 1;
        EPwm3Regs.AQCSFRC.bit.CSFB = 1;
    } else {
        EPwm1Regs.AQCSFRC.bit.CSFA = 0;   // работа по событиям AQ
        EPwm1Regs.AQCSFRC.bit.CSFB = 0;
        EPwm2Regs.AQCSFRC.bit.CSFA = 0;
        EPwm2Regs.AQCSFRC.bit.CSFB = 0;
        EPwm3Regs.AQCSFRC.bit.CSFA = 0;
        EPwm3Regs.AQCSFRC.bit.CSFB = 0;
    }
}

//------------------------------------------------------------------------------
// Смена режима. OFF/FAULT -> ШИМ закрыт, ссылки обнулены.
//------------------------------------------------------------------------------
void State_SetMode(SysMode m)
{
    if (m == mode) return;

    if (m == MODE_OFF || m == MODE_FAULT) {
        Pwm_ForceOutputs(1);
        Foc_ForceOff();
        torque_cmd = 0.0f;
        iq_cmd = 0.0f;
    }
    mode = m;
}

//------------------------------------------------------------------------------
// Быстрый аварийный останов из ISR. Максимально короткий путь:
// принудительный низ по ключам + фиксация флага + режим FAULT.
//------------------------------------------------------------------------------
void State_FaultFromIsr(void)
{
    Pwm_ForceOutputs(1);
    Foc_ForceOff();
    fault_flags |= 0x08;          // бит3 "перегрузка" (уточняется по источнику)
    mode = MODE_FAULT;
}

//------------------------------------------------------------------------------
// Обработчики CAN ------------------------------------------------------------
//------------------------------------------------------------------------------
// Команда момента (стенд/ICU). Сигнатура:
//   MDH [31:0] — момент, Н·м, Intel (+ привод, - рекуперация);
//   MDL [7:0]  — флаги неисправностей источника команды (любой -> FAULT).
void State_HandleIcuCmd(Uint32 mdl, Uint32 mdh)
{
    Int32 tq = (Int32)mdh;

    last_cmd_ms = g_ms_tick;
    fault_flags = (Uint16)((mdl & 0x7FUL) | (fault_flags & ~0x7FUL));

    if ((mdl & 0x7FUL) != 0) {
        State_SetMode(MODE_FAULT);
        return;
    }
    torque_cmd = (float32)tq;
}

// BMS 0x1008EFF4: старшая половина MDL — максимальный ток, А.
void State_HandleBmsLim(Uint32 mdl, Uint32 mdh)
{
    (void)mdh;
    i_max_bms = (float32)(Uint16)(mdl >> 16);
    if (i_max_bms < 1.0f) i_max_bms = 1.0f;    // защита от нуля/мусора
}

// BMS 0x100818F4: пока используется как общий лимит (см. документ).
void State_HandleBmsDis(Uint32 mdl, Uint32 mdh)
{
    (void)mdh;
    i_max_bms = (float32)(Uint16)(mdl >> 16);
    if (i_max_bms < 1.0f) i_max_bms = 1.0f;
}

// Блокировка контроллера (событие, "Один раз" по матрице): 1 = заблокировано.
void State_HandleVcuLock(Uint32 mdl, Uint32 mdh)
{
    (void)mdl;
    lock_flag = (Uint16)(mdh & 0xFFFFUL);
    if (lock_flag != 0) {
        State_SetMode(MODE_OFF);
    }
}

//------------------------------------------------------------------------------
// Медленная логика (main-цикл, ~1 мс)
//------------------------------------------------------------------------------
static void State_PollFaults(void)
{
#ifdef DBG_W_OUT_ALARM 
    State_SetMode(MODE_RUN);
    return;
#endif

    // 1. Аппаратная авария: компаратор LM2903 на GPIO13 (0 = перегрузка).
    //    Дублируется быстрым опросом в ISR; здесь — на случай, когда ШИМ стоит.
    if ((GpioDataRegs.GPADAT.bit.GPIO13) == 0) {
        State_SetMode(MODE_FAULT);
        return;
    }

    // 2. Таймаут команды момента — только когда крутимся.
    if (mode == MODE_RUN) {
        if ((g_ms_tick - last_cmd_ms) > CAN_TIMEOUT_MS) {
            State_SetMode(MODE_FAULT);
        }
    }
}

//------------------------------------------------------------------------------
void State_Update(void)
{
    State_PollFaults();
    if (mode == MODE_FAULT) return;

    switch (mode) {
    case MODE_OFF:
        // Блокировка снята и аппаратной аварии нет -> READY
        if ((lock_flag == 0) &&
            (GpioDataRegs.GPADAT.bit.GPIO13) != 0) {
            State_SetMode(MODE_READY);
        }
        break;

    case MODE_READY:
        // Пришла ненулевая команда момента -> RUN
        if (torque_cmd > TORQUE_CMD_MIN || torque_cmd < -TORQUE_CMD_MIN) {
            last_cmd_ms = g_ms_tick;
            State_SetMode(MODE_RUN);
        }
        break;

    case MODE_RUN: {
        // Ограничение по BMS
        float32 limit = i_max_bms;
        float32 iq_target;
        float32 step;

        if (limit > IQ_REF_MAX) limit = IQ_REF_MAX;
        iq_target = torque_cmd / KT_NM_PER_A;
        if (iq_target >  limit) iq_target =  limit;
        if (iq_target < -limit) iq_target = -limit;

        // Плавное наращивание задания (шаг за 1 мс вызова)
        step = IQ_SLEW_A_PER_MS;
        if (iq_target > iq_cmd + step)      iq_cmd += step;
        else if (iq_target < iq_cmd - step) iq_cmd -= step;
        else                                iq_cmd = iq_target;

        Foc_SetRefs(0.0f, iq_cmd);

        // Команда снята -> назад в READY (задание обнуляем)
        if (torque_cmd < TORQUE_CMD_MIN && torque_cmd > -TORQUE_CMD_MIN) {
            iq_cmd = 0.0f;
            Foc_SetRefs(0.0f, 0.0f);
            State_SetMode(MODE_READY);
        }
        break;
    }

    case MODE_FAULT:
    default:
        // Выход из FAULT — только снятием аппаратной аварии и по питанию
        break;
    }
}
