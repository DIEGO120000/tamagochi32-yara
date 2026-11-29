#include "tamagotchi_core.h"

#include <string.h>

#include "tamagotchi_assets.h"

namespace tamagotchi_core {
namespace {

static const uint32_t STATE_MAGIC = 0x54414D41UL;
static const uint8_t STATE_VERSION = 1;
static const uint32_t EGG_SECONDS = 300;
static const uint32_t BABY_SECONDS = 60UL * 60UL;
static const uint32_t GROWTH_SECONDS = 24UL * 60UL * 60UL;
static const uint32_t HUNGER_INTERVAL = 60UL * 60UL;
static const uint32_t HAPPINESS_INTERVAL = 90UL * 60UL;
static const uint32_t POOP_INTERVAL = 4UL * 60UL * 60UL;
static const uint16_t ACTION_TONE_MS = 90;

static NativeTamaState currentState;
static View currentView = VIEW_CLOCK;
static uint8_t menuItem = 0;
static uint8_t statsPage = 0;
static uint16_t queuedFrequency = 0;
static uint16_t queuedDuration = 0;

static uint16_t checksum(const NativeTamaState &candidate)
{
  const uint8_t *bytes = reinterpret_cast<const uint8_t *>(&candidate);
  uint16_t value = 0xA55A;
  for (size_t i = 0; i < sizeof(NativeTamaState) - sizeof(candidate.checksum); ++i) {
    value = static_cast<uint16_t>((value << 5) | (value >> 11));
    value ^= bytes[i];
  }
  return value;
}

static uint32_t nextRandom()
{
  uint32_t x = currentState.randomState;
  if (x == 0) x = 0x6D2B79F5UL;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  currentState.randomState = x;
  return x;
}

static void queueTone(uint8_t noteIndex)
{
  queuedFrequency = tamagotchi_assets::buzzerFrequencies[noteIndex % 8];
  queuedDuration = ACTION_TONE_MS;
}

static uint8_t clampHeart(uint8_t value)
{
  return value > 4 ? 4 : value;
}

static bool isAlive()
{
  return currentState.stage >= STAGE_EGG && currentState.stage < STAGE_DEAD;
}

static void updateAttention()
{
  currentState.attention = (currentState.hunger == 0 || currentState.happiness == 0 ||
                            currentState.poop > 0 || currentState.sick > 0 ||
                            (currentState.asleep && currentState.lightOn)) ? 1 : 0;
}

static void evolve(uint8_t newStage)
{
  currentState.stage = newStage;
  currentState.stageSeconds = 0;
  currentState.hungerElapsed = 0;
  currentState.happinessElapsed = 0;
  currentState.poopElapsed = 0;
  currentState.asleep = 0;
  updateAttention();
  queueTone(3);
}

static void updateClockAndSleep()
{
  if (++currentState.clockSecond >= 60) {
    currentState.clockSecond = 0;
    if (++currentState.clockMinute >= 60) {
      currentState.clockMinute = 0;
      currentState.clockHour = static_cast<uint8_t>((currentState.clockHour + 1) % 24);
    }
  }

  const bool sleepTime = currentState.clockHour >= 20 || currentState.clockHour < 8;
  currentState.asleep = sleepTime ? 1 : 0;
  updateAttention();
}

static void finishGameRound(uint8_t guess)
{
  if (guess == currentState.gameTarget) ++currentState.gameCorrect;
  ++currentState.gameRounds;
  queueTone(guess == currentState.gameTarget ? 5 : 1);

  if (currentState.gameRounds >= 5) {
    if (currentState.gameCorrect >= 3) {
      currentState.happiness = clampHeart(static_cast<uint8_t>(currentState.happiness + 1));
      if (currentState.gameCorrect >= 4 && currentState.weight > 1) --currentState.weight;
      ++currentState.gameWins;
    } else if (currentState.happiness > 0) {
      --currentState.happiness;
    }
    currentView = VIEW_PET;
    updateAttention();
  } else {
    currentState.gameTarget = static_cast<uint8_t>(nextRandom() & 1U);
  }
}

static void startGame()
{
  currentState.gameRounds = 0;
  currentState.gameCorrect = 0;
  currentState.gameTarget = static_cast<uint8_t>(nextRandom() & 1U);
  currentView = VIEW_GAME;
}

static void feed()
{
  if (currentState.foodSelection == 0) {
    currentState.hunger = clampHeart(static_cast<uint8_t>(currentState.hunger + 1));
    if (currentState.weight < 99) ++currentState.weight;
  } else {
    currentState.happiness = clampHeart(static_cast<uint8_t>(currentState.happiness + 1));
    currentState.weight = static_cast<uint8_t>(currentState.weight > 97 ? 99 : currentState.weight + 2);
    if ((nextRandom() & 3U) == 0 && currentState.sick < 4) ++currentState.sick;
  }
  currentState.hungerElapsed = 0;
  currentState.happinessElapsed = 0;
  currentView = VIEW_PET;
  updateAttention();
  queueTone(2);
}

static void advanceOneSecond()
{
  if (!currentState.clockConfigured || !isAlive()) return;

  ++currentState.totalSeconds;
  ++currentState.stageSeconds;
  updateClockAndSleep();

  if (currentState.stage == STAGE_EGG) {
    if (currentState.stageSeconds >= EGG_SECONDS) evolve(STAGE_BABY);
    return;
  }

  ++currentState.hungerElapsed;
  ++currentState.happinessElapsed;
  ++currentState.poopElapsed;

  if (currentState.hungerElapsed >= HUNGER_INTERVAL) {
    currentState.hungerElapsed = 0;
    if (currentState.hunger > 0) --currentState.hunger;
    else if (currentState.careErrors < 255) ++currentState.careErrors;
  }
  if (currentState.happinessElapsed >= HAPPINESS_INTERVAL) {
    currentState.happinessElapsed = 0;
    if (currentState.happiness > 0) --currentState.happiness;
    else if (currentState.careErrors < 255) ++currentState.careErrors;
  }
  if (currentState.poopElapsed >= POOP_INTERVAL) {
    currentState.poopElapsed = 0;
    if (currentState.poop < 4) ++currentState.poop;
  }

  if (currentState.sick > 0) {
    ++currentState.illnessElapsed;
    if (currentState.illnessElapsed >= 3UL * 60UL * 60UL) {
      currentState.illnessElapsed = 0;
      if (currentState.sick < 4) ++currentState.sick;
      else evolve(STAGE_DEAD);
    }
  }

  if (currentState.stage == STAGE_BABY && currentState.stageSeconds >= BABY_SECONDS) {
    evolve(STAGE_CHILD);
  } else if (currentState.stage == STAGE_CHILD && currentState.stageSeconds >= GROWTH_SECONDS) {
    evolve(STAGE_TEEN);
  } else if (currentState.stage == STAGE_TEEN && currentState.stageSeconds >= GROWTH_SECONDS) {
    evolve(STAGE_ADULT);
  } else if (currentState.stage == STAGE_ADULT && currentState.stageSeconds >= GROWTH_SECONDS &&
             currentState.careErrors == 0 && currentState.discipline >= 8) {
    evolve(STAGE_BILL);
  }

  if (currentState.hunger == 0 && currentState.happiness == 0 && currentState.poop >= 3 &&
      currentState.sick < 4 && (nextRandom() & 0x3FFU) == 0) {
    ++currentState.sick;
  }
  updateAttention();
}

static void setPixel(uint8_t pixels[LCD_HEIGHT][LCD_WIDTH / 8], uint8_t x, uint8_t y)
{
  if (x < LCD_WIDTH && y < LCD_HEIGHT) pixels[y][x / 8] |= static_cast<uint8_t>(0x80U >> (x % 8));
}

static bool findSpriteRecord(uint16_t romPc, uint16_t &offset)
{
  for (uint16_t i = 0; i < tamagotchi_assets::romLiteralRecordCount; ++i) {
    const tamagotchi_assets::RomLiteralRecord &record = tamagotchi_assets::romLiteralRecords[i];
    if (record.romPc == romPc && record.byteCount == 16) {
      offset = record.byteOffset;
      return true;
    }
  }
  return false;
}

static uint16_t spritePcForStage(uint8_t stage)
{
  // Literal ROM table addresses; the dump does not provide character labels.
  static const uint16_t stageSpritePc[] = {
    0x1030, 0x1050, 0x1090, 0x1230, 0x14E0
  };
  if (stage < STAGE_BABY || stage > STAGE_BILL) return 0x1030;
  return stageSpritePc[stage - STAGE_BABY];
}

static void drawRomSprite(uint8_t pixels[LCD_HEIGHT][LCD_WIDTH / 8], uint8_t stage)
{
  uint16_t topOffset = 0;
  uint16_t bottomOffset = 0;
  const uint16_t topPc = spritePcForStage(stage);
  if (!findSpriteRecord(topPc, topOffset) || !findSpriteRecord(topPc + 0x10, bottomOffset)) return;

  for (uint8_t x = 0; x < 16; ++x) {
    const uint8_t upper = tamagotchi_assets::romLiteralBytes[topOffset + x];
    const uint8_t lower = tamagotchi_assets::romLiteralBytes[bottomOffset + x];
    for (uint8_t y = 0; y < 8; ++y) {
      if ((upper >> y) & 1U) setPixel(pixels, static_cast<uint8_t>(8 + x), y);
      if ((lower >> y) & 1U) setPixel(pixels, static_cast<uint8_t>(8 + x), static_cast<uint8_t>(8 + y));
    }
  }
}

}

void reset()
{
  memset(&currentState, 0, sizeof(currentState));
  currentState.magic = STATE_MAGIC;
  currentState.version = STATE_VERSION;
  currentState.stage = STAGE_CLOCK_SETUP;
  currentState.clockHour = 12;
  currentState.weight = 5;
  currentState.hunger = 4;
  currentState.happiness = 4;
  currentState.randomState = 0xA341316CUL;
  currentState.checksum = checksum(currentState);
  currentView = VIEW_CLOCK;
  menuItem = 0;
  statsPage = 0;
  queuedFrequency = 0;
  queuedDuration = 0;
}

bool restore(const NativeTamaState &savedState)
{
  if (savedState.magic != STATE_MAGIC || savedState.version != STATE_VERSION ||
      savedState.checksum != checksum(savedState) || savedState.stage > STAGE_DEAD ||
      savedState.clockHour > 23 || savedState.clockMinute > 59 || savedState.clockSecond > 59 ||
      savedState.clockConfigured > 1 || savedState.hunger > 4 || savedState.happiness > 4 ||
      savedState.weight > 99 || savedState.poop > 4 || savedState.sick > 4 ||
      savedState.asleep > 1 || savedState.lightOn > 1) return false;

  currentState = savedState;
  currentView = savedState.stage == STAGE_CLOCK_SETUP ? VIEW_CLOCK :
                (savedState.stage == STAGE_DEAD ? VIEW_DEAD : VIEW_PET);
  menuItem = 0;
  statsPage = 0;
  return true;
}

NativeTamaState snapshot()
{
  NativeTamaState copy = currentState;
  copy.magic = STATE_MAGIC;
  copy.version = STATE_VERSION;
  copy.checksum = checksum(copy);
  return copy;
}

const NativeTamaState &state()
{
  return currentState;
}

bool clockConfigured()
{
  return currentState.clockConfigured != 0;
}

bool tick(uint32_t elapsedSeconds)
{
  if (!currentState.clockConfigured || !isAlive() || elapsedSeconds == 0) return false;
  const uint8_t oldStage = currentState.stage;
  const uint8_t oldHunger = currentState.hunger;
  const uint8_t oldHappiness = currentState.happiness;
  const uint8_t oldPoop = currentState.poop;
  const uint8_t oldSick = currentState.sick;
  const uint8_t oldAttention = currentState.attention;
  const uint8_t oldHour = currentState.clockHour;
  const uint8_t oldMinute = currentState.clockMinute;
  for (uint32_t i = 0; i < elapsedSeconds && isAlive(); ++i) advanceOneSecond();
  return oldStage != currentState.stage || oldHunger != currentState.hunger ||
         oldHappiness != currentState.happiness || oldPoop != currentState.poop ||
         oldSick != currentState.sick || oldAttention != currentState.attention ||
         oldHour != currentState.clockHour || oldMinute != currentState.clockMinute;
}

void adjustClockHour()
{
  if (!currentState.clockConfigured) currentState.clockHour = static_cast<uint8_t>((currentState.clockHour + 1) % 24);
}

void adjustClockMinute()
{
  if (!currentState.clockConfigured) currentState.clockMinute = static_cast<uint8_t>((currentState.clockMinute + 1) % 60);
}

void confirmClock()
{
  if (currentState.clockConfigured) return;
  currentState.clockConfigured = 1;
  currentState.stage = STAGE_EGG;
  currentState.stageSeconds = 0;
  currentState.totalSeconds = 0;
  currentState.clockSecond = 0;
  currentView = VIEW_PET;
  queueTone(4);
}

void input(Input event)
{
  if (currentState.stage == STAGE_CLOCK_SETUP) {
    if (event == INPUT_NAVIGATE) adjustClockHour();
    else if (event == INPUT_CONFIRM) adjustClockMinute();
    else confirmClock();
    return;
  }
  if (currentState.stage == STAGE_DEAD) {
    if (event == INPUT_CONFIRM) currentView = VIEW_DEAD;
    return;
  }

  if (currentView == VIEW_GAME) {
    if (event == INPUT_CANCEL) finishGameRound(1);
    else if (event == INPUT_NAVIGATE) finishGameRound(0);
    return;
  }
  if (currentView == VIEW_FOOD) {
    if (event == INPUT_NAVIGATE) currentState.foodSelection ^= 1U;
    else if (event == INPUT_CONFIRM) feed();
    else currentView = VIEW_PET;
    return;
  }
  if (currentView == VIEW_STATS) {
    if (event == INPUT_NAVIGATE) statsPage = static_cast<uint8_t>((statsPage + 1) % 3);
    else if (event == INPUT_CANCEL) currentView = VIEW_PET;
    else statsPage = static_cast<uint8_t>((statsPage + 1) % 3);
    return;
  }
  if (event != INPUT_CONFIRM) {
    if (event == INPUT_NAVIGATE) menuItem = static_cast<uint8_t>((menuItem + 1) % MENU_ICON_COUNT);
    return;
  }

  switch (menuItem) {
    case 0: currentState.foodSelection = 0; currentView = VIEW_FOOD; break;
    case 1:
      currentState.lightOn ^= 1U;
      updateAttention();
      queueTone(0);
      break;
    case 2: startGame(); break;
    case 3:
      if (currentState.sick > 0) --currentState.sick;
      if (currentState.sick == 0) currentState.illnessElapsed = 0;
      updateAttention();
      queueTone(2);
      break;
    case 4: currentState.poop = 0; currentState.poopElapsed = 0; updateAttention(); queueTone(1); break;
    case 5: currentView = VIEW_STATS; statsPage = 0; break;
    case 6:
      if (currentState.attention && currentState.hunger > 0 && currentState.happiness > 0 &&
          currentState.poop == 0 && currentState.sick == 0 && currentState.discipline < 100) {
        ++currentState.discipline;
        currentState.attention = 0;
      } else if (currentState.careErrors < 255) {
        ++currentState.careErrors;
      }
      queueTone(6);
      break;
    case 7: currentState.attention = 0; break;
    default: break;
  }
}

View view()
{
  if (currentState.stage == STAGE_CLOCK_SETUP) return VIEW_CLOCK;
  if (currentState.stage == STAGE_DEAD) return VIEW_DEAD;
  return currentView;
}

uint8_t selectedMenuItem()
{
  return menuItem;
}

void render(uint8_t pixels[LCD_HEIGHT][LCD_WIDTH / 8], uint8_t icons[MENU_ICON_COUNT])
{
  memset(pixels, 0, LCD_HEIGHT * (LCD_WIDTH / 8));
  memset(icons, 0, MENU_ICON_COUNT);
  if (currentState.stage == STAGE_EGG) {
    const uint8_t frame = static_cast<uint8_t>((currentState.stageSeconds / 2) % tamagotchi_assets::lcdFrameCount);
    const uint8_t *frameData = tamagotchi_assets::lcdFrames[frame];
    for (uint8_t y = 0; y < LCD_HEIGHT; ++y) {
      for (uint8_t x = 0; x < LCD_WIDTH / 8; ++x) pixels[y][x] = frameData[y * 4 + x];
    }
  } else if (currentState.stage != STAGE_CLOCK_SETUP && currentState.stage != STAGE_DEAD &&
             !(currentState.asleep && !currentState.lightOn)) {
    drawRomSprite(pixels, currentState.stage);
    if (currentView == VIEW_PET || currentView == VIEW_FOOD || currentView == VIEW_STATS) icons[menuItem] = 1;
  }
}

bool consumeSoundEvent(uint16_t &frequency, uint16_t &durationMs)
{
  if (queuedFrequency == 0 || queuedDuration == 0) return false;
  frequency = queuedFrequency;
  durationMs = queuedDuration;
  queuedFrequency = 0;
  queuedDuration = 0;
  return true;
}

const char *stageName()
{
  switch (currentState.stage) {
    case STAGE_CLOCK_SETUP: return "CLOCK SET";
    case STAGE_EGG: return "EGG";
    case STAGE_BABY: return "BABY";
    case STAGE_CHILD: return "CHILD";
    case STAGE_TEEN: return "TEEN";
    case STAGE_ADULT: return "ADULT";
    case STAGE_BILL: return "BILL";
    case STAGE_DEAD: return "DEAD";
    default: return "UNKNOWN";
  }
}

}