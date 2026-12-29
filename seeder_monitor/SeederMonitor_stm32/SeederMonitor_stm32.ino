/*
 * =========================================================================
 * МОНІТОР ВИСІВУ СІВАЛКИ (8 РЯДКІВ) - MASTER v7.8 ДЛЯ STM32 MAPLE MINI
 * ДЛЯ STM32 MAPLE MINI, BLUEPILL_F103CB
 * Мікроконтролер: STM32F103CBT6 (72 МГц, 128 КБ Flash, 20 КБ RAM)
 * Ядро: STM32duino (STMicroelectronics STM32 MCU based boards)
 * Повністю автономний режим: 8 сошників + 8 шестерень приводу + 2 колеса
 * без зовнішньої плати SLAVE!
 * + Режим налагодження окремого висівного агрегату (Екран 9, RAM-тест)
 * + Повний програмний антибрязкіт (debounce) кнопок CAL та MODE
 * + Керування фейковими лічильниками для вимкнених у Bypass рядків
 * -------------------------------------------------------------------------
 * ВАЖЛИВО ПРО ПІДКЛЮЧЕННЯ ДАТЧИКІВ ТА ДИСПЛЕЯ (ЛОГІКА 3.3V / 5V TOLERANT):
 * -------------------------------------------------------------------------
 * 1. Датчики насіння (8 сошників, EXTI0..EXTI4, EXTI6..EXTI8):
 *    - Піни: PA1, PA2, PA3, PA4, PA0, PA6, PA7, PA8 (рядки 1..8)
 *    Входи налаштовані як INPUT_PULLUP (внутрішня підтяжка до 3.3В / зовнішня
 *    підтяжка), спрацьовування фіксується по спаду сигналу (FALLING —
 *    NPN-вихід у GND).
 *
 * 2. Датчики приводу шестерень (8 рядків, пряме підключення до Maple Mini/Blue Pill):
 *    - Піни: PB0, PB2 (PB2-Maple Mini/PB1-Blue Pill),
 *	#if defined(ARDUINO_MAPLEMINI_F103CB) || defined(VARIANT_MAPLEMINI)
 *	#define GEAR_PIN_ROW_2 PB2  // Привід 2 (polling TIM3, Maple Mini)
 *	#elif defined(ARDUINO_BLUEPILL_F103C8) || defined(ARDUINO_BLUEPILL_F103CB)
 *	#define GEAR_PIN_ROW_2 PB1  // Привід 2 (polling TIM3, Blue Pill)
 *	#else
 *	#define GEAR_PIN_ROW_2 PB2  // Запасний варіант за замовчуванням
 *	#endif 
 * 	PB3, PB4, PB10, PB11, PB12, PB13 (PB3/PB4 — після зняття JTAG)
 *    - Входи налаштовані як INPUT_PULLUP (активний спад FALLING, опитування
 *      апаратним таймером TIM3 кожні 250 мкс / 4 кГц із антибрязкотом).
 *    - Якщо датчик живиться від 12В/24В — підключати через діод (катодом до
 *      датчика, анодом до піна STM32) та підтяжку 4.7 кОм до +3.3В (або +5В).
 *
 * 3. Датчики колес (EXTI5, EXTI15):
 *    - LEFT = PB9
 *    - RIGHT = PA15 (EXTI15, після зняття JTAG у setup())
 *
 * 4. Дисплей LCD 20x4 I2C:
 *    - Wire (I2C1): SDA = PB7, SCL = PB6 (підтяжка 4.7 кОм до +3.3V)
 *
 * 5. Кнопки та зумер:
 *    - Кнопка CAL:	PB14 (Калібрування / Зміна параметрів у меню, на GND)
 *    - Кнопка MODE:	PB15 (Коротке: зміна екрана; 0.8с: курсор; 5с: скидання, на GND)
 *    - Зумер:		PB8, вихід
 *
 * 6. Телеметрія та зв'язок:
 *    - Serial (USB CDC на платі Maple Mini, /dev/ttyACM0): 115200 бод
 *    - Serial1 (USART1: TX1 = PA9, RX1 = PA10): 115200 бод (роутер / HC-05)
 *
 * =========================================================================
 */

#include <Arduino.h>
#include <Wire.h>
#include <EEPROM.h>
#include <string.h>
#include <math.h>
#include <IWatchdog.h> // [3.6] Апаратний Watchdog

static const uint16_t CFG_MAGIC_V6 = 0x55C7;
static const uint16_t FLD_MAGIC_V6 = 0x55F7;
static const int EEPROM_CFG_ADDR   = 0;
static const int EEPROM_FLD_ADDR   = 64;

static const uint8_t NUM_ROWS = 8;
static const uint8_t LCD_I2C_ADDR = 0x27;
static const uint8_t LCD_PIN_SCL = PB6;
static const uint8_t LCD_PIN_SDA = PB7;

// Призначення пінів датчиків насіння по рядках (1..8)
#define SEED_PIN_ROW_1 PA1 // Рядок 1: EXTI1
#define SEED_PIN_ROW_2 PA2 // Рядок 2: EXTI2
#define SEED_PIN_ROW_3 PA3 // Рядок 3: EXTI3
#define SEED_PIN_ROW_4 PA4 // Рядок 4: EXTI4
#define SEED_PIN_ROW_5 PA0 // Рядок 5: EXTI0
#define SEED_PIN_ROW_6 PA6 // Рядок 6: EXTI6
#define SEED_PIN_ROW_7 PA7 // Рядок 7: EXTI7
#define SEED_PIN_ROW_8 PA8 // Рядок 8: EXTI8

// Допоміжні макроси для склеювання "PB" + число
#define _PB(n) PB##n
#define PB(n)  _PB(n)
// Задаємо номер піна в ОДНОМУ місці:
#if defined(ARDUINO_BLUEPILL_F103C8) || defined(ARDUINO_BLUEPILL_F103CB)
  #define GEAR_ROW2_BIT 1		    // Blue Pill: PB1
static const uint8_t SPEED_PIN_LEFT = PB9;  // Blue Pill: PB9
#else
  #define GEAR_ROW2_BIT 2		    // Maple Mini / default: PB2
static const uint8_t SPEED_PIN_LEFT = PB5;  // (EXTI5) Maple Mini
#endif
static const uint8_t SPEED_PIN_RIGHT = PA15; // EXTI15 (після зняття JTAG)

// Призначення пінів датчиків приводу шестерень по рядках (1..8)
#define GEAR_PIN_ROW_1 PB0  // Привід 1 (polling TIM3)
#define GEAR_PIN_ROW_2 PB(GEAR_ROW2_BIT) // Привід 2 (автоматично PB1 або PB2)
#define GEAR_PIN_ROW_3 PB3  // Привід 3 (polling TIM3, звільняється від JTAG у setup)
#define GEAR_PIN_ROW_4 PB4  // Привід 4 (polling TIM3, звільняється від JTAG у setup)
#define GEAR_PIN_ROW_5 PB10 // Привід 5 (polling TIM3)
#define GEAR_PIN_ROW_6 PB11 // Привід 6 (polling TIM3)
#define GEAR_PIN_ROW_7 PB12 // Привід 7 (polling TIM3)
#define GEAR_PIN_ROW_8 PB13 // Привід 8 (polling TIM3)

static const uint8_t SEED_PINS[NUM_ROWS] = {
  SEED_PIN_ROW_1,
  SEED_PIN_ROW_2,
  SEED_PIN_ROW_3,
  SEED_PIN_ROW_4,
  SEED_PIN_ROW_5,
  SEED_PIN_ROW_6,
  SEED_PIN_ROW_7,
  SEED_PIN_ROW_8
};

static const uint8_t GEAR_PINS[NUM_ROWS] = {
  GEAR_PIN_ROW_1,
  GEAR_PIN_ROW_2,
  GEAR_PIN_ROW_3,
  GEAR_PIN_ROW_4,
  GEAR_PIN_ROW_5,
  GEAR_PIN_ROW_6,
  GEAR_PIN_ROW_7,
  GEAR_PIN_ROW_8
};

// Бітові маски пінів датчиків шестерень на порту GPIOB для швидкого читання в ISR
static const uint16_t GEAR_PIN_MASKS[NUM_ROWS] = {
  (1U << 0),  // PB0
  (1U << GEAR_ROW2_BIT), // Автоматично (1U << 1) для Blue Pill або (1U << 2) для Maple Mini
  (1U << 3),  // PB3
  (1U << 4),  // PB4
  (1U << 10), // PB10
  (1U << 11), // PB11
  (1U << 12), // PB12
  (1U << 13)  // PB13
};
static const uint8_t BTN_CAL_PIN  = PB14; // на GND, INPUT_PULLUP
static const uint8_t BTN_MODE_PIN = PB15; // на GND, INPUT_PULLUP
static const uint8_t BUZZER_PIN   = PB8;  // OUTPUT

bool cfgDirty = false;
uint32_t cfgDirtyAtMs = 0;

// =========================================================================
// ДРАЙВЕР LCD 20x4 I2C (PCF8574) НА СТАНДАРТНОМУ Wire
// =========================================================================
class Maple_LCD_I2C {
private:
  uint8_t _addr;
  uint8_t _backlight;

  void expanderWrite(uint8_t data) {
    Wire.beginTransmission(_addr);
    Wire.write(data | _backlight);
    Wire.endTransmission();
  }

  void pulseEnable(uint8_t data) {
    expanderWrite(data | 0x04);
    delayMicroseconds(1);
    expanderWrite(data & ~0x04);
    delayMicroseconds(45);
  }

  void write4bits(uint8_t value) {
    expanderWrite(value);
    pulseEnable(value);
  }

  void send(uint8_t value, uint8_t mode) {
    write4bits((value & 0xF0) | mode);
    write4bits(((value << 4) & 0xF0) | mode);
  }

public:
  explicit Maple_LCD_I2C(uint8_t addr) : _addr(addr), _backlight(0x08) {}

  void init() {
    delay(50);
    expanderWrite(0);
    delay(10);
    write4bits(0x30);
    delayMicroseconds(4500);
    write4bits(0x30);
    delayMicroseconds(4500);
    write4bits(0x30);
    delayMicroseconds(150);
    write4bits(0x20);

    command(0x28);
    command(0x0C);
    clear();
    command(0x06);
  }

  void clear() {
    command(0x01);
    delayMicroseconds(2000);
  }

  void setCursor(uint8_t col, uint8_t row) {
    static const uint8_t rowOffsets[4] = {0x00, 0x40, 0x14, 0x54};
    if (row > 3) row = 3;
    command(0x80 | (col + rowOffsets[row]));
  }

  void createChar(uint8_t location, const uint8_t charmap[8]) {
    location &= 0x07;
    command(0x40 | (location << 3));
    for (uint8_t i = 0; i < 8; i++) {
      write(charmap[i]);
    }
  }

  inline void command(uint8_t value) {
    send(value, 0x00);
  }

  inline void write(uint8_t value) {
    send(value, 0x01);
  }
};

Maple_LCD_I2C lcd(LCD_I2C_ADDR);
bool lcdConnected = false;

// =========================================================================
// СТРУКТУРИ КОНФІГУРАЦІЇ ТА СТАТИСТИКИ ПОЛЯ
// =========================================================================
struct SettingsData {
  uint16_t magic;
  uint32_t distUm;
  float norm;
  float width;
  float teethPerM;
  uint8_t profile;
  uint16_t dblMs;
  uint8_t maxDblPct;
  uint8_t link;
  uint8_t slipPct;
  uint8_t speedMask;
  uint8_t seedMask;
  uint8_t gearMask;
  uint8_t fakeMask;    // Маска увімкнення фейкових лічильників для Bypass (біт 0..7)
};

struct FieldData {
  uint16_t magic;
  float distMeters;
  float area;
  uint32_t seeds[NUM_ROWS];
  uint32_t doublets[NUM_ROWS];
  uint32_t triplets[NUM_ROWS];
};

// =========================================================================
// ЗМІННІ ПЕРЕРИВАНЬ ТА СТАНУ СИСТЕМИ
// =========================================================================
volatile uint32_t seedCounts[NUM_ROWS] = {0};
volatile uint32_t doubletCounts[NUM_ROWS] = {0};
volatile uint32_t tripletCounts[NUM_ROWS] = {0};
volatile uint32_t lastSeedTimes[NUM_ROWS] = {0};         // Час останнього імпульсу у мс
volatile uint32_t lastSeedPulseUs[NUM_ROWS] = {0};       // Мітка спаду попередньої насінини (мкс)
volatile uint32_t lastTriggerTimes[NUM_ROWS] = {0};
volatile uint8_t burstCount[NUM_ROWS] = {0};
// [2.4] Окремий прапорець замість перевірки lastSeedTimes[row] == 0 (для коректного розрахунку pauseTenthsMs)
volatile bool hasSeedStarted[NUM_ROWS] = {false, false, false, false, false, false, false, false};

volatile uint32_t pulsesLeft = 0;
volatile uint32_t pulsesRight = 0;
volatile uint32_t lastSpeedPulseTime = 0;
volatile uint32_t lastSpeedUsLeft = 0;
volatile uint32_t lastSpeedUsRight = 0;
volatile uint32_t intervalUsLeft = 0;
volatile uint32_t intervalUsRight = 0;

volatile bool speedLeftEnabled = true;
volatile bool speedRightEnabled = true;
volatile bool seedRowEnabled[NUM_ROWS] = {true, true, true, true, true, true, true, true};
// [1.2] Додано volatile для gearRowEnabled, бо читається в ISR таймера TIM3
volatile bool gearRowEnabled[NUM_ROWS] = {true, true, true, true, true, true, true, true};
bool fakeCountEnabled[NUM_ROWS] = {false, false, false, false, false, false, false, false};

// =========================================================================
// ЗМІННІ РЕЖИМУ НАЛАГОДЖЕННЯ ОКРЕМОГО ВИСІВНОГО АГРЕГАТУ (RAM ONLY)
// =========================================================================
volatile bool debugModeActive = false;
volatile uint8_t debugTargetRow = 0;          // 0..7
volatile uint32_t debugDblTenthsMs = 80;       // Поріг паузи двійника в десятках мс
volatile uint32_t debugTrpTenthsMs = 80;       // Поріг паузи трійника в десятках мс
uint8_t debugDblLimPct = 15;                  // Ліміт двійників (%)
uint8_t debugTrpLimPct = 5;                   // Ліміт трійників (%)

volatile uint32_t dbgSingleCount = 0;
volatile uint32_t dbgDoubletCount = 0;
volatile uint32_t dbgTripletCount = 0;
volatile uint32_t dbgTotalSeeds = 0;
volatile uint32_t dbgLastSeedMs = 0;
volatile uint32_t dbgLastSeedUs = 0;
volatile uint32_t dbgLastTrigUs = 0;
volatile bool dbgHasSeedStarted = false;      // [2.4] Прапорець старту для режиму налагодження
volatile uint8_t dbgBurstState = 0;
volatile int32_t dbgLastPauseTenthsMs = -1;
// Замість 64-бітного uint64_t використовуємо два 32-бітні лічильники
volatile uint32_t dbgPauseSumTenthsMs = 0;
volatile uint32_t dbgPauseSumOverflow = 0;
volatile uint32_t dbgPauseSamples = 0;

volatile uint32_t dbgGearTeeth = 0;
volatile uint32_t dbgSpdPulsesL = 0;
volatile uint32_t dbgSpdPulsesR = 0;

uint8_t dbgCalMode = 0;                       // 0=не відкалібровано, 1=проїзд (м), 2=стенд
uint8_t dbgCalRunState = 0;                   // 0=очікування, 1=іде замір, 2=виконано
float dbgCalMeters = 10.0f;
uint32_t dbgCalStartSpd = 0;
uint32_t dbgCalStartTeeth = 0;
float dbgDistPerSpdPulseM = 0.0f;
float dbgDistPerGearToothM = 0.0f;
float dbgBenchTeethPerRev = 28.0f;
float dbgBenchMetersPerRev = 1.0f;

// Таймери та розрахунки
uint32_t lastCalcTime = 0;
uint32_t motionStartTime = 0;
uint32_t lastLcdUpdate = 0;
uint32_t lastGearWindowMs = 0;
uint32_t lastUartSend = 0;
uint32_t savedMsgTimer = 0;
bool savedMsgActive = false;
uint32_t screenBannerUntil = 0;
bool screenBannerActive = false;
uint32_t statusMsgUntil = 0;
bool statusMsgActive = false;
uint32_t stopStartTime = 0;
uint32_t lastMotionResumeMs = 0;
bool wasMovingForSeedCheck = false;
bool needSave = false;

uint32_t prevSeedCounts[NUM_ROWS] = {0};
uint32_t prevDblCounts[NUM_ROWS] = {0};
uint32_t prevTrpCounts[NUM_ROWS] = {0};
uint32_t prevPulsesLeft = 0;
uint32_t prevPulsesRight = 0;

float currentSpeedKMH = 0.0f;
float filteredSpeedKMH = 0.0f;
uint8_t wheelFaultCode = 0;
bool dblAlarmActive = false;
bool gearAlarmActive = false;

float totalDistanceMeters = 0.0f;
float totalAreaHectares = 0.0f;
float seedsPerHectare = 0.0f;

uint32_t distPerPulseUm = 114286UL;
float targetSeedsPerMeter = 5.0f;
float overspendLimit = 7.0f;
float workingWidth = 5.6f;
float teethPerMeter = 0.0f;

uint8_t cropProfile = 0;
// [1.2] Додано volatile для змінних, що читаються в ISR handleSeedPulse()
volatile uint32_t doubletThresholdTenthsMs = 200;
volatile uint16_t noiseFilterUs = 200;
uint8_t maxDoubletPercent = 15;

uint8_t linkMode = 1;
uint8_t gearSlipLimit = 25;

volatile uint32_t gearTotalTeeth[NUM_ROWS] = {0};
volatile uint8_t gearLastStateMask = 0xFF;
volatile uint8_t gearDebounceTicks[NUM_ROWS] = {0};
uint32_t prevWindowGearTeeth[NUM_ROWS] = {0};
uint16_t gearRateWindow[NUM_ROWS] = {0};
uint8_t gearStatus[NUM_ROWS] = {0};
uint32_t calStartTeeth[NUM_ROWS] = {0};
bool calGearsActive = false;

