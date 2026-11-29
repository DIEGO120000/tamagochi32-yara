#include "tamagotchi_core.h"

#include <assert.h>
#include <stdio.h>

using namespace tamagotchi_core;

int main()
{
  reset();
  assert(view() == VIEW_CLOCK);
  assert(sizeof(NativeTamaState) <= POMODORO_EEPROM_OFFSET);
  adjustClockHour();
  adjustClockMinute();
  confirmClock();
  assert(view() == VIEW_PET);
  assert(state().stage == STAGE_EGG);
  tick(299);
  assert(state().stage == STAGE_EGG);
  assert(tick(1));
  assert(state().stage == STAGE_BABY);

  NativeTamaState saved = snapshot();
  reset();
  assert(restore(saved));
  assert(state().stage == STAGE_BABY);
  saved.hunger = 5;
  assert(!restore(saved));

  reset();
  confirmClock();
  tick(3900);
  input(INPUT_CONFIRM); // Food submenu
  input(INPUT_CONFIRM); // Feed
  assert(state().hunger == 4);
  input(INPUT_CONFIRM); // Reopen food
  input(INPUT_NAVIGATE); // Snack
  input(INPUT_CONFIRM);
  assert(state().stage == STAGE_CHILD);
  assert(state().happiness == 4);
  assert(state().weight == 8);

  reset();
  confirmClock();
  tick(300);
  input(INPUT_NAVIGATE); // Light
  input(INPUT_NAVIGATE); // Game
  input(INPUT_CONFIRM);
  assert(view() == VIEW_GAME);
  for (int i = 0; i < 5; ++i) input((i & 1) ? INPUT_CANCEL : INPUT_NAVIGATE);
  assert(view() == VIEW_PET);
  assert(state().gameRounds == 5);

  reset();
  confirmClock();
  tick(300);
  input(INPUT_NAVIGATE); // Light
  input(INPUT_CONFIRM);
  assert(state().lightOn == 1);
  for (int i = 0; i < 3; ++i) input(INPUT_NAVIGATE);
  input(INPUT_NAVIGATE); // Statistics
  input(INPUT_CONFIRM);
  assert(view() == VIEW_STATS);

  uint8_t pixels[LCD_HEIGHT][LCD_WIDTH / 8];
  uint8_t icons[MENU_ICON_COUNT];
  render(pixels, icons);
  assert(icons[5] == 1);

  puts("native Tamagotchi core tests passed");
  return 0;
}