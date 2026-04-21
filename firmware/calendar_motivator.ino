
// Календарь-мотиватор на ELBEAR ACE-NANO.
// Версия v12: обновлены подписи кнопок и добавлены поясняющие комментарии по блокам кода.
// Ниже подключаются стандартные библиотеки для SPI-дисплея, I2C-часов и EEPROM.
#include <SPI.h>
#include <Wire.h>
#include <EEPROM.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ILI9341.h>
#include <RTClib.h>


// Аппаратные пины проекта:
// TFT-дисплей, кнопки пользователя и четыре светодиода индикации.
const uint8_t TFT_CS = 8;
const uint8_t TFT_DC = 4;
const uint8_t TFT_RST = 2;

const uint8_t BTN_PREV = 6;
const uint8_t BTN_NEXT = 7;
const uint8_t BTN_OK = 3;
const uint8_t BTN_MENU = 5;

const uint8_t LED_GREEN = A0;
const uint8_t LED_YELLOW = A1;
const uint8_t LED_RED = A2;
const uint8_t LED_BLUE = A3;


// Параметры поведения интерфейса и анимаций.
const bool FORCE_SET_TIME = false;
const uint32_t DEBOUNCE_MS = 35;
const uint32_t AUTO_SAVE_MS = 1500;
const uint32_t PHRASE_ANIM_ENTRY_MS = 90;
const uint32_t PHRASE_ANIM_IDLE_MS = 65;
const uint32_t PHRASE_ANIM_REPEAT_MS = 3000;
const uint32_t MENU_BLUE_BLINK_MS = 375;


// Базовая палитра интерфейса.
// Фактические цвета на экране позже могут затемняться в зависимости от уровня яркости.
const uint16_t COLOR_BG = ILI9341_BLACK;
const uint16_t COLOR_PANEL = ILI9341_NAVY;
const uint16_t COLOR_BORDER = ILI9341_DARKCYAN;
const uint16_t COLOR_TITLE = ILI9341_WHITE;
const uint16_t COLOR_TEXT = ILI9341_WHITE;
const uint16_t COLOR_ACCENT = ILI9341_CYAN;
const uint16_t COLOR_WARN = ILI9341_YELLOW;
const uint16_t COLOR_GOOD = ILI9341_GREEN;
const uint16_t COLOR_BAD = ILI9341_RED;
const uint16_t COLOR_SOFT = ILI9341_MAGENTA;
const uint16_t COLOR_GRAY = ILI9341_LIGHTGREY;


// Геометрия основных областей экрана.
const int16_t TIME_H_X = 188;
const int16_t TIME_M_X = 232;
const int16_t TIME_S_X = 276;
const int16_t TIME_Y = 45;
const int16_t TIME_BOX_W = 34;
const int16_t TIME_BOX_H = 18;

const int16_t DAY_BLOCK_X = 0;
const int16_t DAY_BLOCK_Y = 32;
const int16_t DAY_BLOCK_W = 176;
const int16_t DAY_BLOCK_H = 46;

const int16_t STATUS_Y = 84;
const int16_t PHRASE_BOX_X = 10;
const int16_t PHRASE_BOX_Y = 132;
const int16_t PHRASE_BOX_W = 300;
const int16_t PHRASE_BOX_H = 84;

const uint8_t MENU_COUNT = 6;
const uint8_t PHRASE_COUNT = 5;


// Глобальные объекты дисплея и RTC.
Adafruit_ILI9341 tft(TFT_CS, TFT_DC, TFT_RST);
RTC_DS3231 rtc;


// Режимы выдачи фраз.
enum PhraseMode {
    MODE_SUPPORT = 0,
    MODE_FOCUS = 1,
    MODE_TONUS = 2
};

enum MoodType {
    MOOD_TIRED = 0,
    MOOD_NORMAL = 1,
    MOOD_ENERGETIC = 2
};

enum SourceType {
    SOURCE_BASE = 0,
    SOURCE_RANDOM = 1
};

enum DayPart {
    DAYPART_MORNING = 0,
    DAYPART_DAY = 1,
    DAYPART_EVENING = 2
};

enum ScreenMode {
    SCREEN_MAIN = 0,
    SCREEN_MENU = 1,
    SCREEN_EDIT_TIME = 2,
    SCREEN_EDIT_DATE = 3
};


// Текущее состояние кнопки с учётом debounce.
struct ButtonState {
    uint8_t pin;
    bool rawState;
    bool stableState;
    uint32_t changedAt;
};


// Настройки, которые сохраняются в EEPROM между перезапусками.
struct PersistData {
    uint8_t magicA;
    uint8_t magicB;
    uint8_t version;
    uint8_t phraseMode;
    uint8_t mood;
    uint8_t source;
    uint8_t animEnabled;
    uint8_t currentPhraseIndex;
    uint8_t brightness;
    uint8_t checksum;
};


// Глобальное состояние интерфейса и сохранённых параметров.
ButtonState btnPrev = {BTN_PREV, HIGH, HIGH, 0};
ButtonState btnNext = {BTN_NEXT, HIGH, HIGH, 0};
ButtonState btnOk = {BTN_OK, HIGH, HIGH, 0};
ButtonState btnMenu = {BTN_MENU, HIGH, HIGH, 0};

PersistData stateData;

bool stateDirty = false;
uint32_t stateChangedAt = 0;

ScreenMode screenMode = SCREEN_MAIN;

uint8_t menuIndex = 0;
uint8_t editField = 0;
int editHour = 0;
int editMinute = 0;
int editDay = 1;
int editMonth = 1;
int editYear = 2026;

int lastHour = -1;
int lastMinute = -1;
int lastSecond = -1;
int lastDateKey = -1;
int lastDayOfWeek = -1;
int lastDayPart = -1;

uint8_t activeBrightnessLevel = 5;
bool activeNightMode = false;
uint8_t lastRenderedBrightnessLevel = 255;
bool lastRenderedNightMode = false;

bool phraseAnimActive = false;
uint16_t phraseRevealCount = 0;
uint16_t phraseRevealTotal = 0;
uint32_t lastPhraseAnimAt = 0;
uint32_t phraseAnimStepMs = PHRASE_ANIM_ENTRY_MS;
uint32_t lastPhraseCycleAt = 0;


// Bitmap-шрифт для русского текста и служебных символов.
const uint8_t RU_FONT[32][5] = {
    {0x7E, 0x09, 0x09, 0x09, 0x7E},
    {0x7F, 0x49, 0x49, 0x49, 0x31},
    {0x7F, 0x49, 0x49, 0x49, 0x36},
    {0x7F, 0x01, 0x01, 0x01, 0x01},
    {0x60, 0x51, 0x4F, 0x41, 0x7F},
    {0x7F, 0x49, 0x49, 0x49, 0x41},
    {0x77, 0x08, 0x7F, 0x08, 0x77},
    {0x41, 0x49, 0x49, 0x49, 0x36},
    {0x7F, 0x10, 0x08, 0x04, 0x7F},
    {0x7D, 0x12, 0x0A, 0x04, 0x7D},
    {0x7F, 0x08, 0x14, 0x22, 0x41},
    {0x60, 0x1E, 0x01, 0x01, 0x7F},
    {0x7F, 0x02, 0x04, 0x02, 0x7F},
    {0x7F, 0x08, 0x08, 0x08, 0x7F},
    {0x3E, 0x41, 0x41, 0x41, 0x3E},
    {0x7F, 0x01, 0x01, 0x01, 0x7F},
    {0x7F, 0x09, 0x09, 0x09, 0x06},
    {0x3E, 0x41, 0x41, 0x41, 0x22},
    {0x01, 0x01, 0x7F, 0x01, 0x01},
    {0x07, 0x48, 0x48, 0x48, 0x3F},
    {0x0E, 0x11, 0x7F, 0x11, 0x0E},
    {0x63, 0x14, 0x08, 0x14, 0x63},
    {0x7F, 0x40, 0x40, 0x40, 0xFF},
    {0x0F, 0x08, 0x08, 0x08, 0x7F},
    {0x7F, 0x40, 0x7F, 0x40, 0x7F},
    {0x7F, 0x40, 0x7F, 0x40, 0xFF},
    {0x03, 0x01, 0x7F, 0x49, 0x36},
    {0x7F, 0x48, 0x30, 0x00, 0x7F},
    {0x7F, 0x48, 0x48, 0x48, 0x30},
    {0x22, 0x41, 0x49, 0x49, 0x3E},
    {0x7F, 0x08, 0x3E, 0x41, 0x3E},
    {0x46, 0x29, 0x19, 0x09, 0x7F}
};

const uint8_t DIGIT_FONT[10][5] = {
    {0x3E, 0x51, 0x49, 0x45, 0x3E},
    {0x00, 0x42, 0x7F, 0x40, 0x00},
    {0x62, 0x51, 0x49, 0x49, 0x46},
    {0x22, 0x41, 0x49, 0x49, 0x36},
    {0x18, 0x14, 0x12, 0x7F, 0x10},
    {0x2F, 0x49, 0x49, 0x49, 0x31},
    {0x3E, 0x49, 0x49, 0x49, 0x32},
    {0x01, 0x71, 0x09, 0x05, 0x03},
    {0x36, 0x49, 0x49, 0x49, 0x36},
    {0x26, 0x49, 0x49, 0x49, 0x3E}
};

const uint8_t GLYPH_COLON[5] = {0x00, 0x36, 0x36, 0x00, 0x00};
const uint8_t GLYPH_COMMA[5] = {0x00, 0x40, 0x20, 0x00, 0x00};
const uint8_t GLYPH_DOT[5] = {0x00, 0x60, 0x60, 0x00, 0x00};
const uint8_t GLYPH_BAR[5] = {0x00, 0x7F, 0x00, 0x00, 0x00};
const uint8_t GLYPH_MINUS[5] = {0x08, 0x08, 0x08, 0x08, 0x08};


// Человекочитаемые названия режимов, состояний и меню.
const char* const modeNames[] = {
    "ПОДДЕРЖКА",
    "ФОКУС",
    "ТОНУС"
};

const char* const moodNames[] = {
    "УСТАЛ",
    "НОРМА",
    "БОДР"
};

const char* const sourceNames[] = {
    "БАЗА",
    "СЛУЧ"
};

const char* const dayPartNames[] = {
    "УТРО",
    "ДЕНЬ",
    "ВЕЧЕР"
};

const char* const dayFullNames[] = {
    "ВОСКРЕСЕНЬЕ",
    "ПОНЕДЕЛЬНИК",
    "ВТОРНИК",
    "СРЕДА",
    "ЧЕТВЕРГ",
    "ПЯТНИЦА",
    "СУББОТА"
};

const char* const menuNames[] = {
    "РЕЖИМ",
    "НАСТРОЕНИЕ",
    "ЧАСЫ",
    "ДАТА",
    "АНИМАЦИЯ",
    "ЯРКОСТЬ"
};

const char* const brightnessNames[] = {
    "1/5",
    "2/5",
    "3/5",
    "4/5",
    "5/5"
};


