// Start-up code for the emulated board MPS2 with a Cortex-M4F (AN386).
#include <stdint.h>

extern uint32_t _sidata, _sdata, _edata, _sbss, _ebss, _estack;
extern "C" void (*__init_array_start[])();
extern "C" void (*__init_array_end[])();
int main();

static void leave(uint32_t reason) {
  register uint32_t op asm("r0") = 0x18;  // semihosting: exit
  register uint32_t why asm("r1") = reason;
  asm volatile("bkpt 0xAB" : : "r"(op), "r"(why));
  for (;;) {
  }
}
extern "C" void fault() { leave(0x20023); }
extern "C" void reset() {
  *reinterpret_cast<volatile uint32_t*>(0xE000ED88) |= 0xFu << 20;  // FPU on
  asm volatile("dsb\n isb");
  // Fill the free RAM, so that the deepest use of the stack can be seen afterwards
  for (uint32_t* p = &_ebss; p < reinterpret_cast<uint32_t*>(__builtin_frame_address(0)) - 16; ++p) *p = 0xC5C5C5C5u;
  const uint32_t* from = &_sidata;
  for (uint32_t* p = &_sdata; p < &_edata;) *p++ = *from++;
  for (uint32_t* p = &_sbss; p < &_ebss;) *p++ = 0;
  for (auto f = __init_array_start; f != __init_array_end; ++f) (*f)();
  main();
  leave(0x20026);
}

__attribute__((section(".vectors"), used)) static const uintptr_t vectors[16] = {
    reinterpret_cast<uintptr_t>(&_estack), reinterpret_cast<uintptr_t>(reset), reinterpret_cast<uintptr_t>(fault),
    reinterpret_cast<uintptr_t>(fault),    reinterpret_cast<uintptr_t>(fault), reinterpret_cast<uintptr_t>(fault),
    reinterpret_cast<uintptr_t>(fault)};