HardwareTimer *gearPollTimer = nullptr;

static const uint32_t SEED_TIMEOUT_MS = 2500UL;
static const float CALIBRATION_DISTANCE = 10.0f;

enum CalibrationState {
  CAL_NORMAL = 0,
  CAL_WAITING_START = 1,
  CAL_CALIBRATING = 2
};
CalibrationState calState = CAL_NORMAL;

enum ScreenMode {
  SCREEN_MAIN = 0,
  SCREEN_STATS = 1,
  SCREEN_DOUBLETS = 2,
  SCREEN_SPEEDOMETER = 3,
  SCREEN_TUNING = 4,
  SCREEN_GEARS = 5,
  SCREEN_BYPASS = 6,
  SCREEN_WHEEL = 7,
  SCREEN_DEBUG = 8
};
ScreenMode currentScreen = SCREEN_MAIN;
ScreenMode prevScreenBeforeDebug = SCREEN_MAIN;

uint8_t tuningCursor = 0;
uint8_t gearCursor = 0;
uint8_t bypassCursor = 0;
uint8_t wheelCursor = 0;

bool gapStepOneMs = false;

// =========================================================================
// СТАН ТА АНТИБРЯЗКІТ (DEBOUNCE) КНОПОК CAL ТА MODE
// =========================================================================
struct ButtonDebouncer {
  uint8_t pin;
  bool stablePressed;
  bool lastRawPressed;
  uint32_t lastEdgeTime;
  uint32_t pressStartTime;
};

static const uint32_t BTN_DEBOUNCE_MS = 45UL;

ButtonDebouncer debCal  = { BTN_CAL_PIN,  false, false, 0, 0 };
ButtonDebouncer debMode = { BTN_MODE_PIN, false, false, 0, 0 };

bool modeCursorMovedInHold = false;
bool modeResetStartedInHold = false;
bool comboMuteHandled = false;
bool calActionHandledInHold = false;
bool calHoldTonePlayed = false;
bool modeHoldTonePlayed = false;
int lastDisplayedSeconds = -1;

uint32_t calStartLeft = 0;
uint32_t calStartRight = 0;
uint32_t calStartSeeds[NUM_ROWS] = {0};
// [2.3] Статус останньої калібровки: 0=OK, 1=0 імпульсів колеса, 2=0 насінин
uint8_t lastCalResultCode = 0;

bool isMuted = false;
uint32_t lastAlarmBeep = 0;

struct ToneStep {
  uint16_t freq;
  uint16_t durMs;
  uint16_t pauseMs;
};
ToneStep toneQueue[4];
uint8_t toneQHead = 0;
uint8_t toneQTail = 0;
uint32_t toneStepUntil = 0;
bool toneStepActive = false;

char usbRxBuf[48];
uint8_t usbRxIdx = 0;
uint32_t usbRxLastMs = 0;
char uart1RxBuf[48];
uint8_t uart1RxIdx = 0;
uint32_t uart1RxLastMs = 0;
uint8_t lcdCol = 0;

SettingsData persistedCfg;
FieldData persistedField;

// =========================================================================
// ПРОТОТИПИ ФУНКЦІЙ
// =========================================================================
bool checkI2CDevice(uint8_t addr);
void initDefaultStorage();
void flushEEPROMData(int startAddr, const uint8_t *data, size_t len);
void setupInterrupts();
void setupGearTimer();
void onGearTimerTick();
void updateGearWindow(uint32_t now);
void handleSeedPulse(uint8_t row);
void handleSpeedPulseLeft();
void handleSpeedPulseRight();

void resetButtonStates();
void updateButtonDebouncer(ButtonDebouncer &btn, uint32_t now, bool &justPressed, bool &justReleased);

void enterDebugMode(uint8_t row);
void exitDebugMode();
void resetDebugTestCounters();
float getDebugMeasuredMeters();
uint32_t getDebugSpdPulses();

void queueToneForce(uint16_t freq, uint16_t dur, uint16_t pauseAfter = 0);
void playToneForce(uint16_t freq, uint16_t dur);
void playTone(uint16_t freq, uint16_t dur);
void updateToneQueue(uint32_t now);

void ensureCgramMode(bool bigFontMode);
void write_3(uint8_t a, uint8_t b, uint8_t c);
void drawBigGlyph(char ch, int *pos);
void drawBigSpeedString(float spd);

void lcdSetColRow(uint8_t col, uint8_t row);
void lcdBeginRow(uint8_t row);
void lcdEndRow();
void lcdPutC(char c);
void lcdPutS(const char *s);
void lcdPutUL(uint32_t val);
void lcdPutFixed1(float val, uint8_t minIntWidth);
void lcdPutFixed3(float val);
void lcdPutMicronsAsMeters(uint32_t um);
void lcdPutCompact3(uint32_t count);
void lcdPrintDistRow(float distMeters);
void lcdPrintRowPairs(uint8_t startRow, const uint32_t *arrA, const uint32_t *arrB);
void printRowStatus(uint8_t rowIdx, uint32_t cTime, bool isOverspend);

uint8_t getFirstFaultRow(const bool *flags);
uint8_t getFirstGearFaultRow(uint8_t targetCode);
void printDetailedAlarmBanner(bool anyRowClogged, const bool *rowClogged, const bool *rowOverspend);

void showStatusBanner(const char *l1, const char *l2, uint32_t durationMs);
void drawScreenBanner(ScreenMode scr);
void drawMuteBanner(bool muted);

void setSeedRowBypassState(uint8_t row, bool enabled);
void setFakeCountState(uint8_t row, bool enabled);
void resetSpeedTracking();
void saveStatsToEEPROM(const uint32_t *currentSeeds, const uint32_t *currentDbl, const uint32_t *currentTrp);
void resetCounters();

void handleTuningAdjust();
void handleGearAdjust();
void handleBypassAdjust();
void handleWheelAdjust();
void handleButtonCal();
void drawCalibrationScreen();
float getCalibrationPulsesPassed();
void saveSettingsToEEPROM();
void applyCropProfile(uint8_t prof);
void syncCustomNoiseFilter();

void handleAlarms(uint32_t now, bool hasClog);

void pollChannels();
void processSerialStream(Stream &ch, char *buf, uint8_t &idx, size_t bufSize, uint32_t &lastByteMs);
void executeCommand(char *cmd);
bool isStreamReadyForTelemetry(Stream &ch, bool isUsbPort);
void sendTelemetryLine(Stream &ch, uint32_t now, uint32_t totalSeeds, uint32_t totalDbl, uint32_t totalTrp,
                       const uint32_t *snapSeeds, const uint32_t *snapDbl, const uint32_t *snapTrp,
                       const bool *rowClogged, const bool *rowOverspend, bool anyRowClogged);
int parseSimpleInt(const char *s);
float parseSimpleFloat(const char *s);

// =========================================================================
// ПРОГРАМНИЙ АНТИБРЯЗКІТ (DEBOUNCE) НА НАТИСКАННЯ ТА ВІДПУСКАННЯ КНОПОК
// =========================================================================
void resetButtonStates() {
  debCal.stablePressed = false;
  debCal.lastRawPressed = false;
  debCal.lastEdgeTime = 0;
  debCal.pressStartTime = 0;

  debMode.stablePressed = false;
  debMode.lastRawPressed = false;
  debMode.lastEdgeTime = 0;
  debMode.pressStartTime = 0;

  modeCursorMovedInHold = false;
  modeResetStartedInHold = false;
  comboMuteHandled = false;
  calActionHandledInHold = false;
  calHoldTonePlayed = false;
  modeHoldTonePlayed = false;
  lastDisplayedSeconds = -1;
}

void updateButtonDebouncer(ButtonDebouncer &btn, uint32_t now, bool &justPressed, bool &justReleased) {
  justPressed = false;
  justReleased = false;

  bool rawPressed = (digitalRead(btn.pin) == LOW);
  if (rawPressed != btn.lastRawPressed) {
    btn.lastRawPressed = rawPressed;
    btn.lastEdgeTime = now;
  }

  if ((now - btn.lastEdgeTime) >= BTN_DEBOUNCE_MS) {
    if (rawPressed != btn.stablePressed) {
      btn.stablePressed = rawPressed;
      if (btn.stablePressed) {
        btn.pressStartTime = now;
        justPressed = true;
      } else {
        justReleased = true;
      }
    }
  }
}

// =========================================================================
// ІНІЦІАЛІЗАЦІЯ ЗБЕРЕЖЕНИХ ДАНИХ ТА БЕЗПЕЧНА ПЕРЕВІРКА I2C
// =========================================================================
void initDefaultStorage() {
  memset(&persistedCfg, 0, sizeof(persistedCfg));
  persistedCfg.magic = CFG_MAGIC_V6;
  persistedCfg.distUm = distPerPulseUm;
  persistedCfg.norm = targetSeedsPerMeter;
  persistedCfg.width = workingWidth;
  persistedCfg.teethPerM = teethPerMeter;
  persistedCfg.profile = cropProfile;
  persistedCfg.dblMs = (uint16_t)doubletThresholdTenthsMs;
  persistedCfg.maxDblPct = maxDoubletPercent;
  persistedCfg.link = linkMode;
  persistedCfg.slipPct = gearSlipLimit;
  persistedCfg.speedMask = 0x03;
  persistedCfg.seedMask = 0xFF;
  persistedCfg.gearMask = 0xFF;
  persistedCfg.fakeMask = 0x00;

  memset(&persistedField, 0, sizeof(persistedField));
  persistedField.magic = FLD_MAGIC_V6;
  persistedField.distMeters = 0.0f;
  persistedField.area = 0.0f;
}

void flushEEPROMData(int startAddr, const uint8_t *data, size_t len) {
  if (debugModeActive) return;

  bool dirty = false;
  for (size_t i = 0; i < len; i++) {
    if (eeprom_buffered_read_byte(startAddr + (int)i) != data[i]) {
      eeprom_buffered_write_byte(startAddr + (int)i, data[i]);
      dirty = true;
    }
  }
  if (dirty) {
    // [1.3] Примітка: на STM32F103 eeprom_buffer_flush() стирає сторінку Flash (1 КБ),
    // що апаратно призупиняє CPU на ~20-40 мс (Flash stall). Зберігати налаштування
    // та статистику бажано під час зупинки сівалки.
    if (gearPollTimer) gearPollTimer->pause();
    eeprom_buffer_flush();
    if (gearPollTimer) gearPollTimer->resume();
  }
}

bool checkI2CDevice(uint8_t addr) {
  pinMode(LCD_PIN_SDA, INPUT_PULLUP);
  pinMode(LCD_PIN_SCL, INPUT_PULLUP);
  delayMicroseconds(50);
  if (digitalRead(LCD_PIN_SDA) == LOW || digitalRead(LCD_PIN_SCL) == LOW) {
    return false;
  }

  Wire.setSDA(LCD_PIN_SDA);
  Wire.setSCL(LCD_PIN_SCL);
  Wire.begin();
  Wire.setClock(100000);

#if defined(WIRE_HAS_TIMEOUT)
  Wire.setWireTimeout(3000, true);
#elif defined(ARDUINO_ARCH_STM32) && defined(HAL_I2C_MODULE_ENABLED)
  // У STM32duino Wire використовує внутрішні таймаути HAL_I2C
#endif

  Wire.beginTransmission(addr);
  return (Wire.endTransmission() == 0);
}

// =========================================================================
// УПРАВЛІННЯ РЕЖИМОМ НАЛАГОДЖЕННЯ ОКРЕМОГО ВИСІВНОГО АГРЕГАТУ
// =========================================================================
void resetDebugTestCounters() {
  noInterrupts();
  dbgSingleCount = 0;
  dbgDoubletCount = 0;
  dbgTripletCount = 0;
  dbgTotalSeeds = 0;
  dbgLastSeedMs = 0;
  dbgLastSeedUs = 0;
  dbgLastTrigUs = 0;
  dbgHasSeedStarted = false;
  dbgBurstState = 0;
  dbgLastPauseTenthsMs = -1;
  dbgPauseSumTenthsMs = 0;
  dbgPauseSumOverflow = 0;
  dbgPauseSamples = 0;
  dbgGearTeeth = 0;
  dbgSpdPulsesL = 0;
  dbgSpdPulsesR = 0;
  interrupts();
}

uint32_t getDebugSpdPulses() {
  uint32_t l, r;
  noInterrupts();
  l = dbgSpdPulsesL;
  r = dbgSpdPulsesR;
  interrupts();
  if (speedLeftEnabled && speedRightEnabled) {
    return (l >= r) ? l : r;
  }
  if (speedLeftEnabled) return l;
  if (speedRightEnabled) return r;
  return (l >= r) ? l : r;
}

float getDebugMeasuredMeters() {
  if (dbgCalMode == 1 && dbgCalRunState == 2 && dbgDistPerSpdPulseM > 0.0f) {
    uint32_t sp = getDebugSpdPulses();
    uint32_t deltaSp = (sp >= dbgCalStartSpd) ? (sp - dbgCalStartSpd) : sp;
    return (float)deltaSp * dbgDistPerSpdPulseM;
  }
  if (dbgCalMode == 2 && dbgDistPerGearToothM > 0.0f) {
    uint32_t gt;
    noInterrupts();
    gt = dbgGearTeeth;
    interrupts();
    return (float)gt * dbgDistPerGearToothM;
  }
  return 0.0f;
}

void enterDebugMode(uint8_t row) {
  if (row >= NUM_ROWS) row = 0;
  if (!debugModeActive) {
    if (cfgDirty) {
      saveSettingsToEEPROM();
    }
    prevScreenBeforeDebug = currentScreen;
  }
  noInterrupts();
  debugTargetRow = row;
  debugDblTenthsMs = doubletThresholdTenthsMs;       // Поріг паузи двійника в десятках мс
  debugTrpTenthsMs = doubletThresholdTenthsMs;       // Поріг паузи трійника в десятках мс
  debugDblLimPct = maxDoubletPercent;
  debugTrpLimPct = (maxDoubletPercent > 0) ? (maxDoubletPercent / 2 + 1) : 5;
  dbgSingleCount = 0;
  dbgDoubletCount = 0;
  dbgTripletCount = 0;
  dbgTotalSeeds = 0;
  dbgLastSeedMs = 0;
  dbgLastSeedUs = 0;
  dbgLastTrigUs = 0;
  dbgHasSeedStarted = false;
  dbgBurstState = 0;
  dbgLastPauseTenthsMs = -1;
  dbgPauseSumTenthsMs = 0;
  dbgPauseSumOverflow = 0;
  dbgPauseSamples = 0;
  dbgGearTeeth = 0;
  dbgSpdPulsesL = 0;
  dbgSpdPulsesR = 0;
  debugModeActive = true;
  interrupts();

  dbgCalMode = 0;
  dbgCalRunState = 0;
  dbgCalMeters = 10.0f;
  dbgCalStartSpd = 0;
  dbgCalStartTeeth = 0;
  dbgDistPerSpdPulseM = 0.0f;
  dbgDistPerGearToothM = 0.0f;
  dbgBenchTeethPerRev = (teethPerMeter > 0.5f) ? teethPerMeter : 28.0f;
  dbgBenchMetersPerRev = 1.0f;

  calState = CAL_NORMAL;
  calGearsActive = false;
  resetButtonStates();
  screenBannerUntil = 0;
  screenBannerActive = false;
  statusMsgUntil = 0;
  statusMsgActive = false;
  currentScreen = SCREEN_DEBUG;
  lastLcdUpdate = 0;
  if (lcdConnected) {
    ensureCgramMode(false);
    lcd.clear();
  }
  playToneForce(1600, 90);
}

void exitDebugMode() {
  if (!debugModeActive) return;
  noInterrupts();
  debugModeActive = false;
  uint32_t nowMs = millis();
  uint32_t nowUs = micros();
  for (uint8_t i = 0; i < NUM_ROWS; i++) {
    burstCount[i] = 0;
    lastSeedTimes[i] = nowMs;
    lastSeedPulseUs[i] = nowUs;
    hasSeedStarted[i] = (seedCounts[i] > 0);
    prevSeedCounts[i] = seedCounts[i];
    prevDblCounts[i] = doubletCounts[i];
    prevTrpCounts[i] = tripletCounts[i];
    prevWindowGearTeeth[i] = gearTotalTeeth[i];
    gearStatus[i] = 0;
  }
  prevPulsesLeft = pulsesLeft;
  prevPulsesRight = pulsesRight;
  interrupts();

  dbgCalMode = 0;
  dbgCalRunState = 0;
  currentSpeedKMH = 0.0f;
  filteredSpeedKMH = 0.0f;
  motionStartTime = 0;
  wheelFaultCode = 0;
  dblAlarmActive = false;
  gearAlarmActive = false;
  resetButtonStates();

  currentScreen = (prevScreenBeforeDebug < SCREEN_DEBUG) ? prevScreenBeforeDebug : SCREEN_MAIN;
  screenBannerUntil = 0;
  screenBannerActive = false;
  statusMsgUntil = 0;
  statusMsgActive = false;
  lastLcdUpdate = 0;
  if (lcdConnected) {
    ensureCgramMode(false);
    lcd.clear();
  }
  playToneForce(1200, 90);
}

