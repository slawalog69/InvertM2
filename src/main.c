//==============================================================================
// main.c — точка входа. Последовательность инициализации — СТАНДАРТ TI
// (как в примерах C2000Ware device_support\f2806x):
//
//   InitSystem      (собственная обёртка: watchdog off, кварц 10 МГц,
//                    PLL 18/2 = 90 МГц, тактирование периферии, Device_cal)
//   App_InitGpio    (мультиплексоры: ePWM1-3, CAN, SCI, GPIO13)
//   MemCopy+InitFlash (ramfuncs в RAM, wait-states флеша на 90 МГц)
//   InitAdc         (TI: калибровка из OTP, питание АЦП) + настройка SOC
//   InitEPwm        (3 фазы, up-down 10 кГц, dead-time, SOC-триггер)
//   InitCan         (250 кбит/с, ящики матрицы JRYG)
//   InitPieCtrl/InitPieVectTable, PieVectTable.ADCINT1 = &FocIsr, EINT
//
// После запуска main-цикл занимается только медленной работой:
// CAN-приём, автомат состояний, периодическая передача телеметрии.
// Всё быстрое — в прерывании FocIsr() (см. isr.c).
//==============================================================================
#include "F2806x_Device.h"
#include "F2806x_Examples.h"   // DSP28_PLLCR/DSP28_DIVSEL, прототипы TI (InitPll, InitFlash...)
#include "params.h"
#include "foc.h"
#include "can.h"
#include "state.h"

extern __interrupt void FocIsr(void);
extern volatile Uint32  g_ms_tick;   // тик 1 мс (наращивается в isr.c)
extern Uint16 RamfuncsLoadStart;
extern Uint16 RamfuncsLoadEnd;
extern Uint16 RamfuncsRunStart;

// Копировщик секций загрузки в RAM (для F2806x в C2000Ware отдельного файла
// нет — стандартная реализация TI из соседних семейств, дословно).
void MemCopy(Uint16 *SourceAddr, Uint16 *SourceEndAddr, Uint16 *DestAddr)
{
    while (SourceAddr < SourceEndAddr) {
        *DestAddr++ = *SourceAddr++;
    }
}

//------------------------------------------------------------------------------
// Тактирование: стандарт TI, но от ВНЕШНЕГО кварца 10 МГц (X1/X2),
// а не от внутреннего осциллятора — точность нужна для CAN.
//------------------------------------------------------------------------------
static void InitSystem(void)
{
    DisableDog();

    // Калибровка АЦП/осцилляторов из OTP (Device_cal, 0x3D7C80):
    // обязана выполняться при включённом тактировании АЦП.
    EALLOW;
    SysCtrlRegs.PCLKCR0.bit.ADCENCLK = 1;
    (*Device_cal)();
    SysCtrlRegs.PCLKCR0.bit.ADCENCLK = 0;
    EDIS;

    XtalOscSel();                              // источник OSCCLK — кварц X1/X2
    InitPll(DSP28_PLLCR, DSP28_DIVSEL);        // 10 МГц * 18 / 2 = 90 МГц
    InitPeripheralClocks();                    // PCLKCR0/1/3: ePWM, ADC, eCAN, SCI
}

//------------------------------------------------------------------------------
// GPIO: ePWM1..3 (GPIO0-5), CAN (GPIO30/31), SCI-A (GPIO28/29),
// GPIO13 — вход аппаратной аварии (компаратор LM2903).
//------------------------------------------------------------------------------
static void App_InitGpio(void)
{
    EALLOW;

    // --- Силовые ШИМ-выходы GPIO0..5 -> EPWM1A/1B..3A/3B (mux = 1) ---
    GpioCtrlRegs.GPAPUD.bit.GPIO0 = 1;         // подтяжки на выходах ключей не нужны
    GpioCtrlRegs.GPAPUD.bit.GPIO1 = 1;
    GpioCtrlRegs.GPAPUD.bit.GPIO2 = 1;
    GpioCtrlRegs.GPAPUD.bit.GPIO3 = 1;
    GpioCtrlRegs.GPAPUD.bit.GPIO4 = 1;
    GpioCtrlRegs.GPAPUD.bit.GPIO5 = 1;
    GpioCtrlRegs.GPAMUX1.bit.GPIO0  = 1;
    GpioCtrlRegs.GPAMUX1.bit.GPIO1  = 1;
    GpioCtrlRegs.GPAMUX1.bit.GPIO2  = 1;
    GpioCtrlRegs.GPAMUX1.bit.GPIO3  = 1;
    GpioCtrlRegs.GPAMUX1.bit.GPIO4  = 1;
    GpioCtrlRegs.GPAMUX1.bit.GPIO5  = 1;
    GpioCtrlRegs.GPADIR.bit.GPIO0   = 1;
    GpioCtrlRegs.GPADIR.bit.GPIO1   = 1;
    GpioCtrlRegs.GPADIR.bit.GPIO2   = 1;
    GpioCtrlRegs.GPADIR.bit.GPIO3   = 1;
    GpioCtrlRegs.GPADIR.bit.GPIO4   = 1;
    GpioCtrlRegs.GPADIR.bit.GPIO5   = 1;

    // --- CAN-A: GPIO30 = CANRXA, GPIO31 = CANTXA (mux = 1, по TI) ---
    GpioCtrlRegs.GPAPUD.bit.GPIO30 = 0;        // подтяжка на RX включена
    GpioCtrlRegs.GPAPUD.bit.GPIO31 = 0;
    GpioCtrlRegs.GPAMUX2.bit.GPIO30 = 1;
    GpioCtrlRegs.GPAMUX2.bit.GPIO31 = 1;

    // --- SCI-A (сервисный UART, заглушка): GPIO28 = RX, GPIO29 = TX ---
    GpioCtrlRegs.GPAPUD.bit.GPIO28 = 0;
    GpioCtrlRegs.GPAPUD.bit.GPIO29 = 0;
    GpioCtrlRegs.GPAMUX2.bit.GPIO28 = 1;
    GpioCtrlRegs.GPAMUX2.bit.GPIO29 = 1;

    // --- GPIO13 — вход аварии (mux=0 по сбросу, подтяжка включена) ---
    GpioCtrlRegs.GPADIR.bit.GPIO13 = 0;

    EDIS;
}