// Основной набор мотивационных фраз.
// Индексы: [режим][часть дня][настроение][вариант].
const char* const PHRASE_CORE[3][3][3][3] = {
    {
        {
            {
                "НАЧНИ\nБЕЗ СПЕШКИ\nТЕБЕ ХВАТИТ\nЭТОГО ТЕМПА",
                "СЕГОДНЯ\nМОЖНО ИДТИ\nМАЛЕНЬКИМ\nШАГОМ",
                "ДАЙ СЕБЕ\nСПОКОЙНОЕ\nУТРО И\nПЕРВЫЙ ШАГ"
            },
            {
                "СПОКОЙНОЕ\nУТРО\nЭТО УЖЕ\nХОРОШЕЕ НАЧАЛО",
                "НЕ НУЖЕН\nРЫВОК\nНУЖЕН ЯСНЫЙ\nСТАРТ",
                "СЕЙЧАС\nДОСТАТОЧНО\nХОРОШО НАЧАТЬ\nДЕНЬ"
            },
            {
                "ТВОЯ СИЛА\nУЖЕ С ТОБОЙ\nНАПРАВЬ ЕЕ\nВ ДЕЛО",
                "С УТРА\nМОЖНО ЗАДАТЬ\nСИЛЬНЫЙ И\nМЯГКИЙ РИТМ",
                "УТРО\nПОДДЕРЖИВАЕТ\nТЕБЯ БОЛЬШЕ\nЧЕМ КАЖЕТСЯ"
            }
        },
        {
            {
                "СДЕЛАЙ ОДНО\nПОЛЕЗНОЕ\nДЕЛО И\nПЕРЕДОХНИ",
                "ДНЕМ\nМОЖНО ИДТИ\nПО ОДНОМУ\nШАГУ",
                "НЕ ДАВИ\nНА СЕБЯ\nДЕРЖИ МЯГКИЙ\nТЕМП"
            },
            {
                "ДЕРЖИ РОВНЫЙ\nТЕМП И\nНЕ РАСПЫЛЯЙСЯ",
                "СПОКОЙНЫЙ\nПОРЯДОК ДЕЙСТВИЙ\nДАЕТ СИЛУ",
                "СЕРЕДИНА ДНЯ\nЛЮБИТ\nЯСНОСТЬ И\nРОВНЫЙ ХОД"
            },
            {
                "У ТЕБЯ ЕСТЬ\nРЕСУРС ДЛЯ\nСИЛЬНОГО\nПРОДОЛЖЕНИЯ",
                "ЭТА ЧАСТЬ ДНЯ\nПОДХОДИТ\nДЛЯ ХОРОШЕГО\nРЫВКА",
                "СИЛА ДНЯ\nУЖЕ ВНУТРИ\nПУСТЬ ОНА\nПОМОЖЕТ"
            }
        },
        {
            {
                "ВЕЧЕР\nДЛЯ ТИХОГО\nФИНИША И\nОТДЫХА",
                "МОЖНО\nЗАКРЫТЬ ДЕНЬ\nБЕЗ ЛИШНЕГО\nНАПРЯЖЕНИЯ",
                "СЕЙЧАС\nВАЖНЕЕ СПОКОЙНО\nЗАВЕРШИТЬ\nЧЕМ ДОГНАТЬ"
            },
            {
                "СПОКОЙНО\nЗАКРОЙ ДЕНЬ\nИ ОТПУСТИ\nЛИШНЕЕ",
                "ВЕЧЕР\nЛЮБИТ ЯСНЫЙ\nФИНИШ И\nТИШИНУ",
                "РОВНЫЙ ИТОГ\nДНЯ ТОЖЕ\nОЧЕНЬ ХОРОШИЙ\nРЕЗУЛЬТАТ"
            },
            {
                "ЗАКОНЧИ ДЕНЬ\nКРАСИВО\nИ ОСТАВЬ\nСИЛЫ НА ЗАВТРА",
                "ЕСЛИ ЕСТЬ СИЛА\nНАПРАВЬ ЕЕ\nВ АККУРАТНЫЙ\nФИНИШ",
                "ВЕЧЕР МОЖЕТ\nСТАТЬ\nЧИСТОЙ И\nСИЛЬНОЙ ТОЧКОЙ"
            }
        }
    },
    {
        {
            {
                "НЕ ВСЕ СРАЗУ\nВЫБЕРИ\nГЛАВНОЕ\nНА ЭТО УТРО",
                "ОДНА ЗАДАЧА\nУЖЕ ДОСТАТОЧНА\nДЛЯ ХОРОШЕГО\nСТАРТА",
                "СЕЙЧАС\nВАЖНО УВИДЕТЬ\nПЕРВУЮ ЦЕЛЬ\nДНЯ"
            },
            {
                "ОДНА ЦЕЛЬ\nОДИН ФОКУС\nОДИН ШАГ\nПРЯМО СЕЙЧАС",
                "УТРО ЛЮБИТ\nЯСНОСТЬ\nА НЕ ШУМ\nВОКРУГ",
                "НАЧНИ С\nГЛАВНОГО\nИ ДЕНЬ ПОЙДЕТ\nЧИЩЕ"
            },
            {
                "СОБЕРИ\nВНИМАНИЕ\nИ БЕРИ\nПЕРВУЮ ЗАДАЧУ",
                "ТВОЙ ФОКУС\nС УТРА\nМОЖЕТ ДАТЬ\nМНОГО",
                "НАПРАВЬ\nСВЕЖУЮ СИЛУ\nВ ОДНУ ТОЧКУ"
            }
        },
        {
            {
                "УБЕРИ ШУМ\nОСТАВЬ\nОДНУ ЗАДАЧУ\nПЕРЕД СОБОЙ",
                "НЕ НАДО\nДЕРЖАТЬ ВСЕ\nСРАЗУ В ГОЛОВЕ",
                "ДНЕМ\nПОМОГАЕТ\nПРОСТОЙ ФОКУС"
            },
            {
                "ФОКУС\nЛУЧШЕ РЫВКА\nДЕЛАЙ\nПО ПУНКТАМ",
                "РОВНОЕ\nВНИМАНИЕ ДАЕТ\nБОЛЬШЕ ЧЕМ\nСУЕТА",
                "ОДНО ДЕЛО\nДО КОНЦА\nСИЛЬНЕЕ ЧЕМ\nПЯТЬ НАЧАТЫХ"
            },
            {
                "СЕГОДНЯ\nМОЖНО ЗАЙТИ\nГЛУБОКО\nВ РАБОТУ",
                "ЕСЛИ ЕСТЬ СИЛА\nПУСТЬ ОНА\nСОБЕРЕТ\nФОКУС",
                "СЕЙЧАС\nХОРОШЕЕ ВРЕМЯ\nДЛЯ ЧЕТКОЙ\nКОНЦЕНТРАЦИИ"
            }
        },
        {
            {
                "НЕ ТАЩИ\nВСЕ ДО НОЧИ\nЗАВЕРШИ\nГЛАВНОЕ",
                "ВЕЧЕР\nПРОСИТ\nАККУРАТНЫЙ\nФИНИШ",
                "ОСТАВЬ ОДНО\nГЛАВНОЕ ДЕЛО\nИ ЗАКРОЙ ЕГО"
            },
            {
                "ПОДВЕДИ\nИТОГ ДНЯ\nИ ЗАКРОЙ\nНЕ НУЖНОЕ",
                "ЧИСТЫЙ ФИНИШ\nОСВОБОЖДАЕТ\nМЕСТО ДЛЯ\nЗАВТРА",
                "ВЕЧЕРНИЙ\nПОРЯДОК\nУСПОКАИВАЕТ\nГОЛОВУ"
            },
            {
                "ИСПОЛЬЗУЙ\nЭТОТ ВЕЧЕР\nНА ЧЕТКИЙ\nФИНИШ",
                "СИЛЬНЫЙ ФОКУС\nВЕЧЕРОМ\nЛЮБИТ\nКРАТКОСТЬ",
                "ЗАВЕРШИ\nС ТОЧНОСТЬЮ\nИ ОТПУСТИ\nДЕНЬ"
            }
        }
    },
    {
        {
            {
                "РАЗБУДИ\nТЕЛО И УМ\nДАЖЕ МАЛЫЙ\nСТАРТ РАБОТАЕТ",
                "УТРО\nМОЖНО ПОДНЯТЬ\nМЯГКИМ\nДВИЖЕНИЕМ",
                "ПУСТЬ УТРО\nДАСТ ТЕБЕ\nХОТЯ БЫ\nНЕМНОГО ТОНУСА"
            },
            {
                "УТРО ДАНО\nЧТОБЫ ЗАДАТЬ\nХОРОШИЙ\nРИТМ ДНЯ",
                "РОВНАЯ СИЛА\nС УТРА\nДАЕТ ХОД\nВСЕМУ ДНЮ",
                "ДАЙ УТРУ\nНЕМНОГО СВЕТА\nИ ОНО\nОТВЕТИТ"
            },
            {
                "У ТЕБЯ\nБОДРОЕ УТРО\nПУСТЬ ОНО\nДАСТ РАЗГОН",
                "СВЕЖАЯ СИЛА\nС УТРА\nМОЖЕТ СТАТЬ\nОПОРОЙ",
                "ИСПОЛЬЗУЙ\nЭТУ БОДРОСТЬ\nС УМОМ И\nБЕЗ СУЕТЫ"
            }
        },
        {
            {
                "ГЛУБОКИЙ\nВДОХ И\nВЕРНИ СЕБЕ\nТОНУС",
                "ДНЕМ\nМОЖНО ПОДНЯТЬ\nСИЛУ\nПРОСТЫМ ШАГОМ",
                "НЕ ГАСНИ\nСЕЙЧАС\nТЕБЕ НУЖЕН\nРОВНЫЙ ХОД"
            },
            {
                "ДЕРЖИ\nЭНЕРГИЮ\nВ РОВНОМ\nРИТМЕ",
                "ТОНУС\nЛУЧШЕ БЕРЕЧЬ\nЧЕМ ТЕРЯТЬ\nНА РЫВКАХ",
                "СЕРЕДИНА ДНЯ\nПРОСИТ\nУСТОЙЧИВОГО\nТЕМПА"
            },
            {
                "СЕГОДНЯ\nТВОЯ ЭНЕРГИЯ\nМОЖЕТ ДАТЬ\nМНОГОЕ",
                "ЕСЛИ ЕСТЬ\nТОНУС\nНАПРАВЬ ЕГО\nВ ДЕЛО",
                "ЭТА СИЛА\nПОДХОДИТ\nДЛЯ ХОРОШЕГО\nПРОДОЛЖЕНИЯ"
            }
        },
        {
            {
                "ПОРА\nСНИЗИТЬ ТЕМП\nИ МЯГКО\nУЙТИ В ОТДЫХ",
                "ВЕЧЕР\nПОДХОДИТ\nДЛЯ ТИХОГО\nВОССТАНОВЛЕНИЯ",
                "НЕ ЖМИ НА СЕБЯ\nЛУЧШЕ\nСОХРАНИ\nОСТАТОК СИЛ"
            },
            {
                "СПОКОЙНЫЙ\nВЕЧЕР\nТОЖЕ ЧАСТЬ\nСИЛЫ",
                "УСТОЙЧИВЫЙ\nРИТМ\nЛЮБИТ ТИХОЕ\nЗАВЕРШЕНИЕ",
                "ПУСТЬ ВЕЧЕР\nСОБЕРЕТ\nТЕБЯ ОБРАТНО"
            },
            {
                "ЧАСТЬ СИЛЫ\nОСТАВЬ\nНА ЗАВТРАШНИЙ\nСТАРТ",
                "ВЕЧЕРОМ\nТОЖЕ МОЖНО\nКРАСИВО\nЗАВЕРШИТЬ",
                "ЕСЛИ СИЛА ЕСТЬ\nНЕ РАСТРАТЬ\nЕЕ ВСЮ\nСЕГОДНЯ"
            }
        }
    }
};

