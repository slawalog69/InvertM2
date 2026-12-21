//==============================================================================
// foc.h — векторное управление (FoC) и SVPWM
//==============================================================================
#ifndef FOC_H
#define FOC_H

#include "F2806x_Device.h"

typedef struct {
    // --- измерения ---
    float32 ia, ib, ic;        // фазные токи, А
    float32 theta;             // угол ротора, рад (0..2pi)
    float32 sin_t, cos_t;      // синус/косинус угла
    float32 speed_rpm;         // оценка скорости (для CAN-отчёта)

    // --- координаты dq ---
    float32 id, iq;            // обратная связь токов
    float32 id_ref, iq_ref;    // задания (устанавливает state.c)

    // --- регуляторы ---
    float32 vd, vq;            // выходы ПИ
    float32 id_integ, iq_integ;// интегралы ПИ

    // --- выходы ШИМ (заполнения 0..1) ---
    float32 da, db, dc;
} FOC_VARS;

void    Foc_Init(void);
void    Foc_Step(void);                       // один такт — вызывать из ISR
void    Foc_SetRefs(float32 id_ref, float32 iq_ref);
void    Foc_ForceOff(void);                   // обнулить выходы и интегралы
void    Foc_SetTempC(float32 t);              // температура (обновляет isr.c)
float32 Foc_GetTempC(void);                   // последняя температура, °C
float32 Foc_GetIq(void);
float32 Foc_GetId(void);
float32 Foc_GetIa(void);
float32 Foc_GetIb(void);
float32 Foc_GetIc(void);
float32 Foc_GetSpeedRpm(void);

#endif // FOC_H