//------------------------------------------------------------------------------
// ePWM1/2/3: up-down (центрированный), 10 кГц, синхронный старт, dead-time.
// Конвенция: заполнение верхнего ключа = CMPA/TBPRD (см. foc.c).
// ePWM1 — мастер (SYNCO по TBCTR=0); ePWM2/3 — ведомые (SYNCI, TBPHS=0).
//------------------------------------------------------------------------------
static void App_InitEPwm(void)
{
    //----------------------------------------- ePWM1 (фаза A) — мастер
    EPwm1Regs.TBCTL.bit.CTRMODE   = 2;         // TB_COUNT_UPDOWN
    EPwm1Regs.TBCTL.bit.HSPCLKDIV = 0;         // TBCLK = SYSCLK = 90 МГц
    EPwm1Regs.TBCTL.bit.CLKDIV    = 0;
    EPwm1Regs.TBCTL.bit.PHSEN     = 0;
    EPwm1Regs.TBCTL.bit.SYNCOSEL  = 1;         // SYNCOUT по TBCTR = 0
    EPwm1Regs.TBPRD = PWM_PERIOD;
    EPwm1Regs.TBPHS.all = 0;
    EPwm1Regs.CMPCTL.bit.LOADAMODE = 0;        // загрузка CMPA на TBCTR = 0
    EPwm1Regs.CMPCTL.bit.LOADBMODE = 0;
    EPwm1Regs.CMPA.half.CMPA = PWM_PERIOD / 2; // старт: 50 % (нулевой вектор)

    //----------------------------------------- ePWM2 (фаза B) — ведомый
    EPwm2Regs.TBCTL.bit.CTRMODE   = 2;
    EPwm2Regs.TBCTL.bit.HSPCLKDIV = 0;
    EPwm2Regs.TBCTL.bit.CLKDIV    = 0;
    EPwm2Regs.TBCTL.bit.PHSEN     = 1;         // загрузка фазы от SYNCI
    EPwm2Regs.TBCTL.bit.SYNCOSEL  = 0;         // транслировать SYNC дальше
    EPwm2Regs.TBPRD = PWM_PERIOD;
    EPwm2Regs.TBPHS.all = 0;
    EPwm2Regs.CMPCTL.bit.LOADAMODE = 0;
    EPwm2Regs.CMPCTL.bit.LOADBMODE = 0;
    EPwm2Regs.CMPA.half.CMPA = PWM_PERIOD / 2;

    //----------------------------------------- ePWM3 (фаза C) — ведомый
    EPwm3Regs.TBCTL.bit.CTRMODE   = 2;
    EPwm3Regs.TBCTL.bit.HSPCLKDIV = 0;
    EPwm3Regs.TBCTL.bit.CLKDIV    = 0;
    EPwm3Regs.TBCTL.bit.PHSEN     = 1;
    EPwm3Regs.TBCTL.bit.SYNCOSEL  = 0;
    EPwm3Regs.TBPRD = PWM_PERIOD;
    EPwm3Regs.TBPHS.all = 0;
    EPwm3Regs.CMPCTL.bit.LOADAMODE = 0;
    EPwm3Regs.CMPCTL.bit.LOADBMODE = 0;
    EPwm3Regs.CMPA.half.CMPA = PWM_PERIOD / 2;

    //----------------------------------------- события AQ (общая для всех):
    // ZRO=1 (set на TBCTR=0), CAU=2 (clear на CMPA вверх), CAD=1 (set на CMPA
    // вниз) -> верхний ключ открыт в интервале CMPA/TBPRD, симметрично ZRO.
    EPwm1Regs.AQCTLA.all = 0x0061;
    EPwm2Regs.AQCTLA.all = 0x0061;
    EPwm3Regs.AQCTLA.all = 0x0061;

    //----------------------------------------- Dead-band: AHC из EPWMxA
    // IN_MODE=0 (оба фронта от A), POLSEL=2 (B инвертирован),
    // OUT_MODE=3 (задержка обоих) -> пара A/B без сквозных токов.
    EPwm1Regs.DBCTL.bit.IN_MODE  = 0;
    EPwm1Regs.DBCTL.bit.POLSEL   = 2;          // DB_ACTV_HIC
    EPwm1Regs.DBCTL.bit.OUT_MODE = 3;          // DB_FULL_ENABLE
    EPwm1Regs.DBRED = PWM_DEADTIME_TB;
    EPwm1Regs.DBFED = PWM_DEADTIME_TB;
    EPwm2Regs.DBCTL.bit.IN_MODE  = 0;
    EPwm2Regs.DBCTL.bit.POLSEL   = 2;
    EPwm2Regs.DBCTL.bit.OUT_MODE = 3;
    EPwm2Regs.DBRED = PWM_DEADTIME_TB;
    EPwm2Regs.DBFED = PWM_DEADTIME_TB;
    EPwm3Regs.DBCTL.bit.IN_MODE  = 0;
    EPwm3Regs.DBCTL.bit.POLSEL   = 2;
    EPwm3Regs.DBCTL.bit.OUT_MODE = 3;
    EPwm3Regs.DBRED = PWM_DEADTIME_TB;
    EPwm3Regs.DBFED = PWM_DEADTIME_TB;

    //----------------------------------------- Trip-zone: по событию TZ ключи в 0
    EPwm1Regs.TZSEL.all = 0;                   // внешние TZ не задействованы
    EPwm2Regs.TZSEL.all = 0;
    EPwm3Regs.TZSEL.all = 0;
    EPwm1Regs.TZCTL.bit.TZA = 2;               // force low
    EPwm1Regs.TZCTL.bit.TZB = 2;
    EPwm2Regs.TZCTL.bit.TZA = 2;
    EPwm2Regs.TZCTL.bit.TZB = 2;
    EPwm3Regs.TZCTL.bit.TZA = 2;
    EPwm3Regs.TZCTL.bit.TZB = 2;

    //----------------------------------------- Триггер АЦП: ePWM1 SOCA
    EPwm1Regs.ETSEL.bit.SOCASEL = 2;           // событие: TBCTR = PRD
    EPwm1Regs.ETSEL.bit.SOCAEN  = 1;           // разрешить SOCA
    EPwm1Regs.ETPS.bit.SOCAPRD  = 1;           // на каждом событии
    EPwm1Regs.ETCLR.bit.SOCA    = 1;           // сбросить возможный флаг

    //----------------------------------------- Старт с закрытыми ключами:
    // принудительный "0" по всем выходам до перевода в READY (state.c).
    EPwm1Regs.AQCSFRC.bit.CSFA = 1;
    EPwm1Regs.AQCSFRC.bit.CSFB = 1;
    EPwm2Regs.AQCSFRC.bit.CSFA = 1;
    EPwm2Regs.AQCSFRC.bit.CSFB = 1;
    EPwm3Regs.AQCSFRC.bit.CSFA = 1;
    EPwm3Regs.AQCSFRC.bit.CSFB = 1;
}