const char* const PHRASE_EXTRA_4[3][3][3] = {
    {
        {
            "ПУСТЬ ЭТО УТРО\nИДЕТ МЯГКО\nИ БЕЗ ЛИШНЕЙ\nГОНКИ",
            "С УТРА\nМОЖНО ПРОСТО\nСПОКОЙНО\nСОБРАТЬСЯ",
            "ТВОЯ УТРЕННЯЯ\nЭНЕРГИЯ\nУЖЕ МОЖЕТ\nБЫТЬ ОПОРОЙ"
        },
        {
            "СДЕЛАЙ ОДИН\nТИХИЙ ШАГ\nИ ПРОДОЛЖАЙ\nБЕЗ СУЕТЫ",
            "ДЕРЖИ РИТМ\nИ ВЕДИ СЕБЯ\nПО ПЛАНУ",
            "СЕРЕДИНУ ДНЯ\nМОЖНО\nПРОЙТИ СИЛЬНО\nИ ЧИСТО"
        },
        {
            "ДЕНЬ МОЖНО\nЗАКРЫТЬ МЯГКО\nИ БЕЗ ВИНЫ",
            "ОТПУСТИ ШУМ\nИ ОСТАВЬ\nТОЛЬКО ИТОГ",
            "СОХРАНИ\nНЕМНОГО СИЛЫ\nДЛЯ ЗАВТРА"
        }
    },
    {
        {
            "УТРО\nЛУЧШЕ НАЧИНАТЬ\nС ОДНОЙ ЯСНОЙ\nМЫСЛИ",
            "ВЫБЕРИ\nГЛАВНОЕ\nИ ДЕРЖИ ЕГО\nВ ФОКУСЕ",
            "СОБЕРИ СЕБЯ\nС УТРА\nВ ОДНУ\nТОЧКУ"
        },
        {
            "СОСРЕДОТОЧЬСЯ\nНА ОДНОМ\nИ ДОВЕДИ ДО\nКОНЦА",
            "ДНЕМ\nФОКУС РЕШАЕТ\nБОЛЬШЕ ЧЕМ\nСКОРОСТЬ",
            "СИЛУ ВНИМАНИЯ\nМОЖНО\nИСПОЛЬЗОВАТЬ\nТОЧНО"
        },
        {
            "ВЕЧЕРОМ\nВАЖНО ЗАКРЫТЬ\nОДНО ГЛАВНОЕ\nДЕЛО",
            "ПУСТЬ ЭТОТ ВЕЧЕР\nДОПИШЕТ\nГЛАВНУЮ\nТОЧКУ ДНЯ",
            "УБЕРИ ЛИШНЕЕ\nИ ОСТАВЬ\nЧИСТЫЙ\nФИНИШ"
        }
    },
    {
        {
            "УТРО МОЖЕТ\nДАТЬ ТЕБЕ\nРОВНО СТОЛЬКО\nСИЛЫ СКОЛЬКО НУЖНО",
            "ДАЖЕ МАЛЫЙ\nПОДЪЕМ СИЛЫ\nУЖЕ ВАЖЕН",
            "ЭТО УТРО\nМОЖНО ВСТРЕТИТЬ\nС ХОРОШИМ\nТОНУСОМ"
        },
        {
            "ПОДДЕРЖИ\nСВОЙ ТЕМП\nИ НЕ ТЕРЯЙ\nЭНЕРГИЮ",
            "ДЕНЬ ЛЮБИТ\nУСТОЙЧИВЫЙ\nТОНУС И\nЧЕТКИЙ ШАГ",
            "ТВОЙ ЗАРЯД\nМОЖЕТ ПОМОЧЬ\nПРОЙТИ ЭТУ\nЧАСТЬ ДНЯ"
        },
        {
            "ВЕЧЕРНИЙ ТЕМП\nЛУЧШЕ ДЕЛАТЬ\nРОВНЫМ И\nСПОКОЙНЫМ",
            "СИЛУ НУЖНО\nНЕ ТОЛЬКО ДАВАТЬ\nНО И СОХРАНЯТЬ",
            "ОСТАВЬ СЕБЕ\nЧАСТЬ ЗАРЯДА\nНА НОВОЕ\nУТРО"
        }
    }
};

const char* const PHRASE_EXTRA_5[3][3][3] = {
    {
        {
            "СЕГОДНЯ\nМОЖНО БЫТЬ\nК СЕБЕ\nДОБРЕЕ",
            "ХОРОШЕЕ УТРО\nНАЧИНАЕТСЯ\nС ПРИНЯТИЯ\nСЕБЯ",
            "ДАЖЕ НЕТРОПЛИВЫЙ\nСТАРТ\nОСТАЕТСЯ\nСТАРТОМ"
        },
        {
            "СЕЙЧАС ДОСТАТОЧНО\nДВИГАТЬСЯ\nСПОКОЙНО И\nРОВНО",
            "НЕ СПЕШИ\nПУСТЬ ДЕНЬ\nРАСКРЫВАЕТСЯ\nПОСТЕПЕННО",
            "МЯГКАЯ СИЛА\nДНЕМ ТОЖЕ\nРАБОТАЕТ\nОТЛИЧНО"
        },
        {
            "ПОЗВОЛЬ СЕБЕ\nЗАКОНЧИТЬ ДЕНЬ\nБЕЗ ЛИШНЕГО\nДАВЛЕНИЯ",
            "СПОКОЙНЫЙ ВЕЧЕР\nЭТО ТОЖЕ\nХОРОШИЙ\nРЕЗУЛЬТАТ",
            "ПУСТЬ ВЕЧЕР\nБУДЕТ ТИХИМ\nИ ДОСТАТОЧНЫМ"
        }
    },
    {
        {
            "С УТРА\nРЕШАЕТ ЯСНОСТЬ\nА НЕ КОЛИЧЕСТВО\nДЕЛ",
            "СОБЕРИ ПЛАН\nВ ОДНУ ЛИНИЮ\nИ ИДИ ПО НЕЙ",
            "ПЕРВАЯ ТОЧНАЯ\nЗАДАЧА\nУЖЕ ДАЕТ\nНАПРАВЛЕНИЕ"
        },
        {
            "ФОКУС\nПОДДЕРЖИВАЕТ\nДЕНЬ ЛУЧШЕ\nЧЕМ СУЕТА",
            "ОДНО ЧЕТКОЕ\nДЕЛО\nСЕЙЧАС БУДЕТ\nЛУЧШЕ ВСЕГО",
            "СБЕРЕГИ\nВНИМАНИЕ\nДЛЯ ГЛАВНОГО"
        },
        {
            "ВЕЧЕРНЯЯ ЯСНОСТЬ\nПОМОГАЕТ\nЧИСТО ЗАКРЫТЬ\nДЕНЬ",
            "НЕ РАСПЫЛЯЙСЯ\nПОД КОНЕЦ ДНЯ\nВЫБЕРИ ГЛАВНОЕ",
            "ТОЧНЫЙ ФИНИШ\nСПОКОЙНЕЕ ЧЕМ\nПОПЫТКА УСПЕТЬ\nВСЕ"
        }
    },
    {
        {
            "ПУСТЬ УТРО\nНЕМНОГО\nПОДНИМЕТ ТЕБЯ\nВВЕРХ",
            "ТОНУС МОЖНО\nРАЗБУДИТЬ\nСПОКОЙНО И\nБЕЗ РЫВКА",
            "СЕГОДНЯ\nМОЖНО НАЧАТЬ\nС ЖИВОЙ\nНО РОВНОЙ СИЛЫ"
        },
        {
            "ХОРОШИЙ ТОНУС\nЭТО РОВНОЕ\nДВИЖЕНИЕ ВПЕРЕД",
            "ДНЕМ\nВАЖНО НЕ ГАСНУТЬ\nИ НЕ ПЕРЕГОРАТЬ",
            "ЭНЕРГИЯ ЛЮБИТ\nЯСНЫЙ РИТМ\nИ УМЕРЕННУЮ\nСКОРОСТЬ"
        },
        {
            "ПУСТЬ ВЕЧЕР\nСНИМАЕТ\nНАПРЯЖЕНИЕ\nАККУРАТНО",
            "ТОНУС ВЕЧЕРОМ\nЛУЧШЕ\nПЕРЕВЕСТИ В\nСПОКОЙСТВИЕ",
            "ЗАВЕРШИ ДЕНЬ\nТАК ЧТОБЫ\nСИЛА ОСТАЛАСЬ\nС ТОБОЙ"
        }
    }
};


// ----- Логика яркости, ночного режима и сохранения состояния -----
bool isNightModeHour(int hour) {
    return hour >= 23 || hour < 5;
}

// Определяет, активен ли ночной режим для текущего времени RTC.
bool isNightMode(const DateTime& now) {
    return isNightModeHour(now.hour());
}

// Возвращает эффективный уровень яркости с учётом ночного режима.
uint8_t getEffectiveBrightnessLevel(const DateTime& now) {
    uint8_t level = stateData.brightness;
    if (level < 1) {
        level = 1;
    }
    if (level > 5) {
        level = 5;
    }
    if (isNightMode(now) && level > 2) {
        level = 2;
    }
    return level;
}

// Обновляет глобальный контекст отрисовки: яркость и флаг ночного режима.
void updateRenderContext(const DateTime& now) {
    activeNightMode = isNightMode(now);
    activeBrightnessLevel = getEffectiveBrightnessLevel(now);
}

// Затемняет цвет RGB565 пропорционально выбранному уровню яркости.
uint16_t dimColor565(uint16_t color, uint8_t level) {
    static const uint8_t scales[] = {0, 35, 50, 65, 82, 100};
    uint8_t scale = scales[level];
    uint8_t r = (color >> 11) & 0x1F;
    uint8_t g = (color >> 5) & 0x3F;
    uint8_t b = color & 0x1F;

    r = (r * scale) / 100;
    g = (g * scale) / 100;
    b = (b * scale) / 100;

    return (r << 11) | (g << 5) | b;
}

// Возвращает текущий цвет фона интерфейса.
uint16_t bgColor() {
    return COLOR_BG;
}

// Возвращает текущий цвет панелей интерфейса.
uint16_t panelColor() {
    return dimColor565(COLOR_PANEL, activeBrightnessLevel);
}

// Возвращает текущий цвет рамок интерфейса.
uint16_t borderColor() {
    return dimColor565(COLOR_BORDER, activeBrightnessLevel);
}

// Возвращает текущий основной цвет текста.
uint16_t textColor() {
    return dimColor565(COLOR_TEXT, activeBrightnessLevel);
}

// Возвращает текущий акцентный цвет интерфейса.
uint16_t accentColor() {
    return dimColor565(COLOR_ACCENT, activeBrightnessLevel);
}

// Возвращает предупреждающий цвет с учётом яркости.
uint16_t warnColor() {
    return dimColor565(COLOR_WARN, activeBrightnessLevel);
}

// Возвращает цвет позитивных элементов с учётом яркости.
uint16_t goodColor() {
    return dimColor565(COLOR_GOOD, activeBrightnessLevel);
}

