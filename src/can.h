//==============================================================================
// can.h — CAN-связь по матрице JRYG-M2 (eCAN-A, 250 кбит/с, расширенные ID)
//==============================================================================
#ifndef CAN_H
#define CAN_H

#include "F2806x_Device.h"

int Can_Init(void);
void Can_Poll(void);              // разбор принятых ящиков (вызвать из main-цикла)
void Can_SendStatus(void);        // 0x100817EF — телеметрия, каждые 20 мс
void Can_SendTorque(void);        // 0x100855EF — оценка момента/аварии, 150 мс
void Can_SendMode(void);          // 0x18C050EF — обратная связь режима, 150 мс

#endif // CAN_H
