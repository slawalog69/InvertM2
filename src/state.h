//==============================================================================
// state.h — режимы, защита и обработка CAN-команд
//==============================================================================
#ifndef STATE_H
#define STATE_H

#include "F2806x_Device.h"

typedef enum {
    MODE_OFF = 0,     // ШИМ выключен (ключи закрыты), ожидание
    MODE_READY,       // готов к работе, момент = 0
    MODE_RUN,         // отработка момента
    MODE_FAULT        // авария (стоп до сброса питания или снятия аварии)
} SysMode;

// --- режим ---
void    State_Init(void);
void    State_Update(void);                 // медленная логика (main-цикл)
void    State_SetMode(SysMode m);
SysMode State_GetMode(void);

// --- аварийный останов из ISR (быстрый путь) ---
void    State_FaultFromIsr(void);           // глушит ШИМ немедленно

// --- обработчики приёма CAN (вызывает can.c) ---
void    State_HandleIcuCmd(Uint32 mdl, Uint32 mdh);   // команда момента
void    State_HandleBmsLim(Uint32 mdl, Uint32 mdh);   // лимиты BMS 0x1008EFF4
void    State_HandleBmsDis(Uint32 mdl, Uint32 mdh);   // лимиты BMS 0x100818F4
void    State_HandleVcuLock(Uint32 mdl, Uint32 mdh);  // блокировка 0x1011EFA1

// --- данные для CAN-отчётов ---
float32 State_GetTorqueEstimate(void);      // Н·м (по заданию iq)
Uint16  State_GetFaultFlags(void);          // биты флагов (см. Can_SendTorque)
Uint16  State_IsLocked(void);

#endif // STATE_H