// Возвращает цвет негативных элементов с учётом яркости.
uint16_t badColor() {
    return dimColor565(COLOR_BAD, activeBrightnessLevel);
}

// Возвращает мягкий дополнительный цвет интерфейса.
uint16_t softColor() {
    return dimColor565(COLOR_SOFT, activeBrightnessLevel);
}

// Возвращает серый служебный цвет интерфейса.
uint16_t grayColor() {
    return dimColor565(COLOR_GRAY, activeBrightnessLevel);
}

// Проверяет, можно ли сейчас запускать анимацию фразы.
bool isPhraseAnimationAllowed() {
    return stateData.animEnabled && !activeNightMode;
}

// Считает контрольную сумму для структуры сохраняемых настроек.
uint8_t calcChecksum(const PersistData& data) {
    const uint8_t* ptr = reinterpret_cast<const uint8_t*>(&data);
    uint8_t sum = 0;
    for (size_t i = 0; i < sizeof(PersistData) - 1; i++) {
        sum ^= ptr[i];
    }
    return sum;
}

// Заполняет структуру настроек значениями по умолчанию.
void setDefaultState() {
    stateData.magicA = 0x4B;
    stateData.magicB = 0x4D;
    stateData.version = 3;
    stateData.phraseMode = MODE_SUPPORT;
    stateData.mood = MOOD_NORMAL;
    stateData.source = SOURCE_BASE;
    stateData.animEnabled = 1;
    stateData.currentPhraseIndex = 0;
    stateData.brightness = 5;
    stateData.checksum = calcChecksum(stateData);
}

// Помечает настройки как изменённые и подлежащие записи в EEPROM.
void markStateDirty() {
    stateDirty = true;
    stateChangedAt = millis();
}

// Немедленно записывает текущие настройки в EEPROM.
void saveStateNow() {
    stateData.checksum = calcChecksum(stateData);
    const uint8_t* ptr = reinterpret_cast<const uint8_t*>(&stateData);
    for (size_t i = 0; i < sizeof(PersistData); i++) {
        EEPROM.write(i, ptr[i]);
    }
    stateDirty = false;
}

// Сохраняет настройки в EEPROM после небольшой задержки, чтобы не писать слишком часто.
void maybeSaveState() {
    if (stateDirty && millis() - stateChangedAt >= AUTO_SAVE_MS) {
        saveStateNow();
    }
}

// Загружает сохранённые настройки из EEPROM и валидирует их.
void loadState() {
    EEPROM.begin();

    PersistData loaded;
    uint8_t* ptr = reinterpret_cast<uint8_t*>(&loaded);
    for (size_t i = 0; i < sizeof(PersistData); i++) {
        ptr[i] = EEPROM.read(i);
    }

    if (loaded.magicA != 0x4B ||
        loaded.magicB != 0x4D ||
        loaded.version != 3 ||
        calcChecksum(loaded) != loaded.checksum) {
        setDefaultState();
        saveStateNow();
        return;
    }

    stateData = loaded;

    if (stateData.phraseMode > MODE_TONUS) {
        stateData.phraseMode = MODE_SUPPORT;
    }
    if (stateData.mood > MOOD_ENERGETIC) {
        stateData.mood = MOOD_NORMAL;
    }
    if (stateData.source > SOURCE_RANDOM) {
        stateData.source = SOURCE_BASE;
    }
    if (stateData.animEnabled > 1) {
        stateData.animEnabled = 1;
    }
    if (stateData.currentPhraseIndex >= PHRASE_COUNT) {
        stateData.currentPhraseIndex = 0;
    }
    if (stateData.brightness < 1 || stateData.brightness > 5) {
        stateData.brightness = 5;
    }
}


// ----- Рендеринг русского текста и служебных символов -----
uint16_t nextUtf8Code(const char*& p) {
    uint8_t c = static_cast<uint8_t>(*p++);
    if (c < 0x80) {
        return c;
    }
    if ((c & 0xE0) == 0xC0) {
        uint16_t cp = (c & 0x1F) << 6;
        cp |= (static_cast<uint8_t>(*p++) & 0x3F);
        return cp;
    }
    if ((c & 0xF0) == 0xE0) {
        uint16_t cp = (c & 0x0F) << 12;
        cp |= (static_cast<uint8_t>(*p++) & 0x3F) << 6;
        cp |= (static_cast<uint8_t>(*p++) & 0x3F);
        return cp;
    }
    return '?';
}

// Возвращает bitmap-глиф для русского символа или служебного знака.
const uint8_t* getGlyph(uint16_t cp) {
    if (cp == 0x0401) {
        return RU_FONT[5];
    }
    if (cp >= 0x0410 && cp <= 0x042F) {
        return RU_FONT[cp - 0x0410];
    }
    if (cp >= '0' && cp <= '9') {
        return DIGIT_FONT[cp - '0'];
    }
    if (cp == ':') {
        return GLYPH_COLON;
    }
    if (cp == ',') {
        return GLYPH_COMMA;
    }
    if (cp == '.') {
        return GLYPH_DOT;
    }
    if (cp == '|') {
        return GLYPH_BAR;
    }
    if (cp == '-') {
        return GLYPH_MINUS;
    }
    return nullptr;
}

// Вычисляет ширину строки русского текста в пикселях.
int textWidthRu(const char* text, uint8_t scale) {
    int width = 0;
    const char* p = text;
    while (*p != '\0' && *p != '\n') {
        uint16_t cp = nextUtf8Code(p);
        if (cp == ' ') {
            width += 6 * scale;
        } else {
            width += 6 * scale;
        }
    }
    return width;
}

// Рисует один bitmap-глиф в указанной позиции.
void drawGlyphAt(int16_t x, int16_t y, const uint8_t* glyph, uint8_t scale, uint16_t color) {
    if (glyph == nullptr) {
        return;
    }

    for (uint8_t col = 0; col < 5; col++) {
        for (uint8_t row = 0; row < 8; row++) {
            if (glyph[col] & (1 << row)) {
                if (scale == 1) {
                    tft.drawPixel(x + col, y + row, color);
                } else {
                    tft.fillRect(x + col * scale, y + row * scale, scale, scale, color);
                }
            }
        }
    }
}

// Рисует строку русского текста без ограничения по ширине.
void drawRuText(int16_t x, int16_t y, const char* text, uint8_t scale, uint16_t color) {
    int16_t cursorX = x;
    int16_t cursorY = y;
    const char* p = text;

    while (*p != '\0') {
        if (*p == '\n') {
            p++;
            cursorX = x;
            cursorY += 9 * scale;
            continue;
        }

        uint16_t cp = nextUtf8Code(p);

        if (cp == ' ') {
            cursorX += 6 * scale;
            continue;
        }

        const uint8_t* glyph = getGlyph(cp);
        drawGlyphAt(cursorX, cursorY, glyph, scale, color);
        cursorX += 6 * scale;
    }
}

// Рисует строку русского текста, обрезая её по максимальному числу символов.
void drawRuTextLimited(int16_t x, int16_t y, const char* text, uint8_t scale,
                       uint16_t color, uint16_t visibleChars) {
    int16_t cursorX = x;
    const char* p = text;
    uint16_t drawn = 0;

    while (*p != '\0' && drawn < visibleChars) {
        uint16_t cp = nextUtf8Code(p);

        if (cp == ' ') {
            cursorX += 6 * scale;
            drawn++;
            continue;
        }

        const uint8_t* glyph = getGlyph(cp);
        drawGlyphAt(cursorX, y, glyph, scale, color);
        cursorX += 6 * scale;
        drawn++;
    }
}

// Центрирует и рисует строку русского текста по экрану.
void drawRuCentered(const char* text, int16_t y, uint8_t scale, uint16_t color) {
    int w = textWidthRu(text, scale);
    int x = (tft.width() - w) / 2;
    if (x < 0) {
        x = 0;
    }
    drawRuText(x, y, text, scale, color);
}

// Подсчитывает количество отображаемых символов в UTF-8 строке.
uint16_t countVisibleChars(const char* text) {
    uint16_t count = 0;
    const char* p = text;
    while (*p != '\0') {
        if (*p == '\n') {
            p++;
            continue;
        }
        nextUtf8Code(p);
        count++;
    }
    return count;
}

// Рисует многострочный русский текст с ограничением по количеству символов.
void drawRuMultilineCenteredLimited(
    const char* text,
    int16_t topY,
    uint8_t scale,
    uint16_t color,
    int16_t lineGap,
    uint16_t visibleChars
) {
    const char* start = text;
    const char* p = text;
    int16_t y = topY;
    uint16_t remaining = visibleChars;

    while (true) {
        if (*p == '\n' || *p == '\0') {
            char line[128];
            size_t len = p - start;
            if (len >= sizeof(line)) {
                len = sizeof(line) - 1;
            }
            memcpy(line, start, len);
            line[len] = '\0';

            int w = textWidthRu(line, scale);
            int x = (tft.width() - w) / 2;
            if (x < 0) {
                x = 0;
            }

            uint16_t lineChars = countVisibleChars(line);
            uint16_t toShow = remaining > lineChars ? lineChars : remaining;
            drawRuTextLimited(x, y, line, scale, color, toShow);

            if (remaining > lineChars) {
                remaining -= lineChars;
            } else {
                remaining = 0;
            }

            y += lineGap;

            if (*p == '\0') {
                break;
            }

            p++;
            start = p;
            continue;
        }
        p++;
    }
}


// ----- Выбор фраз и обработка состояния пользователя -----
DayPart getDayPart(int hour) {
    if (hour >= 5 && hour <= 11) {
        return DAYPART_MORNING;
    }
    if (hour >= 12 && hour <= 17) {
        return DAYPART_DAY;
    }
    return DAYPART_EVENING;
}

// Вычисляет индекс базовой фразы дня на основе даты, режима и настроения.
uint8_t getDailyPhraseIndex(const DateTime& now) {
    DayPart part = getDayPart(now.hour());
    uint32_t hash = now.year() * 372UL +
                    now.month() * 31UL +
                    now.day() * 7UL +
                    stateData.phraseMode * 5UL +
                    stateData.mood * 3UL +
                    part;
    return hash % PHRASE_COUNT;
}

// Синхронизирует текущую фразу с выбранным режимом работы.
void syncPhraseFromContext(const DateTime& now, bool forceRandom) {
    (void)forceRandom;
    stateData.currentPhraseIndex = getDailyPhraseIndex(now);
}

// Возвращает указатель на текущую мотивационную фразу.
const char* getCurrentPhrase(const DateTime& now) {
    DayPart part = getDayPart(now.hour());
    uint8_t index = stateData.currentPhraseIndex;

    if (index < 3) {
        return PHRASE_CORE[stateData.phraseMode][part][stateData.mood][index];
    }
    if (index == 3) {
        return PHRASE_EXTRA_4[stateData.phraseMode][part][stateData.mood];
    }
    return PHRASE_EXTRA_5[stateData.phraseMode][part][stateData.mood];
}

// Запускает анимацию появления текущей фразы.
void startPhraseAnimation(const DateTime& now, uint32_t stepMs = PHRASE_ANIM_ENTRY_MS) {
    phraseRevealTotal = countVisibleChars(getCurrentPhrase(now));
    phraseAnimStepMs = stepMs;
    if (isPhraseAnimationAllowed()) {
        phraseAnimActive = true;
        phraseRevealCount = 0;
    } else {
        phraseAnimActive = false;
        phraseRevealCount = phraseRevealTotal;
    }
    lastPhraseAnimAt = millis();
    lastPhraseCycleAt = millis();
}