// =========================================================================
// SETUP
// =========================================================================
void setup() {
  __HAL_RCC_AFIO_CLK_ENABLE();
  __HAL_AFIO_REMAP_SWJ_NOJTAG();

  pinMode(PA10, INPUT_PULLUP);

  Serial.begin(115200);
  Serial1.begin(115200);

  lcdConnected = checkI2CDevice(LCD_I2C_ADDR);
  if (lcdConnected) {
    lcd.init();
    ensureCgramMode(false);
  }

  for (uint8_t i = 0; i < NUM_ROWS; i++) {
    pinMode(SEED_PINS[i], INPUT_PULLUP);
    pinMode(GEAR_PINS[i], INPUT_PULLUP);
  }
  pinMode(SPEED_PIN_LEFT, INPUT_PULLUP);
  pinMode(SPEED_PIN_RIGHT, INPUT_PULLUP);

  pinMode(BTN_CAL_PIN, INPUT_PULLUP);
  pinMode(BTN_MODE_PIN, INPUT_PULLUP);
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);

  initDefaultStorage();

  eeprom_buffer_fill();
  SettingsData loadedCfg;
  uint8_t *cfgBytes = (uint8_t *)&loadedCfg;
  for (size_t i = 0; i < sizeof(SettingsData); i++) {
    cfgBytes[i] = eeprom_buffered_read_byte(EEPROM_CFG_ADDR + (int)i);
  }

  if (loadedCfg.magic == CFG_MAGIC_V6 && loadedCfg.distUm >= 500UL && loadedCfg.distUm <= 10000000UL) {
    persistedCfg = loadedCfg;
    distPerPulseUm = persistedCfg.distUm;
    targetSeedsPerMeter = persistedCfg.norm;
    overspendLimit = targetSeedsPerMeter * 1.4f;
    workingWidth = persistedCfg.width;
    teethPerMeter = persistedCfg.teethPerM;
    cropProfile = persistedCfg.profile;
    uint32_t loadedTenths = (persistedCfg.dblMs > 0) ? (uint32_t)persistedCfg.dblMs : 80UL;
    if (loadedTenths < 1UL) loadedTenths = 1UL;
    if (loadedTenths > 2000UL) loadedTenths = 2000UL;
    doubletThresholdTenthsMs = loadedTenths;
    maxDoubletPercent = persistedCfg.maxDblPct;
    linkMode = (persistedCfg.link != 0) ? 1 : 0;
    gearSlipLimit = persistedCfg.slipPct;

    speedLeftEnabled = (persistedCfg.speedMask & 0x01) != 0;
    speedRightEnabled = (persistedCfg.speedMask & 0x02) != 0;
    for (uint8_t i = 0; i < NUM_ROWS; i++) {
      seedRowEnabled[i] = (persistedCfg.seedMask & (1 << i)) != 0;
      gearRowEnabled[i] = (persistedCfg.gearMask & (1 << i)) != 0;
      fakeCountEnabled[i] = (persistedCfg.fakeMask & (1 << i)) != 0;
    }

    if (cropProfile == 3) {
      doubletThresholdTenthsMs = loadedTenths;
      syncCustomNoiseFilter();
    } else {
      applyCropProfile(cropProfile);
    }
  } else {
    saveSettingsToEEPROM();
  }

  FieldData loadedField;
  uint8_t *fldBytes = (uint8_t *)&loadedField;
  for (size_t i = 0; i < sizeof(FieldData); i++) {
    fldBytes[i] = eeprom_buffered_read_byte(EEPROM_FLD_ADDR + (int)i);
  }

  if (loadedField.magic == FLD_MAGIC_V6 && loadedField.distMeters >= 0.0f && loadedField.distMeters < 10000000.0f) {
    persistedField = loadedField;
    totalDistanceMeters = persistedField.distMeters;
    if (persistedField.area >= 0.0f && persistedField.area < 100000.0f) {
      totalAreaHectares = persistedField.area;
    } else {
      totalAreaHectares = (totalDistanceMeters * workingWidth) / 10000.0f;
    }
    uint32_t sumRestoredSeeds = 0;
    for (uint8_t i = 0; i < NUM_ROWS; i++) {
      seedCounts[i] = persistedField.seeds[i];
      doubletCounts[i] = persistedField.doublets[i];
      tripletCounts[i] = persistedField.triplets[i];
      prevSeedCounts[i] = seedCounts[i];
      prevDblCounts[i] = doubletCounts[i];
      prevTrpCounts[i] = tripletCounts[i];
      hasSeedStarted[i] = false;
      sumRestoredSeeds += seedCounts[i];
    }
    if (totalAreaHectares > 0.005f) {
      seedsPerHectare = (float)sumRestoredSeeds / totalAreaHectares;
    }
  }

  setupInterrupts();
  setupGearTimer();

  // [3.6] Ініціалізація незалежного сторожового таймера IWDG (2 секунди)
  IWatchdog.begin(2000000);

  playTone(1500, 80);
}

