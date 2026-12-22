// SF3-PC-Origin - what the hardware layer expects of parts this project does without: a game's own task switcher.
#include "saturn.h"
#include "state.h"
void tasks_state(State&) {}
void tasks_on_thread_stack(void (*fn)(void*), void* arg) { fn(arg); }
int  sh2_active_slots() { return 0; }
const SH2Module* sh2_active_slot(int) { return nullptr; }
void sh2_set_active_slot(int, const SH2Module*) {}