// Обрабатывает кнопку с debounce и возвращает факт нового нажатия.
bool buttonPressed(ButtonState& btn) {
    bool reading = digitalRead(btn.pin);

    if (reading != btn.rawState) {
        btn.rawState = reading;
        btn.changedAt = millis();
    }

    if ((millis() - btn.changedAt) > DEBOUNCE_MS && btn.stableState != btn.rawState) {
        bool previousStable = btn.stableState;
        btn.stableState = btn.rawState;

        if (previousStable == HIGH && btn.stableState == LOW) {
            return true;
        }
    }

    return false;
}

// Возвращает цвет, соответствующий выбранному настроению.
uint16_t getMoodColor() {
    if (stateData.mood == MOOD_TIRED) {
        return badColor();
    }
    if (stateData.mood == MOOD_NORMAL) {
        return warnColor();
    }
    return goodColor();
}

// Обновляет состояние четырёх светодиодов-индикаторов.
void updateLeds() {
    digitalWrite(LED_GREEN, stateData.mood == MOOD_ENERGETIC ? HIGH : LOW);
    digitalWrite(LED_YELLOW, stateData.mood == MOOD_NORMAL ? HIGH : LOW);
    digitalWrite(LED_RED, stateData.mood == MOOD_TIRED ? HIGH : LOW);

    bool blueState = false;
    if (screenMode != SCREEN_MAIN) {
        blueState = ((millis() / MENU_BLUE_BLINK_MS) % 2) == 0;
    }
    digitalWrite(LED_BLUE, blueState ? HIGH : LOW);
}


// ----- Отрисовка элементов интерфейса -----
void drawSunIcon(int16_t x, int16_t y) {
    tft.drawCircle(x + 16, y + 16, 8, ILI9341_YELLOW);
    tft.drawLine(x + 16, y + 2, x + 16, y + 8, warnColor());
    tft.drawLine(x + 16, y + 24, x + 16, y + 30, warnColor());
    tft.drawLine(x + 2, y + 16, x + 8, y + 16, warnColor());
    tft.drawLine(x + 24, y + 16, x + 30, y + 16, warnColor());
    tft.drawLine(x + 6, y + 6, x + 10, y + 10, warnColor());
    tft.drawLine(x + 22, y + 22, x + 26, y + 26, warnColor());
    tft.drawLine(x + 6, y + 26, x + 10, y + 22, warnColor());
    tft.drawLine(x + 22, y + 10, x + 26, y + 6, warnColor());
}

// Рисует иконку облака для спокойного дневного состояния.
void drawCloudIcon(int16_t x, int16_t y) {
    tft.fillCircle(x + 12, y + 17, 7, grayColor());
    tft.fillCircle(x + 18, y + 13, 8, grayColor());
    tft.fillCircle(x + 25, y + 17, 6, grayColor());
    tft.fillRect(x + 8, y + 17, 22, 8, grayColor());
}

// Рисует иконку луны для вечернего и ночного периода.
void drawMoonIcon(int16_t x, int16_t y) {
    tft.fillCircle(x + 16, y + 16, 10, ILI9341_WHITE);
    tft.fillCircle(x + 20, y + 12, 10, bgColor());
    tft.drawPixel(x + 5, y + 7, warnColor());
    tft.drawPixel(x + 24, y + 4, warnColor());
    tft.drawPixel(x + 27, y + 18, warnColor());
}

// Выбирает и рисует иконку по части дня.
void drawDayPartIcon(DayPart part, int16_t x, int16_t y) {
    tft.fillRect(x, y, 34, 34, bgColor());
    if (part == DAYPART_MORNING) {
        drawSunIcon(x, y);
    } else if (part == DAYPART_DAY) {
        drawCloudIcon(x, y);
    } else {
        drawMoonIcon(x, y);
    }
}

// Рисует верхний заголовок главной страницы.
void drawHeader() {
    tft.fillRect(0, 0, 320, 30, panelColor());
    uint16_t titleColor = screenMode == SCREEN_MAIN ? getMoodColor() : textColor();
    drawRuCentered("КАЛЕНДАРЬ МОТИВАТОР", 6, 2, titleColor);
    int titleWidth = textWidthRu("КАЛЕНДАРЬ МОТИВАТОР", 2);
    int titleX = (320 - titleWidth) / 2;
    uint16_t lineColor = screenMode == SCREEN_MAIN ? getMoodColor() : borderColor();
    tft.drawFastHLine(titleX, 27, titleWidth, lineColor);
}

// Рисует ASCII-строку по центру указанного прямоугольника.
void drawAsciiCenteredInRect(int16_t x, int16_t y, int16_t w, int16_t h,
                             const char* text, uint8_t size,
                             uint16_t color, uint16_t bg) {
    int16_t x1;
    int16_t y1;
    uint16_t bw;
    uint16_t bh;

    tft.setTextSize(size);
    tft.getTextBounds(const_cast<char*>(text), 0, 0, &x1, &y1, &bw, &bh);

    int16_t cx = x + (w - static_cast<int16_t>(bw)) / 2 - x1;
    int16_t cy = y + (h - static_cast<int16_t>(bh)) / 2 - y1;

    tft.setTextColor(color, bg);
    tft.setTextSize(size);
    tft.setCursor(cx, cy);
    tft.print(text);
}

// Рисует ASCII-строку по центру экрана.
void drawAsciiCenteredOnScreen(const char* text, int16_t y, uint8_t size,
                               uint16_t color, uint16_t bg) {
    int16_t x1;
    int16_t y1;
    uint16_t bw;
    uint16_t bh;

    tft.setTextSize(size);
    tft.getTextBounds(const_cast<char*>(text), 0, 0, &x1, &y1, &bw, &bh);

    int16_t cx = (tft.width() - static_cast<int16_t>(bw)) / 2 - x1;
    int16_t cy = y - y1;

    tft.setTextColor(color, bg);
    tft.setTextSize(size);
    tft.setCursor(cx, cy);
    tft.print(text);
}

// Центрирует русский текст в заданном диапазоне по X.
void drawRuCenteredInRange(const char* text, int16_t left, int16_t right,
                           int16_t y, uint8_t scale, uint16_t color) {
    int w = textWidthRu(text, scale);
    int x = left + ((right - left) - w) / 2;
    if (x < left) {
        x = left;
    }
    drawRuText(x, y, text, scale, color);
}

// Центрирует ASCII-текст в заданном диапазоне по X.
void drawAsciiCenteredInRange(const char* text, int16_t left, int16_t right,
                              int16_t y, uint8_t size,
                              uint16_t color, uint16_t bg) {
    int16_t x1;
    int16_t y1;
    uint16_t bw;
    uint16_t bh;

    tft.setTextSize(size);
    tft.getTextBounds(const_cast<char*>(text), 0, 0, &x1, &y1, &bw, &bh);

    int16_t cx = left + ((right - left) - static_cast<int16_t>(bw)) / 2 - x1;
    int16_t cy = y - y1;

    tft.setTextColor(color, bg);
    tft.setTextSize(size);
    tft.setCursor(cx, cy);
    tft.print(text);
}

// Вычисляет ширину ASCII-строки в пикселях.
int asciiTextWidth(const char* text, uint8_t size) {
    int16_t x1;
    int16_t y1;
    uint16_t bw;
    uint16_t bh;
    tft.setTextSize(size);
    tft.getTextBounds(const_cast<char*>(text), 0, 0, &x1, &y1, &bw, &bh);
    return bw;
}

// Рисует ASCII-строку в фиксированной позиции.
void drawAsciiAt(const char* text, int16_t x, int16_t y, uint8_t size,
                 uint16_t color, uint16_t bg) {
    tft.setTextColor(color, bg);
    tft.setTextSize(size);
    tft.setCursor(x, y);
    tft.print(text);
}

// Рисует набор цветных ASCII-сегментов одной строкой по центру.
void drawAsciiSegmentsCentered(const char* const texts[], const uint16_t colors[],
                               uint8_t count, int16_t y, uint8_t size,
                               uint16_t bg) {
    int total = 0;
    for (uint8_t i = 0; i < count; i++) {
        total += asciiTextWidth(texts[i], size);
    }
    int x = (tft.width() - total) / 2;
    if (x < 0) {
        x = 0;
    }
    for (uint8_t i = 0; i < count; i++) {
        drawAsciiAt(texts[i], x, y, size, colors[i], bg);
        x += asciiTextWidth(texts[i], size);
    }
}

// Рисует маленькую стрелку вверх для меню.
void drawTinyUpArrow(int16_t x, int16_t y, uint16_t color) {
    tft.drawPixel(x + 2, y, color);
    tft.drawPixel(x + 1, y + 1, color);
    tft.drawPixel(x + 3, y + 1, color);
    tft.drawPixel(x, y + 2, color);
    tft.drawPixel(x + 4, y + 2, color);
}

// Рисует маленькую стрелку вниз для меню.
void drawTinyDownArrow(int16_t x, int16_t y, uint16_t color) {
    tft.drawPixel(x, y, color);
    tft.drawPixel(x + 4, y, color);
    tft.drawPixel(x + 1, y + 1, color);
    tft.drawPixel(x + 3, y + 1, color);
    tft.drawPixel(x + 2, y + 2, color);
}

// Рисует нижнюю подсказку по кнопкам на странице меню.
void drawMenuFooter() {
    tft.drawFastHLine(20, 214, 280, borderColor());

    const char* const left1 = "BLUE_B ";
    const char* const left2 = "BACK";
    const char* const sep1 = " | ";
    const char* const mid1 = "RED_B ";
    const char* const sep2 = " | ";
    const char* const mid2 = "GREEN_B ";
    const char* const sep3 = " | ";
    const char* const right1 = "WHITE_B ";
    const char* const right2 = "CHANGE";

    int total = asciiTextWidth(left1, 1) + asciiTextWidth(left2, 1) + asciiTextWidth(sep1, 1) +
                asciiTextWidth(mid1, 1) + 6 + asciiTextWidth(sep2, 1) +
                asciiTextWidth(mid2, 1) + 6 + asciiTextWidth(sep3, 1) +
                asciiTextWidth(right1, 1) + asciiTextWidth(right2, 1);

    int x = (tft.width() - total) / 2;
    int y = 225;

    drawAsciiAt(left1, x, y, 1, accentColor(), bgColor());
    x += asciiTextWidth(left1, 1);
    drawAsciiAt(left2, x, y, 1, textColor(), bgColor());
    x += asciiTextWidth(left2, 1);
    drawAsciiAt(sep1, x, y, 1, accentColor(), bgColor());
    x += asciiTextWidth(sep1, 1);
    drawAsciiAt(mid1, x, y, 1, accentColor(), bgColor());
    x += asciiTextWidth(mid1, 1);
    drawTinyUpArrow(x, y + 2, textColor());
    x += 6;
    drawAsciiAt(sep2, x, y, 1, accentColor(), bgColor());
    x += asciiTextWidth(sep2, 1);
    drawAsciiAt(mid2, x, y, 1, accentColor(), bgColor());
    x += asciiTextWidth(mid2, 1);
    drawTinyDownArrow(x, y + 2, textColor());
    x += 6;
    drawAsciiAt(sep3, x, y, 1, accentColor(), bgColor());
    x += asciiTextWidth(sep3, 1);
    drawAsciiAt(right1, x, y, 1, accentColor(), bgColor());
    x += asciiTextWidth(right1, 1);
    drawAsciiAt(right2, x, y, 1, textColor(), bgColor());
}