// =========================================================================
// ГОЛОВНИЙ ЦИКЛ LOOP
// =========================================================================
void loop() {
  IWatchdog.reload(); // [3.6] Скидання сторожового таймера на кожній ітерації loop()

  uint32_t currentTime = millis();

  updateToneQueue(currentTime);
  pollChannels();

  if (cfgDirty && !debugModeActive && (currentTime - cfgDirtyAtMs >= 2500UL)) {
    cfgDirty = false;
    saveSettingsToEEPROM();
  }

  if (debugModeActive) {
    if (currentTime - lastUartSend >= 250UL) {
      lastUartSend = currentTime;
      uint32_t dummyArr[NUM_ROWS] = {0};
      bool dummyFlags[NUM_ROWS] = {false};
      if (isStreamReadyForTelemetry(Serial, true)) {
        sendTelemetryLine(Serial, currentTime, 0, 0, 0, dummyArr, dummyArr, dummyArr, dummyFlags, dummyFlags, false);
      }
      if (isStreamReadyForTelemetry(Serial1, false)) {
        sendTelemetryLine(Serial1, currentTime, 0, 0, 0, dummyArr, dummyArr, dummyArr, dummyFlags, dummyFlags, false);
      }
    }

    if (lcdConnected && (lastLcdUpdate == 0 || (currentTime - lastLcdUpdate >= 300UL))) {
      lastLcdUpdate = currentTime;
      uint32_t sCnt, dCnt, tCnt, gCnt, dblTenths;
      uint8_t tRow;
      noInterrupts();
      sCnt = dbgSingleCount;
      dCnt = dbgDoubletCount;
      tCnt = dbgTripletCount;
      gCnt = dbgGearTeeth;
      dblTenths = debugDblTenthsMs;
      tRow = debugTargetRow;
      interrupts();

      ensureCgramMode(false);
      lcdBeginRow(0);
      lcdPutS("=== DEBUG ROW "); lcdPutUL((uint32_t)tRow + 1UL); lcdPutS(" ===");
      lcdEndRow();

      lcdBeginRow(1);
      lcdPutS("PAUSE D<="); lcdPutFixed1((float)dblTenths / 10.0f, 1); lcdPutS("ms");
      lcdEndRow();

      lcdBeginRow(2);
      lcdPutS("1:"); lcdPutUL(sCnt);
      lcdPutS(" D:"); lcdPutUL(dCnt);
      lcdPutS(" T:"); lcdPutUL(tCnt);
      lcdEndRow();

      lcdBeginRow(3);
      lcdPutS("G:"); lcdPutUL(gCnt);
      lcdPutS(" BTNS:LOCKED");
      lcdEndRow();
    }
    return;
  }

  bool calJustPressed = false, calJustReleased = false;
  bool modeJustPressed = false, modeJustReleased = false;

  updateButtonDebouncer(debCal, currentTime, calJustPressed, calJustReleased);
  updateButtonDebouncer(debMode, currentTime, modeJustPressed, modeJustReleased);

  if (calJustPressed) {
    calActionHandledInHold = false;
    calHoldTonePlayed = false;
  }

  if (modeJustPressed) {
    modeCursorMovedInHold = false;
    modeResetStartedInHold = false;
    modeHoldTonePlayed = false;
    lastDisplayedSeconds = -1;
  }

  bool calPressed = debCal.stablePressed;
  bool modePressed = debMode.stablePressed;

  if (!calPressed && !modePressed) {
    comboMuteHandled = false;
  }

  if (calJustPressed && !debMode.stablePressed) {
    playTone(1900, 45);
  }
  if (modeJustPressed && !debCal.stablePressed) {
    playTone(1150, 45);
  }

  if (calPressed && modePressed) {
    if (!comboMuteHandled) {
      comboMuteHandled = true;
      calActionHandledInHold = true;
      calHoldTonePlayed = true;
      modeCursorMovedInHold = true;
      modeResetStartedInHold = true;
      modeHoldTonePlayed = true;
      isMuted = !isMuted;
      playToneForce(isMuted ? 600 : 2000, 120);
      screenBannerUntil = currentTime + 2500UL;
      screenBannerActive = true;
      statusMsgUntil = 0;
      statusMsgActive = false;
      if (lcdConnected) drawMuteBanner(isMuted);
      lastLcdUpdate = 0;
    }
  }

  bool isGapTuningSelected = (currentScreen == SCREEN_TUNING && calState == CAL_NORMAL && tuningCursor == 1);

  if (isGapTuningSelected) {
    if (calPressed && !modePressed && !comboMuteHandled && !calActionHandledInHold) {
      if ((currentTime - debCal.pressStartTime) >= 1000UL) {
        calActionHandledInHold = true;
        calHoldTonePlayed = true;
        gapStepOneMs = !gapStepOneMs;
        screenBannerUntil = 0;
        screenBannerActive = false;
        statusMsgUntil = 0;
        statusMsgActive = false;
        playTone(gapStepOneMs ? 2500 : 1500, 90);
        lastLcdUpdate = 0;
      }
    } else if (calJustReleased && !comboMuteHandled && !calActionHandledInHold) {
      calActionHandledInHold = true;
      screenBannerUntil = 0;
      screenBannerActive = false;
      statusMsgUntil = 0;
      statusMsgActive = false;
      handleTuningAdjust();
      lastLcdUpdate = 0;
    }
  } else if (calPressed && !modePressed && !comboMuteHandled && !calActionHandledInHold) {
    calActionHandledInHold = true;
    calHoldTonePlayed = true;
    screenBannerUntil = 0;
    screenBannerActive = false;
    statusMsgUntil = 0;
    statusMsgActive = false;
    if (currentScreen == SCREEN_TUNING && calState == CAL_NORMAL) handleTuningAdjust();
    else if (currentScreen == SCREEN_GEARS && calState == CAL_NORMAL) handleGearAdjust();
    else if (currentScreen == SCREEN_BYPASS && calState == CAL_NORMAL) handleBypassAdjust();
    else if (currentScreen == SCREEN_WHEEL && calState == CAL_NORMAL) handleWheelAdjust();
    else handleButtonCal();
    lastLcdUpdate = 0;
  }

  bool isSettingsScreen = (currentScreen == SCREEN_TUNING || currentScreen == SCREEN_GEARS ||
                           currentScreen == SCREEN_BYPASS || currentScreen == SCREEN_WHEEL);
  bool suppressMainLcd = false;

  if (modePressed && !calPressed && !comboMuteHandled) {
    uint32_t holdTime = currentTime - debMode.pressStartTime;

    if (holdTime >= 800UL && !modeHoldTonePlayed) {
      modeHoldTonePlayed = true;
      playTone(800, 85);
    }

    if (isSettingsScreen) {
      if (holdTime >= 800UL && !modeCursorMovedInHold) {
        modeCursorMovedInHold = true;
        screenBannerUntil = 0;
        screenBannerActive = false;
        statusMsgUntil = 0;
        statusMsgActive = false;
        if (currentScreen == SCREEN_TUNING) tuningCursor = (tuningCursor + 1) % 5;
        else if (currentScreen == SCREEN_GEARS) gearCursor = (gearCursor + 1) % 2;
        else if (currentScreen == SCREEN_BYPASS) bypassCursor = (bypassCursor + 1) % 18;
        else if (currentScreen == SCREEN_WHEEL) wheelCursor = (wheelCursor + 1) % 7; // [3.1] 0=ціла частина, 1..6=дробова
        lastLcdUpdate = 0;
      }
    } else {
      if (holdTime >= 1000UL) {
        modeResetStartedInHold = true;
        suppressMainLcd = true;
        screenBannerUntil = 0;
        screenBannerActive = false;
        statusMsgUntil = 0;
        statusMsgActive = false;

        int secondsLeft = (holdTime >= 5000UL) ? 0 : (int)((5000UL - holdTime + 999UL) / 1000UL);
        if (secondsLeft != lastDisplayedSeconds) {
          if (lastDisplayedSeconds == -1 && lcdConnected) lcd.clear();
          lastDisplayedSeconds = secondsLeft;
          if (lcdConnected) {
            lcdBeginRow(1); lcdPutS("  CLEARING STATS"); lcdEndRow();
            lcdBeginRow(2); lcdPutS("  RESETTING IN: "); lcdPutUL((uint32_t)secondsLeft); lcdPutC('s'); lcdEndRow();
          }
        }
        if (holdTime >= 5000UL) {
          resetCounters();
          modeResetStartedInHold = true;
          modeCursorMovedInHold = true;
          comboMuteHandled = true;
          suppressMainLcd = false;
        }
      }
    }
  } else if (modeJustReleased) {
    uint32_t holdTime = currentTime - debMode.pressStartTime;

    if (modeResetStartedInHold) {
      if (lcdConnected) lcd.clear();
      lastLcdUpdate = 0;
    } else if (!comboMuteHandled && !modeCursorMovedInHold && holdTime < 800UL) {
      if (calState != CAL_NORMAL) {
        calState = CAL_NORMAL;
        calGearsActive = false;
        screenBannerUntil = 0;
        screenBannerActive = false;
        statusMsgUntil = 0;
        statusMsgActive = false;
        playTone(600, 120);
        showStatusBanner("  CALIBRATION", "  CANCELLED!", 1400);
        lastLcdUpdate = 0;
      } else {
        currentScreen = (ScreenMode)(((uint8_t)currentScreen + 1) % 8);
        tuningCursor = 0;
        gearCursor = 0;
        bypassCursor = 0;
        wheelCursor = 0;
        gapStepOneMs = false;
        statusMsgUntil = 0;
        statusMsgActive = false;
        screenBannerUntil = currentTime + 2000UL;
        screenBannerActive = true;
        if (lcdConnected) drawScreenBanner(currentScreen);
        lastLcdUpdate = 0;
      }
    }

    modeCursorMovedInHold = false;
    modeResetStartedInHold = false;
    modeHoldTonePlayed = false;
    lastDisplayedSeconds = -1;
  }

  if (currentTime - lastGearWindowMs >= 250UL) {
    updateGearWindow(currentTime);
  }

  uint32_t totalSeeds = 0;
  uint32_t totalDoublets = 0;
  uint32_t totalTriplets = 0;
  uint32_t snapshotSeeds[NUM_ROWS];
  uint32_t snapshotDbl[NUM_ROWS];
  uint32_t snapshotTrp[NUM_ROWS];

  noInterrupts();
  for (uint8_t i = 0; i < NUM_ROWS; i++) {
    snapshotSeeds[i] = seedCounts[i];
    snapshotDbl[i] = doubletCounts[i];
    snapshotTrp[i] = tripletCounts[i];
    totalSeeds += snapshotSeeds[i];
    totalDoublets += snapshotDbl[i];
    totalTriplets += snapshotTrp[i];
  }
  interrupts();

  static bool rowOverspend[NUM_ROWS] = {false};
  bool rowClogged[NUM_ROWS] = {false};
  bool anyRowClogged = false;

  if (calState != CAL_NORMAL) {
    if (!suppressMainLcd && lcdConnected && (currentTime - lastLcdUpdate >= 250UL)) {
      lastLcdUpdate = currentTime;
      drawCalibrationScreen();
    }
    if (currentTime - lastUartSend >= 250UL) {
      lastUartSend = currentTime;
      if (isStreamReadyForTelemetry(Serial, true)) {
        sendTelemetryLine(Serial, currentTime, totalSeeds, totalDoublets, totalTriplets,
                          snapshotSeeds, snapshotDbl, snapshotTrp, rowClogged, rowOverspend, false);
      }
      if (isStreamReadyForTelemetry(Serial1, false)) {
        sendTelemetryLine(Serial1, currentTime, totalSeeds, totalDoublets, totalTriplets,
                          snapshotSeeds, snapshotDbl, snapshotTrp, rowClogged, rowOverspend, false);
      }
    }
    return;
  }

  uint32_t speedWindowMs = (motionStartTime == 0 || (currentTime - motionStartTime < 2500UL)) ? 1000UL : 1500UL;
  if (currentTime - lastCalcTime >= speedWindowMs) {
    float timeElapsedSec = (float)(currentTime - lastCalcTime) / 1000.0f;

    noInterrupts();
    uint32_t snapLeft = pulsesLeft;
    uint32_t snapRight = pulsesRight;
    uint32_t snapLastPulseTime = lastSpeedPulseTime;
    uint32_t snapUsL = lastSpeedUsLeft;
    uint32_t snapUsR = lastSpeedUsRight;
    uint32_t snapIntL = intervalUsLeft;
    uint32_t snapIntR = intervalUsRight;
    interrupts();

    uint32_t deltaL = speedLeftEnabled ? (snapLeft - prevPulsesLeft) : 0;
    uint32_t deltaR = speedRightEnabled ? (snapRight - prevPulsesRight) : 0;
    prevPulsesLeft = snapLeft;
    prevPulsesRight = snapRight;

    uint32_t activePulsesDelta = 0;
    if (speedLeftEnabled && speedRightEnabled) {
      if ((deltaL >= 2 && deltaR <= 1 && (deltaL >= deltaR * 3)) ||
          (wheelFaultCode == 2 && deltaL >= 1 && deltaR == 0)) {
        activePulsesDelta = deltaL;
        wheelFaultCode = 2;
      } else if ((deltaR >= 2 && deltaL <= 1 && (deltaR >= deltaL * 3)) ||
                 (wheelFaultCode == 1 && deltaR >= 1 && deltaL == 0)) {
        activePulsesDelta = deltaR;
        wheelFaultCode = 1;
      } else {
        activePulsesDelta = deltaL;
        if (deltaL > 3 && deltaR > 3) {
          uint32_t difference = (deltaL > deltaR) ? (deltaL - deltaR) : (deltaR - deltaL);
          uint32_t avgDelta = (deltaL + deltaR) / 2;
          wheelFaultCode = (((difference * 100UL) / avgDelta) > 10UL) ? 3 : 0;
        } else {
          wheelFaultCode = 0;
        }
      }
    } else if (speedLeftEnabled) {
      activePulsesDelta = deltaL;
      wheelFaultCode = 0;
    } else if (speedRightEnabled) {
      activePulsesDelta = deltaR;
      wheelFaultCode = 0;
    } else {
      activePulsesDelta = 0;
      wheelFaultCode = 0;
    }

    float distPerPulse = (float)distPerPulseUm * 0.000001f;
    float distanceTraveled = (float)activePulsesDelta * distPerPulse;
    if (distanceTraveled > 0.0f) {
      totalDistanceMeters += distanceTraveled;
      totalAreaHectares += (distanceTraveled * workingWidth) / 10000.0f;
      needSave = true;
      stopStartTime = 0;
    }

    bool anySpeedSensorEnabled = (speedLeftEnabled || speedRightEnabled);

    if (!anySpeedSensorEnabled || ((long)(currentTime - snapLastPulseTime) > 2200L)) {
      currentSpeedKMH = 0.0f;
      filteredSpeedKMH = 0.0f;
      motionStartTime = 0;
      wasMovingForSeedCheck = false;
      wheelFaultCode = 0;
      dblAlarmActive = false;
      gearAlarmActive = false;
      for (uint8_t i = 0; i < NUM_ROWS; i++) {
        gearStatus[i] = 0;
        rowOverspend[i] = false;
      }

      if (needSave) {
        if (stopStartTime == 0) {
          stopStartTime = currentTime;
        } else if (currentTime - stopStartTime > 5000UL) {
          saveStatsToEEPROM(snapshotSeeds, snapshotDbl, snapshotTrp);
          needSave = false;
          stopStartTime = 0;
        }
      }
    } else {
      if (motionStartTime == 0 && activePulsesDelta > 0) {
        motionStartTime = currentTime;
      }

      uint32_t activeIntUs = 0;
      uint32_t activeLastUs = 0;
      if (speedLeftEnabled && speedRightEnabled) {
        if (wheelFaultCode == 0) {
          uint32_t nowUs =getHardwareUs();
          bool aliveL = (snapIntL > 0) && ((long)(nowUs - snapUsL) < 2200000L);
          bool aliveR = (snapIntR > 0) && ((long)(nowUs - snapUsR) < 2200000L);
          if (aliveL && !aliveR && deltaL > 0) {
            wheelFaultCode = 2;
          } else if (aliveR && !aliveL && deltaR > 0) {
            wheelFaultCode = 1;
          } else if (aliveL && aliveR) {
            uint32_t diffUs = (snapIntL > snapIntR) ? (snapIntL - snapIntR) : (snapIntR - snapIntL);
            uint32_t maxInt = (snapIntL > snapIntR) ? snapIntL : snapIntR;
            if (maxInt > 0 && (((diffUs * 100UL) / maxInt) > 15UL)) {
              wheelFaultCode = 3;
            }
          }
        }
        activeIntUs = (wheelFaultCode == 1) ? snapIntR : snapIntL;
        activeLastUs = (wheelFaultCode == 1) ? snapUsR : snapUsL;
      } else if (speedLeftEnabled) {
        activeIntUs = snapIntL;
        activeLastUs = snapUsL;
      } else if (speedRightEnabled) {
        activeIntUs = snapIntR;
        activeLastUs = snapUsR;
      }

      float rawSpeedKMH = (distanceTraveled / timeElapsedSec) * 3.6f;

      if (activeIntUs >= 4000UL && activeIntUs < 2000000UL && ((long)(getHardwareUs() - activeLastUs) < 2000000L)) {
        float instSpeedKMH = (distPerPulse * 3600000.0f) / (float)activeIntUs;
        if (activePulsesDelta <= 2) {
          rawSpeedKMH = (rawSpeedKMH > 0.1f) ? (instSpeedKMH * 0.8f + rawSpeedKMH * 0.2f) : instSpeedKMH;
        } else {
          rawSpeedKMH = (rawSpeedKMH * 0.4f) + (instSpeedKMH * 0.6f);
        }
      }

      if (filteredSpeedKMH < 0.1f || rawSpeedKMH < 0.1f) {
        filteredSpeedKMH = rawSpeedKMH;
      } else {
        float stepDiff = (rawSpeedKMH > filteredSpeedKMH) ? (rawSpeedKMH - filteredSpeedKMH) : (filteredSpeedKMH - rawSpeedKMH);
        float alpha = (stepDiff > 1.2f) ? 0.85f : 0.35f;
        filteredSpeedKMH += alpha * (rawSpeedKMH - filteredSpeedKMH);
      }

      float dispDiff = (filteredSpeedKMH > currentSpeedKMH) ? (filteredSpeedKMH - currentSpeedKMH) : (currentSpeedKMH - filteredSpeedKMH);
      if (currentSpeedKMH < 0.1f || dispDiff >= 0.15f) {
        currentSpeedKMH = filteredSpeedKMH;
      }

      uint32_t activeSeedsDeltaSum = 0;
      uint32_t activeDblDeltaSum = 0;
      uint32_t activeTrpDeltaSum = 0;
      uint8_t activeSeedRowsCount = 0;

      for (uint8_t i = 0; i < NUM_ROWS; i++) {
        if (seedRowEnabled[i]) {
          uint32_t sDelta = (snapshotSeeds[i] >= prevSeedCounts[i]) ? (snapshotSeeds[i] - prevSeedCounts[i]) : 0;
          uint32_t dDelta = (snapshotDbl[i] >= prevDblCounts[i]) ? (snapshotDbl[i] - prevDblCounts[i]) : 0;
          uint32_t tDelta = (snapshotTrp[i] >= prevTrpCounts[i]) ? (snapshotTrp[i] - prevTrpCounts[i]) : 0;

          activeSeedsDeltaSum += sDelta;
          activeDblDeltaSum += dDelta;
          activeTrpDeltaSum += tDelta;
          activeSeedRowsCount++;

          prevSeedCounts[i] = snapshotSeeds[i];
          prevDblCounts[i] = snapshotDbl[i];
          prevTrpCounts[i] = snapshotTrp[i];

          if (distanceTraveled > 0.1f) {
            float seedsPerMeter = (float)sDelta / distanceTraveled;
            rowOverspend[i] = (seedsPerMeter > overspendLimit);
          } else {
            rowOverspend[i] = false;
          }
        } else {
          prevSeedCounts[i] = snapshotSeeds[i];
          prevDblCounts[i] = snapshotDbl[i];
          prevTrpCounts[i] = snapshotTrp[i];
          rowOverspend[i] = false;
        }
      }

      if (activeSeedRowsCount > 0 && activeSeedRowsCount < NUM_ROWS) {
        uint32_t avgSeedsDelta = (activeSeedsDeltaSum + (activeSeedRowsCount / 2)) / activeSeedRowsCount;
        uint32_t avgDblDelta = (activeDblDeltaSum + (activeSeedRowsCount / 2)) / activeSeedRowsCount;
        uint32_t avgTrpDelta = (activeTrpDeltaSum + (activeSeedRowsCount / 2)) / activeSeedRowsCount;

        bool anyFakeUpdated = false;
        for (uint8_t i = 0; i < NUM_ROWS; i++) {
          if (!seedRowEnabled[i] && fakeCountEnabled[i]) {
            noInterrupts();
            seedCounts[i] += avgSeedsDelta;
            doubletCounts[i] += avgDblDelta;
            tripletCounts[i] += avgTrpDelta;
            snapshotSeeds[i] = seedCounts[i];
            snapshotDbl[i] = doubletCounts[i];
            snapshotTrp[i] = tripletCounts[i];
            interrupts();
            prevSeedCounts[i] = snapshotSeeds[i];
            prevDblCounts[i] = snapshotDbl[i];
            prevTrpCounts[i] = snapshotTrp[i];
            anyFakeUpdated = true;
          }
        }
        if (anyFakeUpdated) {
          totalSeeds = 0;
          totalDoublets = 0;
          totalTriplets = 0;
          for (uint8_t i = 0; i < NUM_ROWS; i++) {
            totalSeeds += snapshotSeeds[i];
            totalDoublets += snapshotDbl[i];
            totalTriplets += snapshotTrp[i];
          }
        }
      }

      if (totalAreaHectares > 0.005f) {
        seedsPerHectare = (float)totalSeeds / totalAreaHectares;
      }

      uint32_t realActiveSeeds = 0;
      uint32_t realActiveBad = 0;
      for (uint8_t i = 0; i < NUM_ROWS; i++) {
        if (seedRowEnabled[i]) {
          realActiveSeeds += snapshotSeeds[i];
          realActiveBad += (snapshotDbl[i] + snapshotTrp[i]);
        }
      }
      if (maxDoubletPercent > 0 && realActiveSeeds > 50 && currentSpeedKMH > 1.5f) {
        float dblPct = ((float)realActiveBad / (float)realActiveSeeds) * 100.0f;
        dblAlarmActive = (dblPct > (float)maxDoubletPercent);
      } else {
        dblAlarmActive = false;
      }

      gearAlarmActive = false;
      if (linkMode == 1 && currentSpeedKMH > 1.5f) {
        const float GEAR_WINDOW_SEC = 0.25f;
        float speedMetersPerSec = currentSpeedKMH / 3.6f;
        float expectedRate = speedMetersPerSec * teethPerMeter * GEAR_WINDOW_SEC;

        for (uint8_t i = 0; i < NUM_ROWS; i++) {
          if (!gearRowEnabled[i]) {
            gearStatus[i] = 0;
            continue;
          }
          if (gearRateWindow[i] == 0) {
            gearStatus[i] = 1;
            gearAlarmActive = true;
          } else if (teethPerMeter > 0.5f && expectedRate > 2.0f) {
            float minAllowed = expectedRate * (1.0f - (gearSlipLimit / 100.0f));
            if ((float)gearRateWindow[i] < minAllowed) {
              gearStatus[i] = 2;
              gearAlarmActive = true;
            } else {
              gearStatus[i] = 0;
            }
          } else {
            gearStatus[i] = 0;
          }
        }
      } else {
        for (uint8_t i = 0; i < NUM_ROWS; i++) gearStatus[i] = 0;
      }
    }
    lastCalcTime = currentTime;
  }

  // [FIX] Старт контролю насіння по lastMotionResumeMs (без очікування першої насінини)
  if (currentSpeedKMH > 1.0f) {
    if (!wasMovingForSeedCheck) {
      wasMovingForSeedCheck = true;
      lastMotionResumeMs = currentTime;
    }
    if ((currentTime - lastMotionResumeMs) >= SEED_TIMEOUT_MS) {
      for (uint8_t i = 0; i < NUM_ROWS; i++) {
        if (!seedRowEnabled[i]) continue;
        uint32_t lTime;
        noInterrupts();
        lTime = lastSeedTimes[i];
        interrupts();
        // Якщо імпульсів ще не було або останній був давно відносно старту руху
        if ((lTime < lastMotionResumeMs) || ((long)(currentTime - lTime) > (long)SEED_TIMEOUT_MS)) {
          rowClogged[i] = true;
          anyRowClogged = true;
        }
      }
    }
  } else {
    wasMovingForSeedCheck = false;
  }

  handleAlarms(currentTime, anyRowClogged);

  if (currentTime - lastUartSend >= 250UL) {
    lastUartSend = currentTime;
    if (isStreamReadyForTelemetry(Serial, true)) {
      sendTelemetryLine(Serial, currentTime, totalSeeds, totalDoublets, totalTriplets,
                        snapshotSeeds, snapshotDbl, snapshotTrp, rowClogged, rowOverspend, anyRowClogged);
    }
    if (isStreamReadyForTelemetry(Serial1, false)) {
      sendTelemetryLine(Serial1, currentTime, totalSeeds, totalDoublets, totalTriplets,
                        snapshotSeeds, snapshotDbl, snapshotTrp, rowClogged, rowOverspend, anyRowClogged);
    }
  }

  if (!suppressMainLcd && lcdConnected) {
    if (screenBannerActive) {
      if ((int32_t)(currentTime - screenBannerUntil) < 0) return;
      screenBannerActive = false;
      screenBannerUntil = 0;
      lcd.clear();
      lastLcdUpdate = 0;
    }

    if (statusMsgActive) {
      if ((int32_t)(currentTime - statusMsgUntil) < 0) return;
      statusMsgActive = false;
      statusMsgUntil = 0;
      lcd.clear();
      lastLcdUpdate = 0;
    }

    uint32_t lcdInterval = isSettingsScreen ? 450UL : 250UL;
    if (lastLcdUpdate == 0 || (currentTime - lastLcdUpdate >= lcdInterval)) {
      lastLcdUpdate = currentTime;
      bool showSavedBanner = (savedMsgActive && ((currentTime - savedMsgTimer) < 2000UL));
      if (savedMsgActive && ((currentTime - savedMsgTimer) >= 2000UL)) {
        savedMsgActive = false;
      }
      bool anyOverspend = (getFirstFaultRow(rowOverspend) > 0);
      bool hasAnyDiagAlert = (gearAlarmActive && currentSpeedKMH > 1.5f) ||
                             (anyRowClogged && currentSpeedKMH > 1.0f) ||
                             (wheelFaultCode > 0 && currentSpeedKMH > 1.5f) ||
                             (dblAlarmActive && currentSpeedKMH > 1.5f) ||
                             (anyOverspend && currentSpeedKMH > 1.0f);

      if (currentScreen == SCREEN_MAIN) {
        ensureCgramMode(false);
        lcdBeginRow(0);
        lcdPutS("Spd:"); lcdPutFixed1(currentSpeedKMH, 2); lcdPutS("km/h ");
        if (showSavedBanner) {
          lcdPutS("[SAVED]");
        } else {
          lcdPutC(isMuted ? (char)1 : (char)0);
          lcdPutS(" S:"); lcdPutCompact3(totalSeeds);
        }
        lcdEndRow();

        lcdBeginRow(1);
        if (hasAnyDiagAlert) {
          printDetailedAlarmBanner(anyRowClogged, rowClogged, rowOverspend);
        } else {
          lcdPutS("Db:"); lcdPutUL(totalDoublets);
          lcdPutS(" Tr:"); lcdPutUL(totalTriplets);
          lcdPutS(" N:"); lcdPutFixed1(targetSeedsPerMeter, 1);
        }
        lcdEndRow();

        lcdBeginRow(2);
        for (uint8_t i = 0; i < 4; i++) printRowStatus(i, currentTime, rowOverspend[i]);
        lcdEndRow();

        lcdBeginRow(3);
        for (uint8_t i = 4; i < 8; i++) printRowStatus(i, currentTime, rowOverspend[i]);
        lcdEndRow();

      } else if (currentScreen == SCREEN_STATS) {
        lcdBeginRow(0);
        if (showSavedBanner) {
          lcdPutS("Area:"); lcdPutFixed3(totalAreaHectares); lcdPutS("ha [SAVED]");
        } else {
          lcdPutS("Area: "); lcdPutFixed3(totalAreaHectares); lcdPutS(" ha");
        }
        lcdEndRow();

        lcdBeginRow(1);
        lcdPutS("Seeds/ha: "); lcdPutFixed1(seedsPerHectare / 1000.0f, 1); lcdPutC('k');
        lcdEndRow();

        lcdPrintRowPairs(0, snapshotSeeds, NULL);
        lcdPrintRowPairs(4, snapshotSeeds, NULL);

      } else if (currentScreen == SCREEN_DOUBLETS) {
        uint32_t badEvents = totalDoublets + totalTriplets;
        float dblPct = (totalSeeds > 0) ? (((float)badEvents / (float)totalSeeds) * 100.0f) : 0.0f;

        lcdBeginRow(0);
        lcdPutS("Dbl/Tr:"); lcdPutFixed1(dblPct, 1); lcdPutS("% Tr:"); lcdPutUL(totalTriplets);
        lcdEndRow();

        lcdBeginRow(1);
        lcdPutS("Total:"); lcdPutUL(totalDoublets + totalTriplets);
        while (lcdCol < 13) lcdPutC(' ');
        if (maxDoubletPercent == 0) {
          lcdPutS("Lim:OFF");
        } else {
          lcdPutS("Lim:"); lcdPutUL(maxDoubletPercent); lcdPutC('%');
        }
        lcdEndRow();

        lcdPrintRowPairs(0, snapshotDbl, snapshotTrp);
        lcdPrintRowPairs(4, snapshotDbl, snapshotTrp);

      } else if (currentScreen == SCREEN_SPEEDOMETER) {
        ensureCgramMode(true);
        bool blinkPhase = ((currentTime / 450UL) % 2UL) == 0;

        lcdBeginRow(0);
        if (showSavedBanner) {
          lcdPutS("===   [SAVED]    ===");
        } else if (hasAnyDiagAlert) {
          if (blinkPhase) {
            printDetailedAlarmBanner(anyRowClogged, rowClogged, rowOverspend);
          }
        } else {
          lcdPutS("===  SPEEDOMETER ===");
        }
        lcdEndRow();

        lcdBeginRow(1); lcdPutS("  ");
        lcdBeginRow(2); lcdPutS("  ");
        drawBigSpeedString(currentSpeedKMH);
        lcdSetColRow(13, 1); lcdEndRow();
        lcdSetColRow(13, 2); lcdPutS(" km/h  ");

        lcdPrintDistRow(totalDistanceMeters);

      } else if (currentScreen == SCREEN_TUNING) {
        lcdBeginRow(0);
        lcdPutC(tuningCursor == 0 ? '>' : ' ');
        lcdPutS("Crop: ");
        if (cropProfile == 0) lcdPutS("SUNFLOWER");
        else if (cropProfile == 1) lcdPutS("CORN (KUKUR)");
        else if (cropProfile == 2) lcdPutS("SOY / BEET");
        else lcdPutS("CUSTOM");
        lcdEndRow();

        lcdBeginRow(1);
        lcdPutC(tuningCursor == 1 ? '>' : ' ');
        lcdPutS("Gap<="); lcdPutFixed1((float)doubletThresholdTenthsMs / 10.0f, 1);
        lcdPutC(gapStepOneMs ? '!' : ' ');
        lcdPutC(tuningCursor == 2 ? '>' : ' ');
        lcdPutS("W:"); lcdPutFixed1(workingWidth, 1); lcdPutC('m');
        lcdEndRow();

        lcdBeginRow(2);
        lcdPutC(tuningCursor == 3 ? '>' : ' ');
        lcdPutS("N:"); lcdPutFixed1(targetSeedsPerMeter, 1); lcdPutS("/m ");
        lcdPutC(tuningCursor == 4 ? '>' : ' ');
        if (maxDoubletPercent == 0) {
          lcdPutS("Lim:OFF");
        } else {
          lcdPutS("Lim:"); lcdPutUL(maxDoubletPercent); lcdPutC('%');
        }
        lcdEndRow();

        lcdBeginRow(3);
        lcdPutS(" Stp:"); lcdPutS(gapStepOneMs ? "1.0 " : "0.1 ");
        lcdPutS("SCREEN: 5");
        lcdEndRow();

      } else if (currentScreen == SCREEN_GEARS) {
        lcdBeginRow(0);
        lcdPutC(gearCursor == 0 ? '>' : ' ');
        if (linkMode == 0) {
          lcdPutS("Gears: OFF");
        } else {
          lcdPutS("Gears: DIRECT [ON]");
        }
        lcdEndRow();

        lcdBeginRow(1);
        lcdPutC(gearCursor == 1 ? '>' : ' ');
        lcdPutS("Slip:"); lcdPutUL(gearSlipLimit); lcdPutS("% G:");
        lcdPutFixed1(teethPerMeter, 1); lcdPutS("/m");
        lcdEndRow();

        for (uint8_t half = 0; half < 2; half++) {
          lcdBeginRow(2 + half);
          for (uint8_t i = half * 4; i < (half + 1) * 4; i++) {
            lcdPutC('1' + i); lcdPutC(':');
            if (!gearRowEnabled[i]) lcdPutS("OF ");
            else if (linkMode == 0) lcdPutS("-- ");
            else if (gearStatus[i] == 1) lcdPutS("ST ");
            else if (gearStatus[i] == 2) lcdPutS("SL ");
            else lcdPutS("OK ");
          }
          lcdEndRow();
        }

      } else if (currentScreen == SCREEN_BYPASS) {
        lcdBeginRow(0);
        lcdPutS("BYPASS   Spd:");
        lcdPutC(bypassCursor == 0 ? '>' : ' ');
        lcdPutC(speedLeftEnabled ? 'L' : '-');
        lcdPutC(' ');
        lcdPutC(bypassCursor == 1 ? '>' : ' ');
        lcdPutC(speedRightEnabled ? 'R' : '-');
        lcdEndRow();

        for (uint8_t half = 0; half < 2; half++) {
          lcdBeginRow(1 + half);
          for (uint8_t i = half * 4; i < (half + 1) * 4; i++) {
            uint8_t cIdx = 2 + i;
            lcdPutC(bypassCursor == cIdx ? '>' : ' ');
            lcdPutC('S'); lcdPutC('1' + i); lcdPutC(':');
            lcdPutC(seedRowEnabled[i] ? '1' : '0');
          }
          lcdEndRow();
        }

        lcdBeginRow(3);
        lcdPutS("G:");
        for (uint8_t i = 0; i < 8; i++) {
          uint8_t cIdx = 10 + i;
          lcdPutC(bypassCursor == cIdx ? '>' : ' ');
          lcdPutC(gearRowEnabled[i] ? '1' : '0');
        }
        lcdEndRow();

      } else if (currentScreen == SCREEN_WHEEL) {
        lcdBeginRow(0);
        lcdPutS("=== WHEEL CONST ===");
        lcdEndRow();

        lcdBeginRow(1);
        lcdPutS("Pulse: ");
        lcdPutMicronsAsMeters(distPerPulseUm);
        lcdPutS(" m");
        lcdEndRow();

        // [3.1] Курсор 0 стоїть під цілою частиною, 1..6 — під знаками після коми
        lcdBeginRow(2);
        uint32_t wholePart = distPerPulseUm / 1000000UL;
        uint8_t wholeDigits = 1;
        uint32_t tmpW = wholePart;
        while (tmpW >= 10UL) {
          tmpW /= 10UL;
          wholeDigits++;
        }
        uint8_t cursorCol;
        if (wheelCursor == 0) {
          cursorCol = 7 + (wholeDigits - 1);
        } else {
          cursorCol = 7 + wholeDigits + 1 + (wheelCursor - 1);
        }
        for (uint8_t i = 0; i < cursorCol; i++) lcdPutC(' ');
        lcdPutC('^');
        lcdEndRow();

        lcdBeginRow(3);
        float pulses10m = (distPerPulseUm > 0UL) ? (10000000.0f / (float)distPerPulseUm) : 0.0f;
        lcdPutS("10m=");
        lcdPutFixed1(pulses10m, 1);
        lcdPutS(" imp  CAL+");
        lcdEndRow();
      }
    }
  }
}

