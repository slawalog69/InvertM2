/* =====================================================================
   28062_app.cmd — карта памяти TMS320F28062 для приложения инвертора.

   База — стандартный F28062.cmd из C2000Ware (device_support\f2806x),
   добавлены:
     - секции таблиц из дампа клона (.tables_svpwm -> FLASHD,
       .tables_setpoints -> FLASHE) на адресах оригинала;
     - секция ramfuncs (FOC/ISR исполняются из RAM) LOAD=FLASHC RUN=RAML0;
     - .text в FLASHA (0x3F6000), чтобы не трогать область загрузчика
       клона 0x3E8000-0x3EBFFF и приложение клона 0x3EC000-0x3EDFFF.

   Вместе с этим файлом в линкер передаётся device\F2806x_Headers_nonBIOS.cmd
   (раскладка структур периферии — стандарт TI).
   ===================================================================== */

MEMORY
{
PAGE 0:   /* Программная память */
   RAML0       : origin = 0x008000, length = 0x000800   /* SARAM L0: ramfuncs RUN */
   OTP         : origin = 0x3D7800, length = 0x000400   /* OTP (заводская калибровка АЦП) */

   FLASHH      : origin = 0x3E8000, length = 0x002000   /* НЕ ТРОГАЕМ: загрузчик клона */
   FLASHG      : origin = 0x3EA000, length = 0x002000   /* НЕ ТРОГАЕМ: загрузчик клона */
   FLASHF      : origin = 0x3EC000, length = 0x002000   /* НЕ ТРОГАЕМ: приложение клона */
   FLASHE      : origin = 0x3EE000, length = 0x002000   /* таблицы уставок (дамп) */
   FLASHD      : origin = 0x3F0000, length = 0x002000   /* SVPWM-таблица (дамп) */
   FLASHC      : origin = 0x3F2000, length = 0x002000   /* LOAD ramfuncs */
   FLASHA      : origin = 0x3F6000, length = 0x001F80   /* код приложения */

   BEGIN       : origin = 0x3F7FF6, length = 0x000002   /* вход boot-to-flash */
   CSM_PWL_P0  : origin = 0x3F7FF8, length = 0x000008   /* пароль CSM */

   FPUTABLES   : origin = 0x3FD590, length = 0x0006A0   /* FPU-таблицы Boot ROM */
   ROM         : origin = 0x3FF3B0, length = 0x000C10   /* Boot ROM */
   RESET       : origin = 0x3FFFC0, length = 0x000002
   VECTORS     : origin = 0x3FFFC2, length = 0x00003E

PAGE 1:   /* Данные */
   BOOT_RSVD   : origin = 0x000000, length = 0x000050   /* стек Boot ROM */
   RAMM0       : origin = 0x000050, length = 0x0003B0
   RAMM1       : origin = 0x000400, length = 0x000400   /* стек приложения */
   RAML1       : origin = 0x008800, length = 0x000400
   RAML2       : origin = 0x008C00, length = 0x000400
   RAML3       : origin = 0x009000, length = 0x001000
   RAML4       : origin = 0x00A000, length = 0x002000
   RAML5       : origin = 0x00C000, length = 0x002000
   USB_RAM     : origin = 0x040000, length = 0x000800
   FLASHB      : origin = 0x3F4000, length = 0x002000
}

SECTIONS
{
   /* --- Программа ---------------------------------------------------------- */
   codestart           : > BEGIN,  PAGE = 0        /* LB _c_int00 после сброса */
   .text               : > FLASHA, PAGE = 0
   ramfuncs            : LOAD = FLASHC,
                         RUN   = RAML0,
                         LOAD_START(_RamfuncsLoadStart),
                         LOAD_END(_RamfuncsLoadEnd),
                         RUN_START(_RamfuncsRunStart),
                         LOAD_SIZE(_RamfuncsLoadSize),
                         PAGE = 0               /* Foc_Step/FocIsr/InitFlash */

   /* --- Константы и инициализация ------------------------------------------ */
   .cinit              : > FLASHA, PAGE = 0
   .pinit              : > FLASHA, PAGE = 0
   .switch             : > FLASHA, PAGE = 0
   .econst             : > FLASHA, PAGE = 0
   .reset              : > RESET,  PAGE = 0, TYPE = DSECT
   vectors             : > VECTORS, PAGE = 0, TYPE = DSECT

   /* --- Таблицы из дампа клон-прошивки (адреса оригинала) ------------------- */
   .tables_svpwm       : > FLASHD, PAGE = 0
   .tables_setpoints   : > FLASHE, PAGE = 0

   /* --- Данные -------------------------------------------------------------- */
   .bss                : > RAML5,  PAGE = 1
   .ebss               : > RAML5,  PAGE = 1
   .esysmem            : > RAML2,  PAGE = 1
   .stack              : > RAMM1,  PAGE = 1

   /* --- Таблицы FPU Boot ROM (без загрузки) --------------------------------- */
   FPUmathTables       : > FPUTABLES, PAGE = 0, TYPE = NOLOAD
}