// Рисует статические рамки блока времени на главной странице.
void drawTimeStatic() {
    tft.drawRect(TIME_H_X - 4, TIME_Y - 2, TIME_BOX_W + 8, TIME_BOX_H + 4, borderColor());
    tft.drawRect(TIME_M_X - 4, TIME_Y - 2, TIME_BOX_W + 8, TIME_BOX_H + 4, borderColor());
    tft.drawRect(TIME_S_X - 4, TIME_Y - 2, TIME_BOX_W + 8, TIME_BOX_H + 4, borderColor());

    tft.setTextColor(accentColor(), bgColor());
    tft.setTextSize(2);
    tft.setCursor(TIME_H_X + 34, TIME_Y);
    tft.print(":");
    tft.setCursor(TIME_M_X + 34, TIME_Y);
    tft.print(":");
}

// Обновляет только окно часов.
void drawHourBox(uint8_t hour) {
    char buf[3];
    snprintf(buf, sizeof(buf), "%02d", hour);
    tft.fillRect(TIME_H_X, TIME_Y, TIME_BOX_W, TIME_BOX_H, bgColor());
    drawAsciiCenteredInRect(TIME_H_X, TIME_Y, TIME_BOX_W, TIME_BOX_H,
                            buf, 2, textColor(), bgColor());
}

// Обновляет только окно минут.
void drawMinuteBox(uint8_t minute) {
    char buf[3];
    snprintf(buf, sizeof(buf), "%02d", minute);
    tft.fillRect(TIME_M_X, TIME_Y, TIME_BOX_W, TIME_BOX_H, bgColor());
    drawAsciiCenteredInRect(TIME_M_X, TIME_Y, TIME_BOX_W, TIME_BOX_H,
                            buf, 2, textColor(), bgColor());
}

// Обновляет только окно секунд.
void drawSecondBox(uint8_t second) {
    char buf[3];
    snprintf(buf, sizeof(buf), "%02d", second);
    tft.fillRect(TIME_S_X, TIME_Y, TIME_BOX_W, TIME_BOX_H, bgColor());
    drawAsciiCenteredInRect(TIME_S_X, TIME_Y, TIME_BOX_W, TIME_BOX_H,
                            buf, 2, textColor(), bgColor());
}

// Рисует область дня недели, иконки части дня и даты.
void drawDayDateArea(const DateTime& now) {
    DayPart part = getDayPart(now.hour());
    uint16_t moodColor = getMoodColor();

    tft.fillRect(DAY_BLOCK_X, DAY_BLOCK_Y, DAY_BLOCK_W, DAY_BLOCK_H, bgColor());
    drawDayPartIcon(part, 8, 37);
    drawRuText(50, 40, dayFullNames[now.dayOfTheWeek()], 1, moodColor);

    char dateBuf[16];
    snprintf(dateBuf, sizeof(dateBuf), "%02d.%02d.%04d", now.day(), now.month(), now.year());
    tft.setTextColor(textColor(), bgColor());
    tft.setTextSize(2);
    tft.setCursor(50, 56);
    tft.print(dateBuf);
}

// Рисует информационные строки режима и настроения.
void drawStatusArea(const DateTime& now) {
    (void)now;
    tft.fillRect(0, STATUS_Y, 320, 38, bgColor());

    uint16_t moodColor = getMoodColor();

    char line1[64];
    snprintf(line1, sizeof(line1), "РЕЖИМ: %s", modeNames[stateData.phraseMode]);
    drawRuCentered(line1, 89, 1, moodColor);

    char line2[64];
    snprintf(line2, sizeof(line2), "НАСТРОЕНИЕ: %s", moodNames[stateData.mood]);
    drawRuCentered(line2, 104, 1, moodColor);

    tft.drawFastHLine(10, 124, 300, borderColor());
}

// Рисует только рамку блока мотивационной фразы.
void drawPhraseAreaFrame() {
    tft.drawRect(PHRASE_BOX_X, PHRASE_BOX_Y, PHRASE_BOX_W, PHRASE_BOX_H, borderColor());
}

// Рисует счётчик текущей фразы вида 1/5.
void drawPhraseCounter() {
    tft.fillRect(PHRASE_BOX_X + PHRASE_BOX_W - 34, PHRASE_BOX_Y + 2, 30, 10, bgColor());
    tft.setTextColor(getMoodColor(), bgColor());
    tft.setTextSize(1);
    tft.setCursor(PHRASE_BOX_X + PHRASE_BOX_W - 28, PHRASE_BOX_Y + 4);
    tft.print(stateData.currentPhraseIndex + 1);
    tft.print("/");
    tft.print(PHRASE_COUNT);
}

// Рисует текст мотивационной фразы с учётом анимации.
void drawPhraseText(const DateTime& now) {
    tft.fillRect(PHRASE_BOX_X + 2, PHRASE_BOX_Y + 14, PHRASE_BOX_W - 4, PHRASE_BOX_H - 16, bgColor());

    uint16_t visible = phraseRevealCount;
    if (!isPhraseAnimationAllowed()) {
        visible = phraseRevealTotal;
    }

    drawRuMultilineCenteredLimited(
        getCurrentPhrase(now),
        PHRASE_BOX_Y + 14,
        2,
        textColor(),
        18,
        visible
    );
}

// Полностью обновляет блок мотивационной фразы.
void drawPhraseArea(const DateTime& now) {
    tft.fillRect(PHRASE_BOX_X + 2, PHRASE_BOX_Y + 2, PHRASE_BOX_W - 4, PHRASE_BOX_H - 4, bgColor());
    drawPhraseCounter();
    drawPhraseText(now);
}

// Рисует нижнюю подсказку по кнопкам на главной странице.
void drawMainFooter() {
    tft.drawFastHLine(10, 222, 300, borderColor());
    const char* const parts[] = {
        "BLUE_B ", "MENU", " | ", "RED_B ", "<", " | ", "GREEN_B ", ">", " | ", "WHITE_B ", "MOOD"
    };
    const uint16_t colors[] = {
        accentColor(), textColor(), accentColor(), accentColor(), textColor(),
        accentColor(), accentColor(), textColor(), accentColor(), accentColor(), textColor()
    };
    drawAsciiSegmentsCentered(parts, colors, 11, 229, 1, bgColor());
}

// Рисует статические элементы главной страницы.
void drawMainStatic() {
    tft.fillScreen(bgColor());
    drawHeader();
    drawTimeStatic();
    drawPhraseAreaFrame();
    drawMainFooter();
}

// Полностью перерисовывает главную страницу.
void drawFullMainScreen(const DateTime& now) {
    drawMainStatic();
    drawDayDateArea(now);
    drawHourBox(now.hour());
    drawMinuteBox(now.minute());
    drawSecondBox(now.second());
    drawStatusArea(now);
    drawPhraseArea(now);
}

// Возвращает Y-координату строки меню по её индексу.
int menuLineY(uint8_t index) {
    return 72 + index * 24;
}

// Рисует статическую часть экрана меню.
void drawMenuStatic() {
    tft.fillScreen(bgColor());
    drawHeader();
    drawRuCentered("МЕНЮ", 42, 2, accentColor());
    drawMenuFooter();
}

// Рисует одну строку меню, левую и правую колонку значений.
void drawMenuLine(uint8_t index, bool selected) {
    int rowTop = menuLineY(index);
    int textY = rowTop + 5;
    uint16_t bg = selected ? panelColor() : bgColor();
    uint16_t labelColor = selected ? warnColor() : textColor();
    uint16_t valueColor = goodColor();

    const int16_t rowX = 20;
    const int16_t rowW = 280;
    const int16_t midX = rowX + rowW / 2;

    tft.fillRect(rowX, rowTop, rowW, 20, bg);
    drawRuCenteredInRange(menuNames[index], rowX, midX, textY, 1, labelColor);

    if (index == 0) {
        drawRuCenteredInRange(modeNames[stateData.phraseMode], midX, rowX + rowW, textY, 1, valueColor);
    } else if (index == 1) {
        drawRuCenteredInRange(moodNames[stateData.mood], midX, rowX + rowW, textY, 1, valueColor);
    } else if (index == 2) {
        char buf[8];
        DateTime now = rtc.now();
        snprintf(buf, sizeof(buf), "%02d:%02d", now.hour(), now.minute());
        drawAsciiCenteredInRange(buf, midX, rowX + rowW, textY, 1, valueColor, bg);
    } else if (index == 3) {
        char buf[16];
        DateTime now = rtc.now();
        snprintf(buf, sizeof(buf), "%02d.%02d.%04d", now.day(), now.month(), now.year());
        drawAsciiCenteredInRange(buf, midX, rowX + rowW, textY, 1, valueColor, bg);
    } else if (index == 4) {
        drawRuCenteredInRange(stateData.animEnabled ? "ВКЛ" : "ВЫКЛ", midX, rowX + rowW, textY, 1, valueColor);
    } else if (index == 5) {
        drawAsciiCenteredInRange(brightnessNames[stateData.brightness - 1], midX, rowX + rowW, textY, 1, valueColor, bg);
    }
}

// Полностью перерисовывает страницу меню.
void drawMenuScreen() {
    drawMenuStatic();
    for (uint8_t i = 0; i < MENU_COUNT; i++) {
        drawMenuLine(i, i == menuIndex);
    }
}


// ----- Вспомогательная логика редактирования даты и времени -----
bool isLeapYear(int year) {
    if (year % 400 == 0) {
        return true;
    }
    if (year % 100 == 0) {
        return false;
    }
    return year % 4 == 0;
}

// Возвращает число дней в выбранном месяце.
int daysInMonth(int month, int year) {
    if (month == 2) {
        return isLeapYear(year) ? 29 : 28;
    }
    if (month == 4 || month == 6 || month == 9 || month == 11) {
        return 30;
    }
    return 31;
}

// Переводит интерфейс в режим редактирования времени.
void enterEditTime(const DateTime& now) {
    screenMode = SCREEN_EDIT_TIME;
    editField = 0;
    editHour = now.hour();
    editMinute = now.minute();
}

// Переводит интерфейс в режим редактирования даты.
void enterEditDate(const DateTime& now) {
    screenMode = SCREEN_EDIT_DATE;
    editField = 0;
    editDay = now.day();
    editMonth = now.month();
    editYear = now.year();
}

const int16_t EDIT_TIME_BOX_X = 60;
const int16_t EDIT_TIME_BOX_Y = 90;
const int16_t EDIT_TIME_BOX_W = 200;
const int16_t EDIT_TIME_BOX_H = 60;
const int16_t EDIT_TIME_TEXT_X = 100;
const int16_t EDIT_TIME_TEXT_Y = 106;
const int16_t EDIT_TIME_H_SEL_X = 98;
const int16_t EDIT_TIME_M_SEL_X = 170;
const int16_t EDIT_TIME_SEL_Y = 100;
const int16_t EDIT_TIME_SEL_W = 54;
const int16_t EDIT_TIME_SEL_H = 36;