uint8_t getFirstFaultRow(const bool *flags) {
  for (uint8_t i = 0; i < NUM_ROWS; i++) {
    if (flags[i]) return i + 1;
  }
  return 0;
}

uint8_t getFirstGearFaultRow(uint8_t targetCode) {
  for (uint8_t i = 0; i < NUM_ROWS; i++) {
    if (gearRowEnabled[i] && gearStatus[i] == targetCode) return i + 1;
  }
  return 0;
}

void printDetailedAlarmBanner(bool anyRowClogged, const bool *rowClogged, const bool *rowOverspend) {
  uint8_t rGearStop = getFirstGearFaultRow(1);
  uint8_t rGearSlip = getFirstGearFaultRow(2);
  uint8_t rClog = getFirstFaultRow(rowClogged);
  uint8_t rOver = getFirstFaultRow(rowOverspend);

  if (gearAlarmActive && currentSpeedKMH > 1.5f && rGearStop > 0) {
    lcdPutS("!GEAR R"); lcdPutUL(rGearStop); lcdPutS(" STOP (0)!");
  } else if (gearAlarmActive && currentSpeedKMH > 1.5f && rGearSlip > 0) {
    lcdPutS("!GEAR R"); lcdPutUL(rGearSlip); lcdPutS(" SLIPPING!");
  } else if (anyRowClogged && currentSpeedKMH > 1.0f && rClog > 0) {
    lcdPutS("!ROW "); lcdPutUL(rClog); lcdPutS(" NO SEED!");
  } else if (wheelFaultCode == 1 && currentSpeedKMH > 1.5f) {
    lcdPutS("!SPD L FAIL->USE R!");
  } else if (wheelFaultCode == 2 && currentSpeedKMH > 1.5f) {
    lcdPutS("!SPD R SENSOR FAIL!");
  } else if (wheelFaultCode == 3 && currentSpeedKMH > 1.5f) {
    lcdPutS("!WHEEL L/R SLIP!");
  } else if (dblAlarmActive && currentSpeedKMH > 1.5f) {
    lcdPutS("!DOUBLETS >"); lcdPutUL(maxDoubletPercent); lcdPutS("% ERR!");
  } else if (rOver > 0 && currentSpeedKMH > 1.0f) {
    lcdPutS("!ROW "); lcdPutUL(rOver); lcdPutS(" OVERSEED!");
  }
}

void printRowStatus(uint8_t rowIdx, uint32_t cTime, bool isOverspend) {
  uint32_t localLastTime, localCount;
  noInterrupts();
  localLastTime = lastSeedTimes[rowIdx];
  localCount = seedCounts[rowIdx];
  interrupts();

  lcdPutC('R'); lcdPutC('1' + rowIdx); lcdPutC(':');

  // [FIX] Відображення X (NO SEED) при русі по lastMotionResumeMs навіть якщо localCount == 0
  bool isTimedOut = (currentSpeedKMH > 1.0f) &&
                    wasMovingForSeedCheck &&
                    ((cTime - lastMotionResumeMs) >= SEED_TIMEOUT_MS) &&
                    ((localLastTime < lastMotionResumeMs) || ((long)(cTime - localLastTime) > (long)SEED_TIMEOUT_MS));

  if (gearRowEnabled[rowIdx] && gearStatus[rowIdx] == 1 && currentSpeedKMH > 1.5f) { lcdPutS("G "); }
  else if (gearRowEnabled[rowIdx] && gearStatus[rowIdx] == 2 && currentSpeedKMH > 1.5f) { lcdPutS("L "); }
  else if (!seedRowEnabled[rowIdx]) { lcdPutS("- "); }
  else if (isTimedOut) { lcdPutS("X "); }
  else if (currentSpeedKMH < 0.5f && localCount > 0) { lcdPutS("S "); }
  else if (localCount == 0) { lcdPutS("_ "); }
  else if (isOverspend && currentSpeedKMH > 1.0f) { lcdPutS("P "); }
  else { lcdPutS("O "); }
}

void lcdSetColRow(uint8_t col, uint8_t row) {
  if (!lcdConnected) return;
  lcd.setCursor(col, row);
  lcdCol = col;
}

void lcdBeginRow(uint8_t row) {
  lcdSetColRow(0, row);
}

void lcdEndRow() {
  if (!lcdConnected) return;
  while (lcdCol < 20) {
    lcd.write(' ');
    lcdCol++;
  }
}

void lcdPutC(char c) {
  if (!lcdConnected) return;
  if (lcdCol < 20) {
    lcd.write((uint8_t)c);
    lcdCol++;
  }
}

void lcdPutS(const char *s) {
  if (!lcdConnected) return;
  while (*s && lcdCol < 20) {
    lcd.write((uint8_t)(*s++));
    lcdCol++;
  }
}

void lcdPutUL(uint32_t val) {
  char buf[12];
  uint8_t i = 0;
  if (val == 0) {
    lcdPutC('0');
    return;
  }
  while (val > 0 && i < 11) {
    buf[i++] = '0' + (uint8_t)(val % 10UL);
    val /= 10UL;
  }
  while (i > 0) {
    lcdPutC(buf[--i]);
  }
}

void lcdPutFixed1(float val, uint8_t minIntWidth) {
  if (val < 0.0f) val = 0.0f;
  uint32_t tenths = (uint32_t)(val * 10.0f + 0.5f);
  uint32_t whole = tenths / 10UL;
  uint8_t frac = (uint8_t)(tenths % 10UL);
  if (minIntWidth >= 2 && whole < 10UL) lcdPutC(' ');
  lcdPutUL(whole);
  lcdPutC('.');
  lcdPutC('0' + frac);
}

void lcdPutFixed3(float val) {
  if (val < 0.0f) val = 0.0f;
  uint32_t thousandths = (uint32_t)(val * 1000.0f + 0.5f);
  uint32_t whole = thousandths / 1000UL;
  uint32_t rem = thousandths % 1000UL;
  lcdPutUL(whole);
  lcdPutC('.');
  lcdPutC('0' + (uint8_t)(rem / 100UL));
  lcdPutC('0' + (uint8_t)((rem / 10UL) % 10UL));
  lcdPutC('0' + (uint8_t)(rem % 10UL));
}

void lcdPutMicronsAsMeters(uint32_t um) {
  uint32_t whole = um / 1000000UL;
  uint32_t frac = um % 1000000UL;
  lcdPutUL(whole);
  lcdPutC('.');
  char buf[6];
  for (int8_t i = 5; i >= 0; i--) {
    buf[i] = '0' + (uint8_t)(frac % 10UL);
    frac /= 10UL;
  }
  for (uint8_t i = 0; i < 6; i++) lcdPutC(buf[i]);
}

void lcdPutCompact3(uint32_t count) {
  if (count < 1000UL) {
    lcdPutUL(count);
    if (count < 10UL) { lcdPutC(' '); lcdPutC(' '); }
    else if (count < 100UL) { lcdPutC(' '); }
  } else if (count < 10000UL) {
    lcdPutC('0' + (uint8_t)(count / 1000UL));
    lcdPutC('k');
    lcdPutC('0' + (uint8_t)((count % 1000UL) / 100UL));
  } else if (count < 100000UL) {
    lcdPutUL(count / 1000UL);
    lcdPutC('k');
  } else if (count < 1000000UL) {
    lcdPutC('.');
    lcdPutC('0' + (uint8_t)(count / 100000UL));
    lcdPutC('M');
  } else if (count < 10000000UL) {
    lcdPutC('0' + (uint8_t)(count / 1000000UL));
    lcdPutC('M');
    lcdPutC('0' + (uint8_t)((count % 1000000UL) / 100000UL));
  } else {
    uint32_t m = count / 1000000UL;
    if (m > 99UL) m = 99UL;
    lcdPutUL(m);
    lcdPutC('M');
  }
}

void lcdPrintDistRow(float distMeters) {
  if (distMeters < 0.0f) distMeters = 0.0f;
  uint32_t tenths = (uint32_t)(distMeters * 10.0f + 0.5f);
  uint32_t wholeMeters = tenths / 10UL;
  uint8_t frac = (uint8_t)(tenths % 10UL);

  lcdBeginRow(3);
  lcdPutS(" Dist: ");
  if (wholeMeters < 1000UL) {
    lcdPutUL(wholeMeters);
  } else {
    uint32_t th = wholeMeters / 1000UL;
    uint32_t rem = wholeMeters % 1000UL;
    lcdPutUL(th);
    lcdPutC(' ');
    lcdPutC('0' + (uint8_t)(rem / 100UL));
    lcdPutC('0' + (uint8_t)((rem / 10UL) % 10UL));
    lcdPutC('0' + (uint8_t)(rem % 10UL));
  }
  lcdPutC('.');
  lcdPutC('0' + frac);
  lcdPutC('m');
  lcdEndRow();
}

void lcdPrintRowPairs(uint8_t startRow, const uint32_t *arrA, const uint32_t *arrB) {
  lcdBeginRow(2 + (startRow / 4));
  for (uint8_t i = startRow; i < startRow + 4; i++) {
    lcdPutC('1' + i);
    lcdPutC(':');
    lcdPutCompact3(arrA[i] + (arrB ? arrB[i] : 0UL));
  }
  lcdEndRow();
}

void showStatusBanner(const char *l1, const char *l2, uint32_t durationMs) {
  statusMsgUntil = millis() + durationMs;
  statusMsgActive = true;
  screenBannerUntil = 0;
  screenBannerActive = false;
  if (!lcdConnected) return;
  lcdBeginRow(0); lcdEndRow();
  lcdBeginRow(1); lcdPutS(l1); lcdEndRow();
  lcdBeginRow(2); lcdPutS(l2); lcdEndRow();
  lcdBeginRow(3); lcdEndRow();
}

void drawScreenBanner(ScreenMode scr) {
  if (!lcdConnected) return;
  lcdBeginRow(0); lcdEndRow();
  lcdBeginRow(1); lcdPutS("===   SCREEN "); lcdPutUL((uint32_t)scr + 1UL); lcdPutS("   ==="); lcdEndRow();

  lcdBeginRow(2);
  if (scr == SCREEN_MAIN)             lcdPutS("     MAIN WORK");
  else if (scr == SCREEN_STATS)       lcdPutS("    FIELD STATS");
  else if (scr == SCREEN_DOUBLETS)    lcdPutS("   DOUBLETS / TRP");
  else if (scr == SCREEN_SPEEDOMETER) lcdPutS("    SPEEDOMETER");
  else if (scr == SCREEN_TUNING)      lcdPutS("    CROP TUNING");
  else if (scr == SCREEN_GEARS)       lcdPutS("    GEAR CONTROL");
  else if (scr == SCREEN_BYPASS)      lcdPutS("   SENSOR BYPASS");
  else if (scr == SCREEN_WHEEL)       lcdPutS("    WHEEL CONST");
  else if (scr == SCREEN_DEBUG)       lcdPutS("    DEBUG UNIT");
  lcdEndRow();

  lcdBeginRow(3); lcdEndRow();
}

void drawMuteBanner(bool muted) {
  if (!lcdConnected) return;
  lcdBeginRow(0); lcdEndRow();
  lcdBeginRow(1); lcdPutS("===    SOUND     ==="); lcdEndRow();
  lcdBeginRow(2); lcdPutS(muted ? "    MUTED (OFF)" : "    ACTIVE (ON)"); lcdEndRow();
  lcdBeginRow(3); lcdEndRow();
}

static const uint8_t SEGM_CHARS[8][8] = {
  { 0B11111, 0B11111, 0B00000, 0B00000, 0B00000, 0B00000, 0B00000, 0B00000 },
  { 0B00000, 0B00000, 0B00000, 0B00000, 0B00000, 0B00000, 0B11111, 0B11111 },
  { 0B11111, 0B11111, 0B00000, 0B00000, 0B00000, 0B00000, 0B11111, 0B11111 },
  { 0B11111, 0B11111, 0B11111, 0B11111, 0B11111, 0B11111, 0B11110, 0B11100 },
  { 0B11100, 0B11110, 0B11111, 0B11111, 0B11111, 0B11111, 0B11111, 0B11111 },
  { 0B00111, 0B01111, 0B11111, 0B11111, 0B11111, 0B11111, 0B11111, 0B11111 },
  { 0B11111, 0B11111, 0B11111, 0B11111, 0B11111, 0B11111, 0B01111, 0B00111 },
  { 0B00000, 0B00000, 0B00000, 0B00000, 0B00000, 0B00111, 0B00111, 0B00111 }
};

static const uint8_t BIG_DIGITS[10][6] = {
  {5, 0, 4,    6, 1, 3},
  {0, 4, 0x20, 1, 0xFF, 1},
  {2, 2, 4,    6, 1, 1},
  {2, 2, 4,    1, 1, 3},
  {6, 1, 0xFF, 0x20, 0x20, 0xFF},
  {5, 2, 2,    1, 1, 3},
  {5, 2, 2,    6, 1, 3},
  {0, 0, 4,    0x20, 5, 0x20},
  {5, 2, 4,    6, 1, 3},
  {5, 2, 4,    1, 1, 3}
};

static const uint8_t SOUND_ICONS[2][8] = {
  { 0B00100, 0B01101, 0B11100, 0B11101, 0B11100, 0B01101, 0B00100, 0B00000 },
  { 0B00100, 0B01100, 0B11110, 0B11101, 0B11110, 0B01100, 0B00100, 0B00000 }
};

