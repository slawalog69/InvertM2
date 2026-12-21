//==============================================================================
// can.c — eCAN-A: 250 кбит/с, кадры расширенные 29 бит (J1939-подобная матрица).
//
// Направления и ID подтверждены двумя независимыми источниками:
//   1) дизассемблер клона prog.out: MSGID записываются с битом IDE
//      (0x900855EF, 0x900817EF, 0x98C050EF, 0x9008EFF4, 0x9011EFA1),
//      а функции загрузчика выставляют CANTRS и ждут CANTA по ящикам 0/1/2
//      (то есть 0x100855EF/0x100817EF/0x18C050EF ПЕРЕДАЮТСЯ контроллером);
//   2) разбор J1939: младший байт ID = адрес источника (SA); 0xEF = MCU.
//
// Все обращения к регистрам eCAN — 32-битные (требование eCAN).
//==============================================================================
#include "F2806x_Device.h"
#include "params.h"
#include "can.h"
#include "state.h"
#include "foc.h"

//------------------------------------------------------------------------------
// Базовый указатель на поля ящика n: [0]=MSGID [1]=MSGCTRL [2]=MDL [3]=MDH.
// (структура ECAN_MBOXES в заголовке — 32 смежных ящика по 4 слова Uint32)
//------------------------------------------------------------------------------
static volatile Uint32 *Mbx(Uint16 n)
{
    return (volatile Uint32 *)&ECanaMboxes + (Uint32)n * 4UL;
}

//------------------------------------------------------------------------------
// Инициализация eCAN-A. Вызывается из main() ДО включения прерываний.
//------------------------------------------------------------------------------
int Can_Init(void)
{
    Uint32 i;
    int Err = 0;
    // Пины CAN уже замультиплексированы в App_InitGpio() (GPIO30/31).
    ECanaRegs.CANTIOC.bit.TXFUNC = 1;       // CANTXA — выход передатчика
    ECanaRegs.CANRIOC.bit.RXFUNC = 1;       // CANRXA — вход приёмника

    // На время конфигурации отключить все ящики
    ECanaRegs.CANME.all = 0;

    // --- Битрейт: только через CCR=1 -> ожидание CCE=1 -> CANBTC -> CCR=0 ----
    ECanaRegs.CANMC.bit.CCR = 1;
    while (ECanaRegs.CANES.bit.CCE != 1) { }    // ждём разрешение смены конфиг.

    ECanaRegs.CANBTC.all = CAN_BTC_VALUE;       // 250 кбит/с (см. params.h)

    ECanaRegs.CANMC.bit.CCR = 0;

    int wait = 100000000;
    while (ECanaRegs.CANES.bit.CCE == 1) {
        if(--wait  == 0) return -1;

     }    // ждём выхода из режима конфиг.

    // --- Режим контроллера ----------------------------------------------------
    // DBO=1 — порядок байтов данных Intel (байт 0 = младшие биты MDL),
    // как заявлено в матрице JRYG. STB/ABO/самоприём — выключены.
    ECanaRegs.CANMC.bit.DBO = 1;

    // --- Конфигурация ящиков (CANME=0, запись разрешена) ----------------------
    // Формат MSGID: [31]=IDE(1=расширенный) [30]=AME [29]=AAM [28:0]=ID
    Mbx(MBOX_TX_TQ)[0]      = CAN_ID_TX_TQ      | CAN_IDE;
    Mbx(MBOX_TX_TQ)[1]      = 8;                // DLC=8, RTR=0
    Mbx(MBOX_TX_STAT)[0]    = CAN_ID_TX_STAT    | CAN_IDE;
    Mbx(MBOX_TX_STAT)[1]    = 8;
    Mbx(MBOX_TX_MODE)[0]    = CAN_ID_TX_MODE    | CAN_IDE;
    Mbx(MBOX_TX_MODE)[1]    = 8;

    Mbx(MBOX_RX_CMD)[0]     = CAN_ID_RX_CMD     | CAN_IDE;
    Mbx(MBOX_RX_BMS_LIM)[0] = CAN_ID_RX_BMS_LIM | CAN_IDE;
    Mbx(MBOX_RX_LOCK)[0]    = CAN_ID_RX_LOCK    | CAN_IDE;
    Mbx(MBOX_RX_BMS_DIS)[0] = CAN_ID_RX_BMS_DIS | CAN_IDE;

    // Направление: TX — ящики 0,1,2; RX — ящики 3,16,17,18
    ECanaRegs.CANMD.all = CAN_MD_MASK | CAN_MD_RX_CMD;
    // Разрешение ящиков
    ECanaRegs.CANME.all = CAN_ME_MASK;

    // Сбросить накопленные флаги (запись 1 очищает)
    ECanaRegs.CANTA.all    = 0xFFFFFFFF;    // подтверждения передачи
    ECanaRegs.CANRMP.all   = 0xFFFFFFFF;    // принятые сообщения
    ECanaRegs.CANGIF0.all  = 0xFFFFFFFF;
    ECanaRegs.CANGIF1.all  = 0xFFFFFFFF;

    // Дать контроллеру войти в шину (нормализация после Init)
    wait = 100000000;
    while(--wait) { };
    return 0;
}