const int16_t EDIT_DATE_BOX_X = 34;
const int16_t EDIT_DATE_BOX_Y = 90;
const int16_t EDIT_DATE_BOX_W = 252;
const int16_t EDIT_DATE_BOX_H = 60;
const int16_t EDIT_DATE_TEXT_X = 70;
const int16_t EDIT_DATE_TEXT_Y = 110;
const int16_t EDIT_DATE_D_SEL_X = 68;
const int16_t EDIT_DATE_M_SEL_X = 122;
const int16_t EDIT_DATE_Y_SEL_X = 176;
const int16_t EDIT_DATE_SEL_Y = 105;
const int16_t EDIT_DATE_D_SEL_W = 38;
const int16_t EDIT_DATE_M_SEL_W = 38;
const int16_t EDIT_DATE_Y_SEL_W = 74;
const int16_t EDIT_DATE_SEL_H = 28;

// Рисует нижнюю подсказку по кнопкам на экранах редактирования.
void drawEditFooter() {
    tft.drawFastHLine(10, 222, 300, borderColor());
    const char* const parts[] = {
        "BLUE_B ", "MENU", " | ", "RED_B ", "-", " | ", "GREEN_B ", "+", " | ", "WHITE_B ", "OK"
    };
    const uint16_t colors[] = {
        accentColor(), textColor(), accentColor(), accentColor(), textColor(),
        accentColor(), accentColor(), textColor(), accentColor(), accentColor(), textColor()
    };
    drawAsciiSegmentsCentered(parts, colors, 11, 229, 1, bgColor());
}

// Рисует текущее редактируемое время.
void drawEditTimeValue() {
    char hBuf[3];
    char mBuf[3];
    snprintf(hBuf, sizeof(hBuf), "%02d", editHour);
    snprintf(mBuf, sizeof(mBuf), "%02d", editMinute);

    tft.fillRect(EDIT_TIME_BOX_X + 2, EDIT_TIME_BOX_Y + 2, EDIT_TIME_BOX_W - 4, EDIT_TIME_BOX_H - 4, bgColor());

    uint16_t hBg = editField == 0 ? panelColor() : bgColor();
    uint16_t mBg = editField == 1 ? panelColor() : bgColor();

    tft.fillRect(EDIT_TIME_H_SEL_X + 1, EDIT_TIME_SEL_Y + 1, EDIT_TIME_SEL_W - 2, EDIT_TIME_SEL_H - 2, hBg);
    tft.fillRect(EDIT_TIME_M_SEL_X + 1, EDIT_TIME_SEL_Y + 1, EDIT_TIME_SEL_W - 2, EDIT_TIME_SEL_H - 2, mBg);

    drawAsciiCenteredInRect(EDIT_TIME_H_SEL_X, EDIT_TIME_SEL_Y, EDIT_TIME_SEL_W, EDIT_TIME_SEL_H,
                            hBuf, 3, textColor(), hBg);
    drawAsciiCenteredInRect(EDIT_TIME_M_SEL_X, EDIT_TIME_SEL_Y, EDIT_TIME_SEL_W, EDIT_TIME_SEL_H,
                            mBuf, 3, textColor(), mBg);

    tft.setTextColor(textColor(), bgColor());
    tft.setTextSize(3);
    tft.setCursor(152, 108);
    tft.print(":");
}

// Обновляет выделение активного поля времени или кнопки сохранения.
void drawEditTimeSelection() {
    tft.drawRect(EDIT_TIME_H_SEL_X, EDIT_TIME_SEL_Y, EDIT_TIME_SEL_W, EDIT_TIME_SEL_H,
                 editField == 0 ? warnColor() : borderColor());
    tft.drawRect(EDIT_TIME_M_SEL_X, EDIT_TIME_SEL_Y, EDIT_TIME_SEL_W, EDIT_TIME_SEL_H,
                 editField == 1 ? warnColor() : borderColor());
}

// Рисует текущую редактируемую дату.
void drawEditDateValue() {
    char dBuf[3];
    char mBuf[3];
    char yBuf[5];
    snprintf(dBuf, sizeof(dBuf), "%02d", editDay);
    snprintf(mBuf, sizeof(mBuf), "%02d", editMonth);
    snprintf(yBuf, sizeof(yBuf), "%04d", editYear);

    tft.fillRect(EDIT_DATE_BOX_X + 2, EDIT_DATE_BOX_Y + 2, EDIT_DATE_BOX_W - 4, EDIT_DATE_BOX_H - 4, bgColor());

    uint16_t dBg = editField == 0 ? panelColor() : bgColor();
    uint16_t mBg = editField == 1 ? panelColor() : bgColor();
    uint16_t yBg = editField == 2 ? panelColor() : bgColor();

    tft.fillRect(EDIT_DATE_D_SEL_X + 1, EDIT_DATE_SEL_Y + 1, EDIT_DATE_D_SEL_W - 2, EDIT_DATE_SEL_H - 2, dBg);
    tft.fillRect(EDIT_DATE_M_SEL_X + 1, EDIT_DATE_SEL_Y + 1, EDIT_DATE_M_SEL_W - 2, EDIT_DATE_SEL_H - 2, mBg);
    tft.fillRect(EDIT_DATE_Y_SEL_X + 1, EDIT_DATE_SEL_Y + 1, EDIT_DATE_Y_SEL_W - 2, EDIT_DATE_SEL_H - 2, yBg);

    drawAsciiCenteredInRect(EDIT_DATE_D_SEL_X, EDIT_DATE_SEL_Y, EDIT_DATE_D_SEL_W, EDIT_DATE_SEL_H,
                            dBuf, 2, textColor(), dBg);
    drawAsciiCenteredInRect(EDIT_DATE_M_SEL_X, EDIT_DATE_SEL_Y, EDIT_DATE_M_SEL_W, EDIT_DATE_SEL_H,
                            mBuf, 2, textColor(), mBg);
    drawAsciiCenteredInRect(EDIT_DATE_Y_SEL_X, EDIT_DATE_SEL_Y, EDIT_DATE_Y_SEL_W, EDIT_DATE_SEL_H,
                            yBuf, 2, textColor(), yBg);

    tft.setTextColor(textColor(), bgColor());
    tft.setTextSize(2);
    tft.setCursor(108, 111);
    tft.print('.');
    tft.setCursor(162, 111);
    tft.print('.');
}

// Обновляет выделение активного поля даты или кнопки сохранения.
void drawEditDateSelection() {
    tft.drawRect(EDIT_DATE_D_SEL_X, EDIT_DATE_SEL_Y, EDIT_DATE_D_SEL_W, EDIT_DATE_SEL_H,
                 editField == 0 ? warnColor() : borderColor());
    tft.drawRect(EDIT_DATE_M_SEL_X, EDIT_DATE_SEL_Y, EDIT_DATE_M_SEL_W, EDIT_DATE_SEL_H,
                 editField == 1 ? warnColor() : borderColor());
    tft.drawRect(EDIT_DATE_Y_SEL_X, EDIT_DATE_SEL_Y, EDIT_DATE_Y_SEL_W, EDIT_DATE_SEL_H,
                 editField == 2 ? warnColor() : borderColor());
}

// Рисует подпись и подсветку кнопки сохранения времени.
void drawEditTimeSaveLabel() {
    const int16_t saveX = 104;
    const int16_t saveY = 170;
    const int16_t saveW = 112;
    const int16_t saveH = 16;
    uint16_t bg = editField == 2 ? panelColor() : bgColor();
    tft.fillRect(0, 168, 320, 20, bgColor());
    tft.fillRect(saveX, saveY, saveW, saveH, bg);
    if (editField == 2) {
        tft.drawRect(saveX, saveY, saveW, saveH, warnColor());
    }
    drawRuCentered("СОХРАНИТЬ", 174, 1, editField == 2 ? textColor() : goodColor());
}

// Рисует подпись и подсветку кнопки сохранения даты.
void drawEditDateSaveLabel() {
    const int16_t saveX = 104;
    const int16_t saveY = 170;
    const int16_t saveW = 112;
    const int16_t saveH = 16;
    uint16_t bg = editField == 3 ? panelColor() : bgColor();
    tft.fillRect(0, 168, 320, 20, bgColor());
    tft.fillRect(saveX, saveY, saveW, saveH, bg);
    if (editField == 3) {
        tft.drawRect(saveX, saveY, saveW, saveH, warnColor());
    }
    drawRuCentered("СОХРАНИТЬ", 174, 1, editField == 3 ? textColor() : goodColor());
}

// Полностью рисует экран настройки времени.
void drawEditTimeScreen() {
    tft.fillScreen(bgColor());
    drawHeader();
    drawRuCentered("ЧАСЫ", 44, 2, accentColor());

    tft.fillRect(EDIT_TIME_BOX_X, EDIT_TIME_BOX_Y, EDIT_TIME_BOX_W, EDIT_TIME_BOX_H, panelColor());
    tft.drawRect(EDIT_TIME_BOX_X, EDIT_TIME_BOX_Y, EDIT_TIME_BOX_W, EDIT_TIME_BOX_H, borderColor());

    drawEditTimeValue();
    drawEditTimeSelection();
    drawEditTimeSaveLabel();
    drawEditFooter();
}

// Полностью рисует экран настройки даты.
void drawEditDateScreen() {
    tft.fillScreen(bgColor());
    drawHeader();
    drawRuCentered("ДАТА", 44, 2, accentColor());

    tft.fillRect(EDIT_DATE_BOX_X, EDIT_DATE_BOX_Y, EDIT_DATE_BOX_W, EDIT_DATE_BOX_H, panelColor());
    tft.drawRect(EDIT_DATE_BOX_X, EDIT_DATE_BOX_Y, EDIT_DATE_BOX_W, EDIT_DATE_BOX_H, borderColor());

    drawEditDateValue();
    drawEditDateSelection();
    drawEditDateSaveLabel();
    drawEditFooter();
}

// Полностью перерисовывает текущий активный экран интерфейса.
void redrawCurrentScreen(const DateTime& now) {
    if (screenMode == SCREEN_MAIN) {
        drawFullMainScreen(now);
    } else if (screenMode == SCREEN_MENU) {
        drawMenuScreen();
    } else if (screenMode == SCREEN_EDIT_TIME) {
        drawEditTimeScreen();
    } else if (screenMode == SCREEN_EDIT_DATE) {
        drawEditDateScreen();
    }
}


// ----- Обработчики экранов и пользовательских действий -----
void applyModeChange(const DateTime& now) {
    syncPhraseFromContext(now, false);
    startPhraseAnimation(now);
    markStateDirty();
}

// Обновляет на главном экране статус и блок текущей фразы.
void refreshMainPhraseAndStatus(const DateTime& now) {
    drawStatusArea(now);
    drawPhraseArea(now);
}

// Обрабатывает кнопки на главном экране.
void handleMainScreen(const DateTime& now) {
    if (buttonPressed(btnPrev)) {
        if (stateData.currentPhraseIndex == 0) {
            stateData.currentPhraseIndex = PHRASE_COUNT - 1;
        } else {
            stateData.currentPhraseIndex--;
        }
        startPhraseAnimation(now);
        drawPhraseArea(now);
        markStateDirty();
    }

    if (buttonPressed(btnNext)) {
        stateData.currentPhraseIndex++;
        if (stateData.currentPhraseIndex >= PHRASE_COUNT) {
            stateData.currentPhraseIndex = 0;
        }
        startPhraseAnimation(now);
        drawPhraseArea(now);
        markStateDirty();
    }

    if (buttonPressed(btnOk)) {
        stateData.mood = (stateData.mood + 1) % 3;
        applyModeChange(now);
        drawHeader();
        drawDayDateArea(now);
        refreshMainPhraseAndStatus(now);
    }

    if (buttonPressed(btnMenu)) {
        screenMode = SCREEN_MENU;
        menuIndex = 0;
        drawMenuScreen();
    }
}