//------------------------------------------------------------------------------
// АЦП: питание/калибровка по TI InitAdc(), затем 5 каналов:
//   SOC0=B0 ток A, SOC1=B1 ток B, SOC2=A0 sin, SOC3=A1 cos, SOC4=A2 темп.
// Все SOC — от ePWM1 SOCA; ADCINT1 — по завершении SOC4 (EOC4).
//------------------------------------------------------------------------------
static void App_InitAdc(void)
{
    InitAdc();                                 // TI: Device_cal уже вызван,
                                               // питание + задержки + CLKDIV2
    // Последовательный режим (не одновременный)
    AdcRegs.ADCSAMPLEMODE.bit.SIMULEN0 = 0;

    // Каналы, триггер (5 = ePWM1 SOCA) и окно выборки
    AdcRegs.ADCSOC0CTL.bit.CHSEL  = 8;         // ADCINB0 — ток фазы A
    AdcRegs.ADCSOC0CTL.bit.TRIGSEL = 5;
    AdcRegs.ADCSOC0CTL.bit.ACQPS  = ADC_ACQPS;

    AdcRegs.ADCSOC1CTL.bit.CHSEL  = 9;         // ADCINB1 — ток фазы B
    AdcRegs.ADCSOC1CTL.bit.TRIGSEL = 5;
    AdcRegs.ADCSOC1CTL.bit.ACQPS  = ADC_ACQPS;

    AdcRegs.ADCSOC2CTL.bit.CHSEL  = 0;         // ADCINA0 — sin положения
    AdcRegs.ADCSOC2CTL.bit.TRIGSEL = 5;
    AdcRegs.ADCSOC2CTL.bit.ACQPS  = ADC_ACQPS;

    AdcRegs.ADCSOC3CTL.bit.CHSEL  = 1;         // ADCINA1 — cos положения
    AdcRegs.ADCSOC3CTL.bit.TRIGSEL = 5;
    AdcRegs.ADCSOC3CTL.bit.ACQPS  = ADC_ACQPS;

    AdcRegs.ADCSOC4CTL.bit.CHSEL  = 2;         // ADCINA2 — температура
    AdcRegs.ADCSOC4CTL.bit.TRIGSEL = 5;
    AdcRegs.ADCSOC4CTL.bit.ACQPS  = ADC_ACQPS;

    // ADCINT1 по завершении последнего канала (EOC4)
    AdcRegs.INTSEL1N2.bit.INT1SEL   = 4;
    AdcRegs.INTSEL1N2.bit.INT1E     = 1;
    AdcRegs.INTSEL1N2.bit.INT1CONT  = 0;       // требуем сброс флага в ISR
    AdcRegs.ADCINTFLGCLR.bit.ADCINT1 = 1;
}