//------------------------------------------------------------------------------
// Отправка сообщения через ящик (без блокировки):
//   если предыдущая передача ещё не завершена — сообщение пропускается,
//   оно будет отправлено в следующем периоде (периодика в main-цикле).
//   Возврат: 1 — отправлено/запланировано, 0 — ящик занят.
//------------------------------------------------------------------------------
static Uint16 Can_Tx(Uint16 mbox, Uint32 mdl, Uint32 mdh)
{
    Uint32 bit = 1UL << mbox;

    if (ECanaRegs.CANTRS.all & bit) {
        return 0;                            // предыдущий кадр ещё в шине
    }
    ECanaRegs.CANTA.all = bit;               // сбросить флаг завершения
    Mbx(mbox)[2] = mdl;                      // Intel: байт0 = MDL[7:0]
    Mbx(mbox)[3] = mdh;
    ECanaRegs.CANTRS.all = bit;              // запрос передачи
    return 1;
}

//------------------------------------------------------------------------------
// Опрос приёмных ящиков. Флаг RMP каждого ящика снимается записью 1.
// Разбор полей — в state.c (обработчики State_Handle*).
//------------------------------------------------------------------------------
void Can_Poll(void)
{
    Uint32 rmp = ECanaRegs.CANRMP.all;
    Uint32 mdl, mdh;

    if (rmp & (1UL << MBOX_RX_CMD)) {
        mdl = Mbx(MBOX_RX_CMD)[2];
        mdh = Mbx(MBOX_RX_CMD)[3];
        State_HandleIcuCmd(mdl, mdh);
        ECanaRegs.CANRMP.all = (1UL << MBOX_RX_CMD);
    }
    if (rmp & (1UL << MBOX_RX_BMS_LIM)) {
        mdl = Mbx(MBOX_RX_BMS_LIM)[2];
        mdh = Mbx(MBOX_RX_BMS_LIM)[3];
        State_HandleBmsLim(mdl, mdh);
        ECanaRegs.CANRMP.all = (1UL << MBOX_RX_BMS_LIM);
    }
    if (rmp & (1UL << MBOX_RX_LOCK)) {
        mdl = Mbx(MBOX_RX_LOCK)[2];
        mdh = Mbx(MBOX_RX_LOCK)[3];
        State_HandleVcuLock(mdl, mdh);
        ECanaRegs.CANRMP.all = (1UL << MBOX_RX_LOCK);
    }
    if (rmp & (1UL << MBOX_RX_BMS_DIS)) {
        mdl = Mbx(MBOX_RX_BMS_DIS)[2];
        mdh = Mbx(MBOX_RX_BMS_DIS)[3];
        State_HandleBmsDis(mdl, mdh);
        ECanaRegs.CANRMP.all = (1UL << MBOX_RX_BMS_DIS);
    }
}

//------------------------------------------------------------------------------
// 0x100817EF (20 мс) — телеметрия контроллера.
// Раскладка (масштабы уточнить по живому логу, см. сопроводительный документ):
//   MDL: [15:0] скорость, об/мин | [31:16] температура, °C
//   MDH: [15:0] фазный ток, А    | [17:16] направление (01=вперёд, 10=назад)
//------------------------------------------------------------------------------
void Can_SendStatus(void)
{
    float32 f_tmp  = Foc_GetTempC();
    float32 f_iq   = Foc_GetIq();
    Uint16 speed   = (Uint16)(int16)(int32)Foc_GetSpeedRpm();
    Uint16 temp    = (Uint16)(int16)(int32)(f_tmp >= 0.0f ? f_tmp + 0.5f : f_tmp - 0.5f);
    Uint16 iphase  = (Uint16)(int16)(int32)(f_iq >= 0.0f ? f_iq + 0.5f : f_iq - 0.5f);
    Uint32 dir     = (Foc_GetSpeedRpm() >= 0.0f) ? 1UL : 2UL;

    Can_Tx(MBOX_TX_STAT,
           (Uint32)speed | ((Uint32)temp << 16),
           (Uint32)iphase | (dir << 16));
}

//------------------------------------------------------------------------------
// 0x100855EF (150 мс) — оценка крутящего момента + флаги неисправностей
// (отчёт приборной панели/стенду; формат зеркален команде стенда).
//   MDL: [31:0] момент, Н·м * 10 (знак: + привод, - рекуперация)
//   MDH: [7:0] флаги (бит0 педаль, 1 датчик темп., 2 датчик положения,
//        3 перегрузка, 4 перенапряжение, 5 пониженное, 6 защита вождения)
//------------------------------------------------------------------------------
void Can_SendTorque(void)
{
    float32 tq10 = State_GetTorqueEstimate() * 10.0f;
    Int32  tq    = (Int32)(tq10 >= 0.0f ? tq10 + 0.5f : tq10 - 0.5f);

    Can_Tx(MBOX_TX_TQ, (Uint32)tq, (Uint32)(State_GetFaultFlags() & 0x7FUL));
}

//------------------------------------------------------------------------------
// 0x18C050EF (150 мс) — обратная связь о режиме/блокировке контроллера
//   MDL: [0] 0=разблокирован, 1=заблокирован; [7:1] код режима
//------------------------------------------------------------------------------
void Can_SendMode(void)
{
    Uint32 mode_code = (Uint32)State_GetMode();          // 0=OFF 1=READY 2=RUN 3=FAULT
    Uint32 locked    = State_IsLocked() ? 1UL : 0UL;

    Can_Tx(MBOX_TX_MODE, (mode_code << 1) | locked, 0);
}
