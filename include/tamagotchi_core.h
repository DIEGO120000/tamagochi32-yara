#pragma once

#include <stdint.h>

#define POMODORO_EEPROM_OFFSET 0x184

namespace tamagotchi_core {

static const uint8_t LCD_WIDTH = 32;
static const uint8_t LCD_HEIGHT = 16;
static const uint8_t MENU_ICON_COUNT = 8;

enum Stage : uint8_t {
  STAGE_CLOCK_SETUP = 0,
  STAGE_EGG,
  STAGE_BABY,
  STAGE_CHILD,
  STAGE_TEEN,
  STAGE_ADULT,
  STAGE_BILL,
  STAGE_DEAD
};

enum Input : uint8_t {
  INPUT_NAVIGATE = 0,
  INPUT_CONFIRM,
  INPUT_CANCEL
};

enum View : uint8_t {
  VIEW_CLOCK = 0,
  VIEW_PET,
  VIEW_FOOD,
  VIEW_GAME,
  VIEW_STATS,
  VIEW_DEAD
};

struct __attribute__((packed)) NativeTamaState {
  uint32_t magic;
  uint8_t version;
  uint8_t stage;
  uint8_t clockHour;
  uint8_t clockMinute;
  uint8_t clockSecond;
  uint8_t clockConfigured;
  uint8_t hunger;
  uint8_t happiness;
  uint8_t weight;
  uint8_t discipline;
  uint8_t careErrors;
  uint8_t poop;
  uint8_t sick;
  uint8_t asleep;
  uint8_t lightOn;
  uint8_t attention;
  uint8_t gameWins;
  uint8_t gameRounds;
  uint8_t gameCorrect;
  uint8_t gameTarget;
  uint8_t foodSelection;
  uint32_t totalSeconds;
  uint32_t stageSeconds;
  uint32_t hungerElapsed;
  uint32_t happinessElapsed;
  uint32_t poopElapsed;
  uint32_t illnessElapsed;
  uint32_t randomState;
  uint16_t checksum;
};

static_assert(sizeof(NativeTamaState) <= POMODORO_EEPROM_OFFSET,
              "NativeTamaState must remain before the fixed Pomodoro EEPROM offset");

void reset();
bool restore(const NativeTamaState &savedState);
NativeTamaState snapshot();
const NativeTamaState &state();
bool clockConfigured();
bool tick(uint32_t elapsedSeconds);
void adjustClockHour();
void adjustClockMinute();
void confirmClock();
void input(Input input);
View view();
uint8_t selectedMenuItem();
void render(uint8_t pixels[LCD_HEIGHT][LCD_WIDTH / 8], uint8_t icons[MENU_ICON_COUNT]);
bool consumeSoundEvent(uint16_t &frequency, uint16_t &durationMs);
const char *stageName();

}