//------------------------------------------------------------------------------
// PIE: стандартная инициализация TI + вектор ADCINT1 -> FocIsr.
//------------------------------------------------------------------------------
static void App_InitPie(void)
{
    DINT;                                      // запрет прерываний на время setup

    InitPieCtrl();                             // TI (PIECTRL, очистка IER/PIEIER)
    IER = 0x0000;
    IFR = 0x0000;
    InitPieVectTable();                        // TI (заполнение PIE RAM векторами)

    EALLOW;
    PieVectTable.ADCINT1 = &FocIsr;            // наш обработчик (PIE 1.1)
    EDIS;

    PieCtrlRegs.PIEIER1.bit.INTx1 = 1;         // разрешить INT1.1 (ADCINT1)
    IER |= M_INT1;                             // разрешить группу 1 на CPU
    EINT;                                      // глобальное разрешение
    ERTM;          					   // Enable Global realtime interrupt DBGM
}

//==============================================================================
void main(void)
{
    Uint32 last_stat_ms = 0;
    Uint32 last_tq_ms   = 0;
    Uint32 last_mode_ms = 0;

    //--- Инициализация (прерывания запрещены) ---
    InitSystem();                              // клоки 90 МГц, периферия, калибровка
    App_InitGpio();
    // MemCopy(&RamfuncsLoadStart, &RamfuncsLoadEnd, &RamfuncsRunStart);
    InitFlash();                               // wait-states флеша + ramfuncs активны
    // Foc_Init();
    // State_Init();
    // App_InitEPwm();                            // ШИМ стоит (ключи закрыты)
    App_InitAdc();
//   if(  Can_Init() != 0) {
//     // error ini CAN
//     #ifndef DEBUG_W_OUT_CAN  
//        while(1){};
//     #endif
//   };
    App_InitPie();                             // после этого работает FocIsr @10кГц

    while(1){

    };

    State_SetMode(MODE_OFF);

    //--- Главный цикл: только медленная работа ---
    while (1) {
    #ifndef DEBUG_W_OUT_CAN  
        Can_Poll();                            // приём CAN
    #endif
        State_Update();                        // автомат состояний, лимиты

        if ((g_ms_tick - last_stat_ms) >= CAN_TX_STAT_MS) {   // 20 мс
           
    #ifndef DEBUG_W_OUT_CAN  
     Can_SendStatus();
    #endif
            last_stat_ms = g_ms_tick;
        }
        if ((g_ms_tick - last_tq_ms) >= CAN_TX_TQ_MS) {       // 150 мс
           
    #ifndef DEBUG_W_OUT_CAN  
     Can_SendTorque();
    #endif
            last_tq_ms = g_ms_tick;
        }
        if ((g_ms_tick - last_mode_ms) >= CAN_TX_MODE_MS) {   // 150 мс
    
    #ifndef DEBUG_W_OUT_CAN  
            Can_SendMode();
    #endif
            last_mode_ms = g_ms_tick;
        }
    }
}