void ensureCgramMode(bool bigFontMode) {
  if (!lcdConnected) return;
  static int8_t currentCgramMode = -1;
  int8_t targetMode = bigFontMode ? 1 : 0;
  if (currentCgramMode == targetMode) return;
  currentCgramMode = targetMode;

  if (bigFontMode) {
    for (uint8_t i = 0; i < 8; i++) {
      lcd.createChar(i, SEGM_CHARS[i]);
    }
  } else {
    lcd.createChar(0, SOUND_ICONS[0]);
    lcd.createChar(1, SOUND_ICONS[1]);
  }
  // [2.3] Повертаємо адресу контролера дисплея з CGRAM назад у DDRAM
  lcd.command(0x80);
}

void write_3(uint8_t a, uint8_t b, uint8_t c) {
  if (!lcdConnected) return;
  lcd.write(a);
  lcd.write(b);
  lcd.write(c);
}

void drawBigGlyph(char ch, int *pos) {
  if (!lcdConnected) return;
  int p = *pos;
  if (ch == ' ') {
    lcd.setCursor((uint8_t)p, 1); write_3(0x20, 0x20, 0x20);
    lcd.setCursor((uint8_t)p, 2); write_3(0x20, 0x20, 0x20);
    *pos += 3;
    return;
  }
  if (ch == '.') {
    lcd.setCursor((uint8_t)p, 1); lcd.write(0x20);
    lcd.setCursor((uint8_t)p, 2); lcd.write(7);
    *pos += 1;
    return;
  }
  uint8_t d = (ch >= '0' && ch <= '9') ? (uint8_t)(ch - '0') : 0;
  lcd.setCursor((uint8_t)p, 1);
  write_3(BIG_DIGITS[d][0], BIG_DIGITS[d][1], BIG_DIGITS[d][2]);
  lcd.setCursor((uint8_t)p, 2);
  write_3(BIG_DIGITS[d][3], BIG_DIGITS[d][4], BIG_DIGITS[d][5]);
  *pos += 3;
}

void drawBigSpeedString(float spd) {
  if (!lcdConnected) return;
  if (spd < 0.0f) spd = 0.0f;
  if (spd > 99.9f) spd = 99.9f;
  uint16_t t = (uint16_t)(spd * 10.0f + 0.5f);
  uint16_t w = t / 10U;
  uint8_t f = (uint8_t)(t % 10U);

  char str[5];
  str[0] = (w >= 10U) ? (char)('0' + (w / 10U)) : ' ';
  str[1] = (char)('0' + (w % 10U));
  str[2] = '.';
  str[3] = (char)('0' + f);
  str[4] = '\0';

  int pos = 2;
  for (int i = 0; str[i] != '\0'; i++) {
    drawBigGlyph(str[i], &pos);
    if (str[i + 1] != '\0' && str[i] != '.' && str[i + 1] != '.') {
      lcd.setCursor((uint8_t)pos, 1); lcd.write(0x20);
      lcd.setCursor((uint8_t)pos, 2); lcd.write(0x20);
      pos += 1;
    }
  }
}

void handleSeedPulse(uint8_t row) {
  if (debugModeActive) {
    if (row != debugTargetRow) return;
    uint32_t nowUs = micros();
    uint32_t nowMs = millis();

    if (nowUs - dbgLastTrigUs < noiseFilterUs) return;
    dbgLastTrigUs = nowUs;

    uint32_t dtMs = nowMs - dbgLastSeedMs;
    uint32_t pauseTenthsMs;
    if (!dbgHasSeedStarted || dtMs > 500UL) {
      pauseTenthsMs = 0xFFFFFFFFUL;
    } else {
      pauseTenthsMs = (nowUs - dbgLastSeedUs) / 100UL;
    }

    dbgTotalSeeds++;
    dbgLastSeedUs = nowUs;
    dbgLastSeedMs = nowMs;
    dbgHasSeedStarted = true;

    if (pauseTenthsMs != 0xFFFFFFFFUL) {
      dbgLastPauseTenthsMs = (pauseTenthsMs > 9999UL) ? 9999 : (int32_t)pauseTenthsMs;
      // [3.5] Узгоджено поріг 9999UL для середньої паузи (dpa) та останньої паузи (dpl)
      if (pauseTenthsMs <= 9999UL) {
        uint32_t prevSum = dbgPauseSumTenthsMs;
        dbgPauseSumTenthsMs = prevSum + pauseTenthsMs;
        if (dbgPauseSumTenthsMs < prevSum) {
          dbgPauseSumOverflow++;
        }
        dbgPauseSamples++;
      }
    }

    // [2.1] Коректна класифікація пачок при довільному співвідношенні debugDblTenthsMs та debugTrpTenthsMs
    uint32_t activeBurstLimit = (debugDblTenthsMs >= debugTrpTenthsMs) ? debugDblTenthsMs : debugTrpTenthsMs;
    if (dbgBurstState == 1 && pauseTenthsMs <= activeBurstLimit) {
      // Перехід із одиночної в двійник
      if (dbgSingleCount > 0) dbgSingleCount--;
      dbgDoubletCount++;
      dbgBurstState = 2;
    } else if (dbgBurstState == 2 && pauseTenthsMs <= debugTrpTenthsMs) {
      // Перехід із двійника в трійник (0.1: двійник віднімається, трійник додається)
      if (dbgDoubletCount > 0) dbgDoubletCount--;
      dbgTripletCount++;
      dbgBurstState = 3;
    } else if (dbgBurstState >= 3 && pauseTenthsMs <= debugTrpTenthsMs) {
      // 4-та та наступні насінини в тій самій пачці не накручують трійники
      dbgBurstState = 3;
    } else {
      dbgSingleCount++;
      dbgBurstState = 1;
    }
    return;
  }

  if (!seedRowEnabled[row]) return;
  uint32_t nowUs = micros();
  uint32_t nowMs = millis();

  if (nowUs - lastTriggerTimes[row] < noiseFilterUs) return;
  lastTriggerTimes[row] = nowUs;

  uint32_t dtMs = nowMs - lastSeedTimes[row];
  uint32_t pauseTenthsMs;
  if (!hasSeedStarted[row] || dtMs > 500UL) {
    pauseTenthsMs = 0xFFFFFFFFUL;
  } else {
    pauseTenthsMs = (nowUs - lastSeedPulseUs[row]) / 100UL;
  }
  lastSeedPulseUs[row] = nowUs;

  // [0.1] Основна = +1 до seedCounts.
  // Якщо друга близько (<= doubletThresholdTenthsMs) -> doubletCounts++.
  // Якщо третя близько в тій самій пачці -> doubletCounts--, tripletCounts++.
  if (pauseTenthsMs <= doubletThresholdTenthsMs) {
    if (burstCount[row] == 0) {
      doubletCounts[row]++;
      burstCount[row] = 1;
    } else if (burstCount[row] == 1) {
      if (doubletCounts[row] > 0) doubletCounts[row]--;
      tripletCounts[row]++;
      burstCount[row] = 2;
    }
  } else {
    burstCount[row] = 0;
  }
  seedCounts[row]++;
  lastSeedTimes[row] = nowMs;
  hasSeedStarted[row] = true; // [2.4]
}

void seedIsr0() { handleSeedPulse(0); }
void seedIsr1() { handleSeedPulse(1); }
void seedIsr2() { handleSeedPulse(2); }
void seedIsr3() { handleSeedPulse(3); }
void seedIsr4() { handleSeedPulse(4); }
void seedIsr5() { handleSeedPulse(5); }
void seedIsr6() { handleSeedPulse(6); }
void seedIsr7() { handleSeedPulse(7); }

static inline uint32_t getHardwareUs() {
//  return DWT->CYCCNT / 72UL; // 72 МГц -> точні мікросекунди без багів SysTick
  return micros();
}

void handleSpeedPulseLeft() {
  uint32_t nowUs = getHardwareUs();
  if (debugModeActive) {
    if (lastSpeedUsLeft == 0 || (nowUs - lastSpeedUsLeft) >= 20000UL) {
      lastSpeedUsLeft = nowUs;
      dbgSpdPulsesL++;
    }
    return;
  }
  if (!speedLeftEnabled) return;
  uint32_t dt = nowUs - lastSpeedUsLeft;
  if (lastSpeedUsLeft == 0 || dt >= 20000UL) {
    if (lastSpeedUsLeft > 0 && dt < 2500000UL) intervalUsLeft = dt;
    else intervalUsLeft = 0;
    lastSpeedUsLeft = nowUs;
    pulsesLeft++;
    lastSpeedPulseTime = millis();
  }
}

void handleSpeedPulseRight() {
  uint32_t nowUs = getHardwareUs();
  if (debugModeActive) {
    if (lastSpeedUsRight == 0 || (nowUs - lastSpeedUsRight) >= 20000UL) {
      lastSpeedUsRight = nowUs;
      dbgSpdPulsesR++;
    }
    return;
  }
  if (!speedRightEnabled) return;
  uint32_t dt = nowUs - lastSpeedUsRight;
  if (lastSpeedUsRight == 0 || dt >= 20000UL) {
    if (lastSpeedUsRight > 0 && dt < 2500000UL) intervalUsRight = dt;
    else intervalUsRight = 0;
    lastSpeedUsRight = nowUs;
    pulsesRight++;
    lastSpeedPulseTime = millis();
  }
}

void setupInterrupts() {
  void (*seedHandlers[NUM_ROWS])() = {
    seedIsr0, seedIsr1, seedIsr2, seedIsr3,
    seedIsr4, seedIsr5, seedIsr6, seedIsr7
  };

  for (uint8_t i = 0; i < NUM_ROWS; i++) {
    attachInterrupt(digitalPinToInterrupt(SEED_PINS[i]), seedHandlers[i], FALLING);
  }
  attachInterrupt(digitalPinToInterrupt(SPEED_PIN_LEFT), handleSpeedPulseLeft, FALLING);
  attachInterrupt(digitalPinToInterrupt(SPEED_PIN_RIGHT), handleSpeedPulseRight, FALLING);
}

void onGearTimerTick() {
  uint8_t prevMask = gearLastStateMask;
  uint32_t portB = GPIOB->IDR;

  if (debugModeActive) {
    uint8_t r = debugTargetRow;
    if (r < NUM_ROWS) {
      if (gearDebounceTicks[r] > 0) gearDebounceTicks[r]--;
      uint8_t bitVal = (portB & GEAR_PIN_MASKS[r]) ? 1 : 0;
      uint8_t prevBit = (prevMask >> r) & 0x01;
      if (prevBit == 1 && bitVal == 0 && gearDebounceTicks[r] == 0) {
        dbgGearTeeth++;
        gearDebounceTicks[r] = 6;
      }
      if (bitVal) prevMask |= (1 << r);
      else prevMask &= ~(1 << r);
    }
    gearLastStateMask = prevMask;
    return;
  }

  for (uint8_t i = 0; i < NUM_ROWS; i++) {
    if (gearDebounceTicks[i] > 0) {
      gearDebounceTicks[i]--;
    }

    uint8_t bitVal = (portB & GEAR_PIN_MASKS[i]) ? 1 : 0;
    uint8_t prevBit = (prevMask >> i) & 0x01;

    if (prevBit == 1 && bitVal == 0) {
      if (gearRowEnabled[i] && gearDebounceTicks[i] == 0) {
        gearTotalTeeth[i]++;
        gearDebounceTicks[i] = 6;
      }
    }

    if (bitVal) prevMask |= (1 << i);
    else prevMask &= ~(1 << i);
  }
  gearLastStateMask = prevMask;
}

void setupGearTimer() {
  uint8_t initMask = 0;
  for (uint8_t i = 0; i < NUM_ROWS; i++) {
    if (digitalRead(GEAR_PINS[i]) == HIGH) initMask |= (1 << i);
    gearDebounceTicks[i] = 0;
  }
  gearLastStateMask = initMask;

  // Використовуємо TIM4 замість TIM3 (TIM3 зайнятий функцією tone() в STM32duino)
  gearPollTimer = new HardwareTimer(TIM4);
  gearPollTimer->pause();                             // 1. Зупиняємо таймер перед налаштуванням
  gearPollTimer->setOverflow(250, MICROSEC_FORMAT);   // 2. Задаємо період 250 мкс (4 кГц)
  gearPollTimer->attachInterrupt(onGearTimerTick);    // 3. Прив'язуємо обробник події Update
  gearPollTimer->refresh();                           // 4. Оновлюємо регістри преддільника (PSC/ARR)
  gearPollTimer->resume();                            // 5. Запускаємо таймер
}

void updateGearWindow(uint32_t now) {
  lastGearWindowMs = now;
  uint32_t snapGear[NUM_ROWS];
  noInterrupts();
  for (uint8_t i = 0; i < NUM_ROWS; i++) {
    snapGear[i] = gearTotalTeeth[i];
  }
  interrupts();

  for (uint8_t i = 0; i < NUM_ROWS; i++) {
    uint32_t diff = snapGear[i] - prevWindowGearTeeth[i];
    prevWindowGearTeeth[i] = snapGear[i];
    gearRateWindow[i] = (diff > 65535UL) ? 65535U : (uint16_t)diff;
  }
}

void queueToneForce(uint16_t freq, uint16_t dur, uint16_t pauseAfter) {
  uint8_t nextTail = (toneQTail + 1) & 0x03;
  if (nextTail == toneQHead) return;
  toneQueue[toneQTail].freq = freq;
  toneQueue[toneQTail].durMs = dur;
  toneQueue[toneQTail].pauseMs = pauseAfter;
  toneQTail = nextTail;
}

void playToneForce(uint16_t freq, uint16_t dur) {
  if (freq == 0 || dur == 0) return;
  // [1.3] tone() викликається лише з основного циклу loop(), не з ISR
  tone(BUZZER_PIN, freq, dur);
}

void playTone(uint16_t freq, uint16_t dur) {
  if (!isMuted) playToneForce(freq, dur);
}

void updateToneQueue(uint32_t now) {
  if (toneStepActive) {
    if ((long)(now - toneStepUntil) >= 0) toneStepActive = false;
    return;
  }
  if (toneQHead != toneQTail) {
    ToneStep st = toneQueue[toneQHead];
    toneQHead = (toneQHead + 1) & 0x03;
    playToneForce(st.freq, st.durMs);
    toneStepUntil = now + st.durMs + st.pauseMs;
    toneStepActive = true;
  }
}

void handleAlarms(uint32_t now, bool hasClog) {
  if (isMuted || debugModeActive) return;
  if (gearAlarmActive) {
    if (now - lastAlarmBeep >= 350UL) {
      lastAlarmBeep = now;
      static bool toggleTone = false;
      toggleTone = !toggleTone;
      playToneForce(toggleTone ? 2500 : 1800, 140);
    }
  } else if (hasClog) {
    if (now - lastAlarmBeep >= 300UL) {
      lastAlarmBeep = now;
      playToneForce(2800, 100);
    }
  } else if (wheelFaultCode > 0 && currentSpeedKMH > 1.5f) {
    if (now - lastAlarmBeep >= 850UL) {
      lastAlarmBeep = now;
      playToneForce(850, 220);
    }
  } else if (dblAlarmActive && currentSpeedKMH > 1.5f) {
    if (now - lastAlarmBeep >= 1000UL) {
      lastAlarmBeep = now;
      playToneForce(2200, 80);
    }
  }
}

void setSeedRowBypassState(uint8_t row, bool enabled) {
  if (row >= NUM_ROWS) return;
  uint32_t now = millis();
  uint32_t nowUs = micros();
  noInterrupts();
  seedRowEnabled[row] = enabled;
  burstCount[row] = 0;
  // [1.1] Оновлюємо prev* ТІЛЬКИ для змінюваного рядка row, щоб не втратити імпульси інших 7 рядків
  prevSeedCounts[row] = seedCounts[row];
  prevDblCounts[row] = doubletCounts[row];
  prevTrpCounts[row] = tripletCounts[row];
  lastSeedTimes[row] = now;
  lastSeedPulseUs[row] = nowUs;
  hasSeedStarted[row] = false;
  interrupts();
}

void setFakeCountState(uint8_t row, bool enabled) {
  if (row >= NUM_ROWS) return;
  noInterrupts();
  fakeCountEnabled[row] = enabled;
  // [1.1] Оновлюємо prev* ТІЛЬКИ для змінюваного рядка row
  prevSeedCounts[row] = seedCounts[row];
  prevDblCounts[row] = doubletCounts[row];
  prevTrpCounts[row] = tripletCounts[row];
  interrupts();
}

void resetSpeedTracking() {
  noInterrupts();
  prevPulsesLeft = pulsesLeft;
  prevPulsesRight = pulsesRight;
  lastSpeedUsLeft = 0;
  lastSpeedUsRight = 0;
  intervalUsLeft = 0;
  intervalUsRight = 0;
  interrupts();
  filteredSpeedKMH = 0.0f;
  wheelFaultCode = 0;
}

void applyCropProfile(uint8_t prof) {
  cropProfile = prof;
  if (prof == 0) { doubletThresholdTenthsMs = 800; noiseFilterUs = 800; }
  else if (prof == 1) { doubletThresholdTenthsMs = 1000; noiseFilterUs = 800; }
  else if (prof == 2) { doubletThresholdTenthsMs = 600; noiseFilterUs = 800; }
}

void syncCustomNoiseFilter() {
  noiseFilterUs = 800;
}

void handleTuningAdjust() {
  if (tuningCursor == 0) {
    uint8_t nextProf = (cropProfile + 1) % 3;
    applyCropProfile(nextProf);
  } else if (tuningCursor == 1) {
    cropProfile = 3;
    uint32_t stepTenths = gapStepOneMs ? 10UL : 1UL;
    doubletThresholdTenthsMs += stepTenths;
    if (doubletThresholdTenthsMs > 2000UL) doubletThresholdTenthsMs = 1UL;
    syncCustomNoiseFilter();
  } else if (tuningCursor == 2) {
    // [3.2] Округлення до десятих для усунення накопичення похибки float
    workingWidth = roundf((workingWidth + 0.1f) * 10.0f) / 10.0f;
    if (workingWidth > 20.0f) workingWidth = 0.5f;
  } else if (tuningCursor == 3) {
    targetSeedsPerMeter += 0.1f;
    if (targetSeedsPerMeter > 25.05f) targetSeedsPerMeter = 0.5f;
    overspendLimit = targetSeedsPerMeter * 1.4f;
  } else if (tuningCursor == 4) {
    maxDoubletPercent += 1;
    if (maxDoubletPercent > 50) maxDoubletPercent = 0;
  }
  // saveSettingsToEEPROM();
  cfgDirty = true;
  cfgDirtyAtMs = millis();
}