// Обрабатывает кнопки на странице меню.
void handleMenuScreen(const DateTime& now) {
    if (buttonPressed(btnPrev)) {
        uint8_t oldIndex = menuIndex;
        menuIndex = menuIndex == 0 ? MENU_COUNT - 1 : menuIndex - 1;
        drawMenuLine(oldIndex, false);
        drawMenuLine(menuIndex, true);
    }

    if (buttonPressed(btnNext)) {
        uint8_t oldIndex = menuIndex;
        menuIndex = (menuIndex + 1) % MENU_COUNT;
        drawMenuLine(oldIndex, false);
        drawMenuLine(menuIndex, true);
    }

    if (buttonPressed(btnOk)) {
        if (menuIndex == 0) {
            stateData.phraseMode = (stateData.phraseMode + 1) % 3;
            applyModeChange(now);
            drawMenuLine(menuIndex, true);
        } else if (menuIndex == 1) {
            stateData.mood = (stateData.mood + 1) % 3;
            applyModeChange(now);
            drawMenuLine(menuIndex, true);
        } else if (menuIndex == 2) {
            enterEditTime(now);
            drawEditTimeScreen();
        } else if (menuIndex == 3) {
            enterEditDate(now);
            drawEditDateScreen();
        } else if (menuIndex == 4) {
            stateData.animEnabled = stateData.animEnabled ? 0 : 1;
            startPhraseAnimation(now);
            markStateDirty();
            drawMenuLine(menuIndex, true);
        } else if (menuIndex == 5) {
            stateData.brightness++;
            if (stateData.brightness > 5) {
                stateData.brightness = 1;
            }
            updateRenderContext(now);
            markStateDirty();
        }
    }

    if (buttonPressed(btnMenu)) {
        screenMode = SCREEN_MAIN;
        startPhraseAnimation(now, PHRASE_ANIM_ENTRY_MS);
        drawFullMainScreen(now);
    }
}

// Обрабатывает кнопки на экране настройки времени.
void handleEditTime(const DateTime& now) {
    if (buttonPressed(btnPrev)) {
        if (editField == 0) {
            editHour = editHour == 0 ? 23 : editHour - 1;
            drawEditTimeValue();
            drawEditTimeSelection();
        } else if (editField == 1) {
            editMinute = editMinute == 0 ? 59 : editMinute - 1;
            drawEditTimeValue();
            drawEditTimeSelection();
        }
    }

    if (buttonPressed(btnNext)) {
        if (editField == 0) {
            editHour = editHour == 23 ? 0 : editHour + 1;
            drawEditTimeValue();
            drawEditTimeSelection();
        } else if (editField == 1) {
            editMinute = editMinute == 59 ? 0 : editMinute + 1;
            drawEditTimeValue();
            drawEditTimeSelection();
        }
    }

    if (buttonPressed(btnOk)) {
        if (editField == 0) {
            editField = 1;
            drawEditTimeValue();
            drawEditTimeSelection();
            drawEditTimeSaveLabel();
        } else if (editField == 1) {
            editField = 2;
            drawEditTimeValue();
            drawEditTimeSelection();
            drawEditTimeSaveLabel();
        } else {
            rtc.adjust(DateTime(now.year(), now.month(), now.day(), editHour, editMinute, 0));
            DateTime updated = rtc.now();
            syncPhraseFromContext(updated, false);
            startPhraseAnimation(updated);
            markStateDirty();
            lastHour = updated.hour();
            lastMinute = updated.minute();
            lastSecond = updated.second();
            lastDateKey = updated.year() * 10000 + updated.month() * 100 + updated.day();
            lastDayOfWeek = updated.dayOfTheWeek();
            lastDayPart = getDayPart(updated.hour());
            screenMode = SCREEN_MENU;
            drawMenuScreen();
        }
    }

    if (buttonPressed(btnMenu)) {
        screenMode = SCREEN_MENU;
        drawMenuScreen();
    }
}

// Обрабатывает кнопки на экране настройки даты.
void handleEditDate(const DateTime& now) {
    if (buttonPressed(btnPrev)) {
        if (editField == 0) {
            editDay--;
            if (editDay < 1) {
                editDay = daysInMonth(editMonth, editYear);
            }
            drawEditDateValue();
            drawEditDateSelection();
        } else if (editField == 1) {
            editMonth--;
            if (editMonth < 1) {
                editMonth = 12;
            }
            if (editDay > daysInMonth(editMonth, editYear)) {
                editDay = daysInMonth(editMonth, editYear);
            }
            drawEditDateValue();
            drawEditDateSelection();
        } else if (editField == 2) {
            editYear--;
            if (editYear < 2024) {
                editYear = 2035;
            }
            if (editDay > daysInMonth(editMonth, editYear)) {
                editDay = daysInMonth(editMonth, editYear);
            }
            drawEditDateValue();
            drawEditDateSelection();
        }
    }

    if (buttonPressed(btnNext)) {
        if (editField == 0) {
            editDay++;
            if (editDay > daysInMonth(editMonth, editYear)) {
                editDay = 1;
            }
            drawEditDateValue();
            drawEditDateSelection();
        } else if (editField == 1) {
            editMonth++;
            if (editMonth > 12) {
                editMonth = 1;
            }
            if (editDay > daysInMonth(editMonth, editYear)) {
                editDay = daysInMonth(editMonth, editYear);
            }
            drawEditDateValue();
            drawEditDateSelection();
        } else if (editField == 2) {
            editYear++;
            if (editYear > 2035) {
                editYear = 2024;
            }
            if (editDay > daysInMonth(editMonth, editYear)) {
                editDay = daysInMonth(editMonth, editYear);
            }
            drawEditDateValue();
            drawEditDateSelection();
        }
    }

    if (buttonPressed(btnOk)) {
        if (editField < 2) {
            editField++;
            drawEditDateValue();
            drawEditDateSelection();
            drawEditDateSaveLabel();
        } else if (editField == 2) {
            editField = 3;
            drawEditDateValue();
            drawEditDateSelection();
            drawEditDateSaveLabel();
        } else {
            rtc.adjust(DateTime(editYear, editMonth, editDay, now.hour(), now.minute(), now.second()));
            DateTime updated = rtc.now();
            syncPhraseFromContext(updated, false);
            startPhraseAnimation(updated);
            markStateDirty();
            lastHour = updated.hour();
            lastMinute = updated.minute();
            lastSecond = updated.second();
            lastDateKey = updated.year() * 10000 + updated.month() * 100 + updated.day();
            lastDayOfWeek = updated.dayOfTheWeek();
            lastDayPart = getDayPart(updated.hour());
            screenMode = SCREEN_MENU;
            drawMenuScreen();
        }
    }

    if (buttonPressed(btnMenu)) {
        screenMode = SCREEN_MENU;
        drawMenuScreen();
    }
}


// ----- Стандартные точки входа Arduino -----
void setup() {
    Serial.begin(115200);

    pinMode(BTN_PREV, INPUT_PULLUP);
    pinMode(BTN_NEXT, INPUT_PULLUP);
    pinMode(BTN_OK, INPUT_PULLUP);
    pinMode(BTN_MENU, INPUT_PULLUP);

    pinMode(LED_GREEN, OUTPUT);
    pinMode(LED_YELLOW, OUTPUT);
    pinMode(LED_RED, OUTPUT);
    pinMode(LED_BLUE, OUTPUT);

    Wire.begin();
    loadState();

    if (!rtc.begin()) {
        while (true) {
            delay(100);
        }
    }

    if (rtc.lostPower() || FORCE_SET_TIME) {
        rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
    }

    tft.begin();
    tft.setRotation(1);
    tft.fillScreen(bgColor());

    DateTime now = rtc.now();
    randomSeed(now.unixtime());
    updateRenderContext(now);
    syncPhraseFromContext(now, false);
    startPhraseAnimation(now);
    drawFullMainScreen(now);
    lastRenderedBrightnessLevel = activeBrightnessLevel;
    lastRenderedNightMode = activeNightMode;

    lastHour = now.hour();
    lastMinute = now.minute();
    lastSecond = now.second();
    lastDateKey = now.year() * 10000 + now.month() * 100 + now.day();
    lastDayOfWeek = now.dayOfTheWeek();
    lastDayPart = getDayPart(now.hour());

    updateLeds();
}

// Главный цикл: обрабатывает кнопки, обновляет экран, анимации и сохраняет состояние.
void loop() {
    DateTime now = rtc.now();
    updateRenderContext(now);

    if (activeBrightnessLevel != lastRenderedBrightnessLevel || activeNightMode != lastRenderedNightMode) {
        phraseAnimActive = false;
        startPhraseAnimation(now, 35);
        redrawCurrentScreen(now);
        lastRenderedBrightnessLevel = activeBrightnessLevel;
        lastRenderedNightMode = activeNightMode;
    }

    if (screenMode == SCREEN_MAIN) {
        handleMainScreen(now);
    } else if (screenMode == SCREEN_MENU) {
        handleMenuScreen(now);
    } else if (screenMode == SCREEN_EDIT_TIME) {
        handleEditTime(now);
    } else if (screenMode == SCREEN_EDIT_DATE) {
        handleEditDate(now);
    }

    if (screenMode == SCREEN_MAIN) {
        int dateKey = now.year() * 10000 + now.month() * 100 + now.day();
        int dayPart = getDayPart(now.hour());

        if (now.hour() != lastHour) {
            drawHourBox(now.hour());
            lastHour = now.hour();
        }

        if (now.minute() != lastMinute) {
            drawMinuteBox(now.minute());
            lastMinute = now.minute();
        }

        if (now.second() != lastSecond) {
            drawSecondBox(now.second());
            lastSecond = now.second();
        }

        if (dateKey != lastDateKey || now.dayOfTheWeek() != lastDayOfWeek || dayPart != lastDayPart) {
            if (dateKey != lastDateKey || dayPart != lastDayPart) {
                syncPhraseFromContext(now, false);
                startPhraseAnimation(now);
            }

            drawDayDateArea(now);
            drawStatusArea(now);
            drawPhraseArea(now);

            lastDateKey = dateKey;
            lastDayOfWeek = now.dayOfTheWeek();
            lastDayPart = dayPart;
            markStateDirty();
        }

        if (phraseAnimActive && millis() - lastPhraseAnimAt >= phraseAnimStepMs) {
            lastPhraseAnimAt = millis();
            phraseRevealCount = phraseRevealTotal;
            phraseAnimActive = false;
            lastPhraseCycleAt = millis();
            drawPhraseText(now);
        }

        if (isPhraseAnimationAllowed() && !phraseAnimActive && millis() - lastPhraseCycleAt >= PHRASE_ANIM_REPEAT_MS) {
            startPhraseAnimation(now, 35);
            drawPhraseText(now);
        }
    }

    updateLeds();
    maybeSaveState();
    delay(5);
}