void handleGearAdjust() {
  if (gearCursor == 0) {
    linkMode = (linkMode + 1) % 2;
  } else if (gearCursor == 1) {
    gearSlipLimit += 5;
    if (gearSlipLimit > 60) gearSlipLimit = 0;
  }
  // saveSettingsToEEPROM();
  cfgDirty = true;
  cfgDirtyAtMs = millis();
}

void handleBypassAdjust() {
  if (bypassCursor == 0) {
    speedLeftEnabled = !speedLeftEnabled;
    resetSpeedTracking();
  } else if (bypassCursor == 1) {
    speedRightEnabled = !speedRightEnabled;
    resetSpeedTracking();
  } else if (bypassCursor >= 2 && bypassCursor <= 9) {
    uint8_t row = bypassCursor - 2;
    setSeedRowBypassState(row, !seedRowEnabled[row]);
  } else if (bypassCursor >= 10 && bypassCursor <= 17) {
    uint8_t row = bypassCursor - 10;
    gearRowEnabled[row] = !gearRowEnabled[row];
  }
  // saveSettingsToEEPROM();
  cfgDirty = true;
  cfgDirtyAtMs = millis();
}

void handleWheelAdjust() {
  uint32_t whole = distPerPulseUm / 1000000UL;
  uint32_t frac = distPerPulseUm % 1000000UL;

  // [3.1] wheelCursor == 0 редагує цілу частину (0..9 м), 1..6 — дробову частину
  if (wheelCursor == 0) {
    whole = (whole + 1UL) % 10UL;
  } else {
    uint8_t digits[6];
    for (int8_t i = 5; i >= 0; i--) {
      digits[i] = (uint8_t)(frac % 10UL);
      frac /= 10UL;
    }
    uint8_t fracIdx = wheelCursor - 1;
    digits[fracIdx] = (digits[fracIdx] + 1) % 10;

    uint32_t newFrac = 0;
    for (uint8_t i = 0; i < 6; i++) {
      newFrac = newFrac * 10UL + digits[i];
    }
    frac = newFrac;
  }

  if (whole == 0 && frac < 1000UL) frac = 1000UL;
  distPerPulseUm = whole * 1000000UL + frac;
  // saveSettingsToEEPROM();
  cfgDirty = true;
  cfgDirtyAtMs = millis();
}

float getCalibrationPulsesPassed() {
  uint32_t pL, pR;
  noInterrupts();
  pL = pulsesLeft;
  pR = pulsesRight;
  interrupts();

  uint32_t dL = speedLeftEnabled ? (pL - calStartLeft) : 0;
  uint32_t dR = speedRightEnabled ? (pR - calStartRight) : 0;

  if (speedLeftEnabled && speedRightEnabled) {
    if (dL >= 3 && dR == 0) return (float)dL;
    if (dR >= 3 && dL == 0) return (float)dR;
    return (float)dL;
  }
  if (speedLeftEnabled) return (float)dL;
  if (speedRightEnabled) return (float)dR;
  return 0.0f;
}

void handleButtonCal() {
  if (calState == CAL_NORMAL) {
    if (!speedLeftEnabled && !speedRightEnabled) {
      playTone(400, 350);
      showStatusBanner(" NO SPEED SENSORS!", " Enable L or R first", 1600);
      return;
    }
    calState = CAL_WAITING_START;
    calGearsActive = false;
    if (lcdConnected) lcd.clear();
  } else if (calState == CAL_WAITING_START) {
    noInterrupts();
    calStartLeft = pulsesLeft;
    calStartRight = pulsesRight;
    for (uint8_t i = 0; i < NUM_ROWS; i++) {
      calStartSeeds[i] = seedCounts[i];
      calStartTeeth[i] = gearTotalTeeth[i];
    }
    interrupts();

    calGearsActive = (linkMode == 1);
    calState = CAL_CALIBRATING;
    if (lcdConnected) lcd.clear();
  } else if (calState == CAL_CALIBRATING) {
    float pulsesPassed = getCalibrationPulsesPassed();
    uint32_t snapCalTeeth[NUM_ROWS];
    noInterrupts();
    uint32_t totalCalSeeds = 0;
    uint8_t activeCalRows = 0;
    for (uint8_t i = 0; i < NUM_ROWS; i++) {
      if (seedRowEnabled[i]) {
        totalCalSeeds += (seedCounts[i] - calStartSeeds[i]);
        activeCalRows++;
      }
      snapCalTeeth[i] = gearTotalTeeth[i];
    }
    interrupts();

    if (pulsesPassed > 0.5f) {
      distPerPulseUm = (uint32_t)((CALIBRATION_DISTANCE * 1000000.0f / pulsesPassed) + 0.5f);
      if (distPerPulseUm < 500UL) distPerPulseUm = 500UL;

      // [FIX] Не перезаписувати норму висіву при 0 насінин, а попереджати користувача
      bool noSeedsWarn = (activeCalRows > 0 && totalCalSeeds == 0);
      if (activeCalRows > 0 && totalCalSeeds > 0) {
        targetSeedsPerMeter = (float)totalCalSeeds / (float)activeCalRows / CALIBRATION_DISTANCE;
        if (targetSeedsPerMeter < 0.1f) targetSeedsPerMeter = 1.0f;
        overspendLimit = targetSeedsPerMeter * 1.4f;
      }

      if (linkMode == 1 && calGearsActive) {
        uint32_t totalCalTeeth = 0;
        uint8_t activeGears = 0;
        for (uint8_t i = 0; i < NUM_ROWS; i++) {
          if (!gearRowEnabled[i]) continue;
          uint32_t diff = snapCalTeeth[i] - calStartTeeth[i];
          if (diff > 0) {
            totalCalTeeth += diff;
            activeGears++;
          }
        }
        if (activeGears > 0) {
          teethPerMeter = (float)totalCalTeeth / (float)activeGears / CALIBRATION_DISTANCE;
        }
      }

      saveSettingsToEEPROM();
      if (noSeedsWarn) {
        lastCalResultCode = 2;
        queueToneForce(800, 180, 40);
        queueToneForce(500, 220, 0);
        showStatusBanner("  CAL OK (0 SEED!)", "  Norm not changed.", 2200);
      } else {
        lastCalResultCode = 0;
        queueToneForce(1500, 100, 20);
        queueToneForce(2200, 150, 0);
        showStatusBanner("  CALIBRATION OK!", "  Settings saved.", 1800);
      }
    } else {
      lastCalResultCode = 1;
      playTone(400, 350);
      showStatusBanner("  CALIBRATION ERR!", "  0 wheel pulses!", 1800);
    }

    // [3.4] Відкат лічильників поля до стану перед калібруванням, щоб
    // калібрувальні 10 метрів не спотворювали статистику поля (Seeds/ha)
    noInterrupts();
    for (uint8_t i = 0; i < NUM_ROWS; i++) {
      seedCounts[i] = calStartSeeds[i];
      prevSeedCounts[i] = calStartSeeds[i];
      gearTotalTeeth[i] = calStartTeeth[i];
      prevWindowGearTeeth[i] = calStartTeeth[i];
    }
    pulsesLeft = calStartLeft;
    pulsesRight = calStartRight;
    prevPulsesLeft = calStartLeft;
    prevPulsesRight = calStartRight;
    interrupts();

    calState = CAL_NORMAL;
  }
}

void drawCalibrationScreen() {
  if (!lcdConnected) return;
  if (calState == CAL_WAITING_START) {
    lcdBeginRow(0); lcdPutS("=== CALIBRATION ==="); lcdEndRow();
    lcdBeginRow(1); lcdPutS("Drive to start line"); lcdEndRow();
    lcdBeginRow(2); lcdPutS("CAL:Start MODE:Exit"); lcdEndRow();
    lcdBeginRow(3);
    lcdPutS(linkMode == 0 ? "Direct Gears: OFF" : "Direct Gears: READY");
    lcdEndRow();
  } else if (calState == CAL_CALIBRATING) {
    float pPassed = getCalibrationPulsesPassed();
    lcdBeginRow(0); lcdPutS("=== CALIBRATING ==="); lcdEndRow();
    lcdBeginRow(1); lcdPutS(" Drive exactly 10m"); lcdEndRow();
    lcdBeginRow(2);
    if (speedLeftEnabled && speedRightEnabled) {
      lcdPutS("Spd-Pulses: "); lcdPutUL((uint32_t)pPassed);
    } else {
      lcdPutC(speedLeftEnabled ? 'L' : 'R'); lcdPutS("-Pulses: "); lcdPutUL((uint32_t)pPassed);
    }
    lcdEndRow();
    lcdBeginRow(3); lcdPutS("CAL:Save  MODE:Exit"); lcdEndRow();
  }
}

void saveSettingsToEEPROM() {
  if (debugModeActive) return;

  persistedCfg.magic = CFG_MAGIC_V6;
  persistedCfg.distUm = distPerPulseUm;
  persistedCfg.norm = targetSeedsPerMeter;
  persistedCfg.width = workingWidth;
  persistedCfg.teethPerM = teethPerMeter;
  persistedCfg.profile = cropProfile;
  uint32_t scaledDbl = doubletThresholdTenthsMs;
  if (scaledDbl < 1UL) scaledDbl = 1UL;
  if (scaledDbl > 65535UL) scaledDbl = 65535UL;
  persistedCfg.dblMs = (uint16_t)scaledDbl;
  persistedCfg.maxDblPct = maxDoubletPercent;
  persistedCfg.link = linkMode;
  persistedCfg.slipPct = gearSlipLimit;

  uint8_t sMask = (speedLeftEnabled ? 0x01 : 0x00) | (speedRightEnabled ? 0x02 : 0x00);
  uint8_t rMask = 0;
  uint8_t gMask = 0;
  uint8_t fMask = 0;
  for (uint8_t i = 0; i < NUM_ROWS; i++) {
    if (seedRowEnabled[i]) rMask |= (1 << i);
    if (gearRowEnabled[i]) gMask |= (1 << i);
    if (fakeCountEnabled[i]) fMask |= (1 << i);
  }
  persistedCfg.speedMask = sMask;
  persistedCfg.seedMask = rMask;
  persistedCfg.gearMask = gMask;
  persistedCfg.fakeMask = fMask;

  cfgDirty = false;
  cfgDirtyAtMs = 0;

  flushEEPROMData(EEPROM_CFG_ADDR, (const uint8_t *)&persistedCfg, sizeof(SettingsData));

  savedMsgTimer = millis();
  savedMsgActive = true;
}

void saveStatsToEEPROM(const uint32_t *currentSeeds, const uint32_t *currentDbl, const uint32_t *currentTrp) {
  if (debugModeActive) return;

  persistedField.magic = FLD_MAGIC_V6;
  persistedField.distMeters = totalDistanceMeters;
  persistedField.area = totalAreaHectares;
  for (uint8_t i = 0; i < NUM_ROWS; i++) {
    persistedField.seeds[i] = currentSeeds[i];
    persistedField.doublets[i] = currentDbl[i];
    persistedField.triplets[i] = currentTrp[i];
  }
  flushEEPROMData(EEPROM_FLD_ADDR, (const uint8_t *)&persistedField, sizeof(FieldData));

  savedMsgTimer = millis();
  savedMsgActive = true;
  if (!isMuted) {
    queueToneForce(1046, 70, 15);
    queueToneForce(1318, 70, 15);
    queueToneForce(1568, 130, 0);
  }
}

void resetCounters() {
  if (debugModeActive) {
    resetDebugTestCounters();
    return;
  }
  noInterrupts();
  pulsesLeft = 0;
  pulsesRight = 0;
  prevPulsesLeft = 0;
  prevPulsesRight = 0;
  lastSpeedUsLeft = 0;
  lastSpeedUsRight = 0;
  intervalUsLeft = 0;
  intervalUsRight = 0;
  for (uint8_t i = 0; i < NUM_ROWS; i++) {
    seedCounts[i] = 0;
    doubletCounts[i] = 0;
    tripletCounts[i] = 0;
    prevSeedCounts[i] = 0;
    prevDblCounts[i] = 0;
    prevTrpCounts[i] = 0;
    burstCount[i] = 0;
    lastSeedTimes[i] = 0;
    lastSeedPulseUs[i] = 0;
    hasSeedStarted[i] = false; // [2.4]
    gearTotalTeeth[i] = 0;
    prevWindowGearTeeth[i] = 0;
    gearRateWindow[i] = 0;
  }
  interrupts();

  motionStartTime = 0;
  totalDistanceMeters = 0.0f;
  totalAreaHectares = 0.0f;
  seedsPerHectare = 0.0f;
  wheelFaultCode = 0;

  uint32_t zeroArr[NUM_ROWS] = {0};
  saveStatsToEEPROM(zeroArr, zeroArr, zeroArr);
  saveSettingsToEEPROM();

  if (!isMuted) {
    queueToneForce(1800, 100, 30);
    queueToneForce(1800, 150, 0);
  }
  showStatusBanner("  RESET COUNTERS!", "  New field ready.", 2000);
  lastLcdUpdate = 0;
}

int parseSimpleInt(const char *s) {
  int res = 0;
  while (*s == ' ') s++;
  while (*s >= '0' && *s <= '9') {
    res = res * 10 + (*s++ - '0');
  }
  return res;
}

float parseSimpleFloat(const char *s) {
  uint32_t whole = 0;
  uint32_t frac = 0;
  uint32_t div = 1;
  bool afterDot = false;
  while (*s == ' ') s++;
  while (*s) {
    char c = *s++;
    if (c == '.' || c == ',') {
      if (afterDot) break;
      afterDot = true;
    } else if (c >= '0' && c <= '9') {
      if (!afterDot) {
        whole = whole * 10UL + (uint32_t)(c - '0');
      } else if (div < 1000000UL) {
        frac = frac * 10UL + (uint32_t)(c - '0');
        div *= 10UL;
      }
    } else {
      break;
    }
  }
  return (float)whole + ((float)frac / (float)div);
}

static uint32_t parseTenthsMs(const char *s) {
  float ms = parseSimpleFloat(s);
  if (ms < 0.0f) ms = 0.0f;
  if (ms > 200.0f) ms = 200.0f;
  uint32_t tenths = (uint32_t)(ms * 10.0f + 0.5f);
  if (tenths < 1UL) tenths = 1UL;
  if (tenths > 2000UL) tenths = 2000UL;
  return tenths;
}

void processSerialStream(Stream &ch, char *buf, uint8_t &idx, size_t bufSize, uint32_t &lastByteMs) {
  uint32_t now = millis();
  if (idx > 0 && (now - lastByteMs) >= 300UL) {
    idx = 0; // Скинути старе "сміття"
  }
  while (ch.available() > 0) {
    char c = (char)ch.read();
    lastByteMs = now;
    if (c == '\r') continue;
    if (c == '\n') {
      buf[idx] = '\0';
      if (idx > 0) executeCommand(buf);
      idx = 0;
    } else if (idx < bufSize - 1) {
      buf[idx++] = c;
    } else {
      // Переповнення: не клеїмо до наступної команди
      idx = 0;
    }
  }
}

void pollChannels() {
  processSerialStream(Serial, usbRxBuf, usbRxIdx, sizeof(usbRxBuf), usbRxLastMs);
  processSerialStream(Serial1, uart1RxBuf, uart1RxIdx, sizeof(uart1RxBuf), uart1RxLastMs);
}

void executeCommand(char *cmd) {
  if (strncmp(cmd, "DBG_START:", 10) == 0) {
    int r = parseSimpleInt(cmd + 10);
    if (r >= 0 && r < NUM_ROWS) {
      enterDebugMode((uint8_t)r);
    }
    return;
  } else if (strcmp(cmd, "DBG_STOP") == 0) {
    exitDebugMode();
    return;
  }

  if (debugModeActive) {
    if (strcmp(cmd, "DBG_RST") == 0) {
      resetDebugTestCounters();
      if (dbgCalMode == 1 && dbgCalRunState == 2) {
        dbgCalStartSpd = getDebugSpdPulses();
      } else if (dbgCalMode == 1 && dbgCalRunState == 1) {
        dbgCalStartSpd = getDebugSpdPulses();
        noInterrupts();
        dbgCalStartTeeth = dbgGearTeeth;
        interrupts();
      }
      playTone(1500, 40);
      lastLcdUpdate = 0;
    } else if (strncmp(cmd, "DBG_DRIVE_START:", 16) == 0) {
      float m = parseSimpleFloat(cmd + 16);
      if (m < 0.5f) m = 0.5f;
      if (m > 200.0f) m = 200.0f;
      dbgCalMeters = m;
      dbgCalMode = 1;
      dbgCalRunState = 1;
      dbgDistPerSpdPulseM = 0.0f;
      dbgDistPerGearToothM = 0.0f;
      dbgCalStartSpd = getDebugSpdPulses();
      noInterrupts();
      dbgCalStartTeeth = dbgGearTeeth;
      interrupts();
      playTone(1600, 60);
      lastLcdUpdate = 0;
    } else if (strcmp(cmd, "DBG_DRIVE_STOP") == 0) {
      if (dbgCalMode == 1 && dbgCalRunState == 1) {
        uint32_t endSpd = getDebugSpdPulses();
        uint32_t dSpd = (endSpd >= dbgCalStartSpd) ? (endSpd - dbgCalStartSpd) : 0;
        uint32_t endTeeth;
        noInterrupts();
        endTeeth = dbgGearTeeth;
        interrupts();
        uint32_t dTeeth = (endTeeth >= dbgCalStartTeeth) ? (endTeeth - dbgCalStartTeeth) : 0;

        if (dSpd > 0) {
          dbgDistPerSpdPulseM = dbgCalMeters / (float)dSpd;
          if (dTeeth > 0) {
            dbgDistPerGearToothM = dbgCalMeters / (float)dTeeth;
          }
          dbgCalRunState = 2;
          resetDebugTestCounters();
          dbgCalStartSpd = getDebugSpdPulses();
          playTone(2000, 90);
        } else if (dTeeth > 0) {
          dbgDistPerGearToothM = dbgCalMeters / (float)dTeeth;
          dbgCalMode = 2;
          dbgCalRunState = 2;
          resetDebugTestCounters();
          playTone(2000, 90);
        } else {
          dbgCalMode = 0;
          dbgCalRunState = 0;
          playTone(500, 200);
        }
        lastLcdUpdate = 0;
      }
    } else if (strncmp(cmd, "DBG_BENCH:", 10) == 0) {
      char *comma = strchr(cmd + 10, ',');
      float tRev = parseSimpleFloat(cmd + 10);
      float mRev = comma ? parseSimpleFloat(comma + 1) : 1.0f;
      if (tRev >= 1.0f && tRev <= 500.0f && mRev >= 0.1f && mRev <= 50.0f) {
        dbgBenchTeethPerRev = tRev;
        dbgBenchMetersPerRev = mRev;
        dbgDistPerGearToothM = mRev / tRev;
        dbgDistPerSpdPulseM = 0.0f;
        dbgCalMode = 2;
        dbgCalRunState = 2;
        resetDebugTestCounters();
        playTone(1900, 80);
        lastLcdUpdate = 0;
      }
    } else if (strncmp(cmd, "DBG_DBL:", 8) == 0) {
      uint32_t tenths = parseTenthsMs(cmd + 8);
      noInterrupts();
      debugDblTenthsMs = tenths;
      interrupts();
      lastLcdUpdate = 0;
    } else if (strncmp(cmd, "DBG_TRP:", 8) == 0) {
      uint32_t tenths = parseTenthsMs(cmd + 8);
      noInterrupts();
      debugTrpTenthsMs = tenths;
      interrupts();
      lastLcdUpdate = 0;
    } else if (strncmp(cmd, "DBG_DLIM:", 9) == 0) {
      int dl = parseSimpleInt(cmd + 9);
      if (dl >= 0 && dl <= 80) debugDblLimPct = (uint8_t)dl;
    } else if (strncmp(cmd, "DBG_TLIM:", 9) == 0) {
      int tl = parseSimpleInt(cmd + 9);
      if (tl >= 0 && tl <= 80) debugTrpLimPct = (uint8_t)tl;
    }
    return;
  }

  bool cfgChanged = false;

  if (strcmp(cmd, "CAL") == 0) {
    screenBannerUntil = 0;
    screenBannerActive = false;
    statusMsgUntil = 0;
    statusMsgActive = false;
    playTone(1800, 40);
    handleButtonCal();
    lastLcdUpdate = 0;
  } else if (strcmp(cmd, "CAL_ABORT") == 0) {
    if (calState != CAL_NORMAL) {
      calState = CAL_NORMAL;
      calGearsActive = false;
      screenBannerUntil = 0;
      screenBannerActive = false;
      statusMsgUntil = 0;
      statusMsgActive = false;
      playTone(600, 120);
      showStatusBanner("  CALIBRATION", "  CANCELLED!", 1400);
      lastLcdUpdate = 0;
    }
  } else if (strcmp(cmd, "MUTE") == 0) {
    isMuted = !isMuted;
    playToneForce(isMuted ? 600 : 2000, 120);
    screenBannerUntil = millis() + 2500UL;
    screenBannerActive = true;
    statusMsgUntil = 0;
    statusMsgActive = false;
    if (lcdConnected) drawMuteBanner(isMuted);
    lastLcdUpdate = 0;
  } else if (strcmp(cmd, "SAVE") == 0) {
    uint32_t snapS[NUM_ROWS], snapD[NUM_ROWS], snapT[NUM_ROWS];
    noInterrupts();
    for (uint8_t i = 0; i < NUM_ROWS; i++) {
      snapS[i] = seedCounts[i];
      snapD[i] = doubletCounts[i];
      snapT[i] = tripletCounts[i];
    }
    interrupts();
    saveStatsToEEPROM(snapS, snapD, snapT);
    needSave = false;
    lastLcdUpdate = 0;
  } else if (strcmp(cmd, "RESET") == 0) {
    screenBannerUntil = 0;
    screenBannerActive = false;
    statusMsgUntil = 0;
    statusMsgActive = false;
    resetCounters();
  } else if (strncmp(cmd, "CROP:", 5) == 0) {
    uint8_t p = (uint8_t)parseSimpleInt(cmd + 5);
    if (p <= 3) {
      if (p == 3) {
        cropProfile = 3;
        syncCustomNoiseFilter();
      } else {
        applyCropProfile(p);
      }
      cfgChanged = true;
    }
  } else if (strncmp(cmd, "NORM:", 5) == 0) {
    float n = parseSimpleFloat(cmd + 5);
    if (n >= 0.5f && n <= 25.0f) {
      targetSeedsPerMeter = n;
      overspendLimit = targetSeedsPerMeter * 1.4f;
      cfgChanged = true;
    }
  } else if (strncmp(cmd, "WIDTH:", 6) == 0) {
    float w = parseSimpleFloat(cmd + 6);
    if (w >= 0.5f && w <= 20.0f) {
      workingWidth = w;
      cfgChanged = true;
    }
  } else if (strncmp(cmd, "DIST:", 5) == 0) {
    float f = parseSimpleFloat(cmd + 5);
    if (f >= 0.001f && f <= 5.0f) {
      distPerPulseUm = (uint32_t)(f * 1000000.0f + 0.5f);
      cfgChanged = true;
    }
  } else if (strncmp(cmd, "TEETH:", 6) == 0) {
    float q = parseSimpleFloat(cmd + 6);
    if (q >= 0.0f && q <= 200.0f) {
      teethPerMeter = q;
      cfgChanged = true;
    }
  } else if (strncmp(cmd, "DBL:", 4) == 0) {
    uint32_t tenths = parseTenthsMs(cmd + 4);
    cropProfile = 3;
    doubletThresholdTenthsMs = tenths;
    syncCustomNoiseFilter();
    cfgChanged = true;
  } else if (strncmp(cmd, "LIM:", 4) == 0) {
    int l = parseSimpleInt(cmd + 4);
    if (l >= 0 && l <= 50) {
      maxDoubletPercent = (uint8_t)l;
      cfgChanged = true;
    }
  } else if (strncmp(cmd, "SLIP:", 5) == 0) {
    int s = parseSimpleInt(cmd + 5);
    if (s >= 0 && s <= 60) {
      gearSlipLimit = (uint8_t)s;
      cfgChanged = true;
    }
  } else if (strncmp(cmd, "LINK:", 5) == 0) {
    uint8_t lk = (uint8_t)parseSimpleInt(cmd + 5);
    linkMode = (lk != 0) ? 1 : 0;
    cfgChanged = true;
  } else if (strncmp(cmd, "BYP_S:", 6) == 0) {
    uint8_t row = (uint8_t)parseSimpleInt(cmd + 6);
    if (row < NUM_ROWS) {
      setSeedRowBypassState(row, !seedRowEnabled[row]);
      cfgChanged = true;
    }
  } else if (strncmp(cmd, "FAKE_S:", 7) == 0) {
    uint8_t row = (uint8_t)parseSimpleInt(cmd + 7);
    if (row < NUM_ROWS) {
      setFakeCountState(row, !fakeCountEnabled[row]);
      cfgChanged = true;
    }
  } else if (strncmp(cmd, "BYP_G:", 6) == 0) {
    uint8_t row = (uint8_t)parseSimpleInt(cmd + 6);
    if (row < NUM_ROWS) {
      gearRowEnabled[row] = !gearRowEnabled[row];
      cfgChanged = true;
    }
  } else if (strcmp(cmd, "BYP_L") == 0) {
    speedLeftEnabled = !speedLeftEnabled;
    resetSpeedTracking();
    cfgChanged = true;
  } else if (strcmp(cmd, "BYP_R") == 0) {
    speedRightEnabled = !speedRightEnabled;
    resetSpeedTracking();
    cfgChanged = true;
  }

  if (cfgChanged) {
    // saveSettingsToEEPROM();
    cfgDirty = true;
    cfgDirtyAtMs = millis();
    playTone(1500, 40);
    lastLcdUpdate = 0;
  }
}

bool isStreamReadyForTelemetry(Stream &ch, bool isUsbPort) {
  if (isUsbPort) {
    if (!Serial) return false;
    return (Serial.availableForWrite() >= 64);
  }
  return (ch.availableForWrite() >= 32);
}

void sendTelemetryLine(Stream &ch, uint32_t now, uint32_t totalSeeds, uint32_t totalDbl, uint32_t totalTrp,
                       const uint32_t *snapSeeds, const uint32_t *snapDbl, const uint32_t *snapTrp,
                       const bool *rowClogged, const bool *rowOverspend, bool anyRowClogged) {
  if (debugModeActive) {
    uint32_t sCnt, dCnt, tCnt, allSeedsCnt, gCnt, dTenths, tTenths, pSamples;
    uint32_t sumLow, sumHigh;
    int32_t lastPTenths;
    uint8_t tRow;
    noInterrupts();
    sCnt = dbgSingleCount;
    dCnt = dbgDoubletCount;
    tCnt = dbgTripletCount;
    allSeedsCnt = dbgTotalSeeds;
    gCnt = dbgGearTeeth;
    dTenths = debugDblTenthsMs;
    tTenths = debugTrpTenthsMs;
    lastPTenths = dbgLastPauseTenthsMs;
    sumLow = dbgPauseSumTenthsMs;
    sumHigh = dbgPauseSumOverflow;
    pSamples = dbgPauseSamples;
    tRow = debugTargetRow;
    interrupts();

    uint64_t sumPTenths = ((uint64_t)sumHigh << 32) | (uint64_t)sumLow;

    uint32_t spCnt = getDebugSpdPulses();
    float measM = getDebugMeasuredMeters();
    float sPerM = (measM > 0.02f) ? ((float)sCnt / measM) : 0.0f;
    float dPerM = (measM > 0.02f) ? ((float)dCnt / measM) : 0.0f;
    float tPerM = (measM > 0.02f) ? ((float)tCnt / measM) : 0.0f;
//    uint32_t allSeedsCnt = sCnt + dCnt + tCnt;
//    uint32_t allSeedsCnt = sCnt + (dCnt * 2UL) + (tCnt * 3UL);
    float lastPauseMs = (lastPTenths >= 0) ? ((float)lastPTenths / 10.0f) : -1.0f;
    float avgPauseMs = (pSamples > 0) ? ((float)((double)sumPTenths / (double)pSamples) / 10.0f) : -1.0f;

    ch.print("{\"stm32\":1,\"dbg\":1,\"dr\":"); ch.print(tRow);
    ch.print(",\"dcm\":"); ch.print(dbgCalMode);
    ch.print(",\"dcs\":"); ch.print(dbgCalRunState);
    ch.print(",\"dm\":"); ch.print(measM, 2);
    ch.print(",\"ds\":"); ch.print(sCnt);
    ch.print(",\"dd\":"); ch.print(dCnt);
    ch.print(",\"dt\":"); ch.print(tCnt);
    ch.print(",\"dall\":"); ch.print(allSeedsCnt);
    ch.print(",\"dpl\":"); ch.print(lastPauseMs, 1);
    ch.print(",\"dpa\":"); ch.print(avgPauseMs, 1);
    ch.print(",\"dsm\":"); ch.print(sPerM, 2);
    ch.print(",\"ddm\":"); ch.print(dPerM, 2);
    ch.print(",\"dtm\":"); ch.print(tPerM, 2);
    ch.print(",\"dg\":"); ch.print(gCnt);
    ch.print(",\"dsp\":"); ch.print(spCnt);
    ch.print(",\"ddms\":"); ch.print((float)dTenths / 10.0f, 1);
    ch.print(",\"dtms\":"); ch.print((float)tTenths / 10.0f, 1);
    ch.print(",\"ddl\":"); ch.print(debugDblLimPct);
    ch.print(",\"dtl\":"); ch.print(debugTrpLimPct);
    ch.print(",\"v\":0}\r\n");
    return;
  }

  uint8_t almCode = 0;
  uint8_t faultRow = 0;
  uint8_t rGearStop = getFirstGearFaultRow(1);
  uint8_t rGearSlip = getFirstGearFaultRow(2);
  uint8_t rClog = getFirstFaultRow(rowClogged);
  uint8_t rOver = getFirstFaultRow(rowOverspend);

  if (gearAlarmActive && currentSpeedKMH > 1.5f && rGearStop > 0) { almCode = 1; faultRow = rGearStop; }
  else if (gearAlarmActive && currentSpeedKMH > 1.5f && rGearSlip > 0) { almCode = 5; faultRow = rGearSlip; }
  else if (anyRowClogged && currentSpeedKMH > 1.0f && rClog > 0) { almCode = 2; faultRow = rClog; }
  else if (wheelFaultCode == 1 && currentSpeedKMH > 1.5f) almCode = 6;
  else if (wheelFaultCode == 2 && currentSpeedKMH > 1.5f) almCode = 7;
  else if (wheelFaultCode == 3 && currentSpeedKMH > 1.5f) almCode = 3;
  else if (dblAlarmActive && currentSpeedKMH > 1.5f) almCode = 4;
  else if (rOver > 0 && currentSpeedKMH > 1.0f) { almCode = 8; faultRow = rOver; }

  uint8_t savedFlag = (savedMsgTimer > 0 && (now - savedMsgTimer < 2500UL)) ? 1 : 0;

  // [OPT v7.8] Упаковка всіх булевих прапорців в одне 16-бітне поле "fl":
  // біти 0..7  = fakeCountEnabled[0..7]
  // біт  8     = speedLeftEnabled
  // біт  9     = speedRightEnabled
  // біт  10    = isMuted
  // біт  11    = savedFlag
  // біт  12    = linkMode (дублікат "o" видалено)
  uint16_t flagsMask = 0;
  for (uint8_t i = 0; i < NUM_ROWS; i++) {
    if (fakeCountEnabled[i]) flagsMask |= (1U << i);
  }
  if (speedLeftEnabled)  flagsMask |= (1U << 8);
  if (speedRightEnabled) flagsMask |= (1U << 9);
  if (isMuted)           flagsMask |= (1U << 10);
  if (savedFlag)         flagsMask |= (1U << 11);
  if (linkMode == 1)     flagsMask |= (1U << 12);
  flagsMask |= (1U << 13); // stm32:1 у переглядачі!
  if (debugModeActive)   flagsMask |= (1U << 14);

  // [OPT v7.8] Упаковка статусів насіння "r" (0..5) та шестерень "g" (0..4)
  // по 3 біти на рядок у 24-бітні цілі числа
  uint32_t rPacked = 0;
  uint32_t gPacked = 0;
  for (uint8_t i = 0; i < NUM_ROWS; i++) {
    uint32_t lTime;
    noInterrupts();
    lTime = lastSeedTimes[i];
    interrupts();
    bool isTimedOut = (currentSpeedKMH > 1.0f) &&
                      wasMovingForSeedCheck &&
                      ((now - lastMotionResumeMs) >= SEED_TIMEOUT_MS) &&
                      ((lTime < lastMotionResumeMs) || ((long)(now - lTime) > (long)SEED_TIMEOUT_MS));
    uint8_t st = 1;
    if (!seedRowEnabled[i]) st = 5;
    else if (isTimedOut) st = 3;
    else if (snapSeeds[i] == 0) st = 0;
    else if (currentSpeedKMH < 0.5f) st = 2;
    else if (rowOverspend[i] && currentSpeedKMH > 1.0f) st = 4;
    rPacked |= ((uint32_t)(st & 0x07U) << (i * 3));

    uint8_t gst = 0;
    if (!gearRowEnabled[i]) gst = 4;
    else if (linkMode == 1) {
      if (gearStatus[i] == 1) gst = 2;
      else if (gearStatus[i] == 2) gst = 3;
      else gst = 1;
    }
    gPacked |= ((uint32_t)(gst & 0x07U) << (i * 3));
  }

  ch.print("{\"v\":"); ch.print(currentSpeedKMH, 1);
  ch.print(",\"d\":"); ch.print(totalDistanceMeters, 1);
  ch.print(",\"a\":"); ch.print(totalAreaHectares, 3);
  ch.print(",\"s\":"); ch.print(totalSeeds);
  ch.print(",\"h\":"); ch.print(seedsPerHectare / 1000.0f, 1);
  ch.print(",\"b\":"); ch.print(totalDbl);
  ch.print(",\"t\":"); ch.print(totalTrp);
  ch.print(",\"n\":"); ch.print(targetSeedsPerMeter, 1);
  ch.print(",\"w\":"); ch.print(workingWidth, 1);
  ch.print(",\"c\":"); ch.print(cropProfile);
  ch.print(",\"m\":"); ch.print((float)doubletThresholdTenthsMs / 10.0f, 1);
  ch.print(",\"l\":"); ch.print(maxDoubletPercent);
  ch.print(",\"k\":"); ch.print((uint8_t)calState);
  ch.print(",\"calRes\":"); ch.print(lastCalResultCode);
  if (calState == CAL_CALIBRATING) {
    ch.print(",\"calPulses\":"); ch.print((uint32_t)getCalibrationPulsesPassed());
  }
  ch.print(",\"e\":"); ch.print(almCode);
  ch.print(",\"fr\":"); ch.print(faultRow);
  ch.print(",\"wf\":"); ch.print(wheelFaultCode);
  ch.print(",\"p\":"); ch.print(gearSlipLimit);
  ch.print(",\"q\":"); ch.print(teethPerMeter, 1);
  ch.print(",\"f\":"); ch.print((float)distPerPulseUm * 0.000001f, 6);
  ch.print(",\"fl\":"); ch.print(flagsMask);
  ch.print(",\"r\":"); ch.print(rPacked);

  ch.print(",\"y\":[");
  for (uint8_t i = 0; i < NUM_ROWS; i++) {
    ch.print(snapSeeds[i]);
    if (i < NUM_ROWS - 1) ch.print(",");
  }

  ch.print("],\"j\":[");
  for (uint8_t i = 0; i < NUM_ROWS; i++) {
    ch.print(snapDbl[i] + snapTrp[i]);
    if (i < NUM_ROWS - 1) ch.print(",");
  }

  ch.print("],\"g\":"); ch.print(gPacked);
  ch.print("}\r\n");
}
