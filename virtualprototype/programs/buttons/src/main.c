#include <stdio.h>
#include <stdint.h>
#include <cache.h>
#include <vga.h>
#include <switches.h>
#include <swap.h>
#include <defs.h>
#include <perf.h>

// Constants describing the output device
#define SCREEN_WIDTH 512   //!< screen width
#define SCREEN_HEIGHT 512  //!< screen height

//2.3 IRQ-driven
#define SR_IE               (1 << 2)
#define PICMR_DIP_SWITCHES  (1 << 2)
#define PICMR_BUTTONS       (1 << 3)

// Interrupt masks
#define SW2_IRQ_MASK          0x40000000
#define DIP_IRQ_MASK          0xFF000000
#define JOYSTICK_IRQ_MASK     0x1F000000

// Constants describing the initial view port on the fractal function
const uint32_t FRAC_WIDTH = 0x30000000; 
const uint32_t CX_0 = 0xe0000000;       
const uint32_t CY_0 = 0xe8000000;       
const uint16_t N_MAX = 64;              

// global variables indicating the zoom factor and x- and y- offset for the fractal
uint32_t delta, cxOff, cyOff, redraw;
uint32_t frameBuffer[(SCREEN_WIDTH * SCREEN_HEIGHT)/2];


void drawFractal(uint32_t *frameBuffer) {
  printf("Starting drawing a fractal\n");
  uint32_t color = (2<<16) | N_MAX;
  uint32_t * pixels = frameBuffer;
  asm volatile ("l.nios_crc r0,%[in1],%[in2],0x21"::[in1]"r"(color),[in2]"r"(delta));
  uint32_t cy = CY_0 + cyOff;
  for (int k = 0 ; k < SCREEN_HEIGHT ; k++) {
    uint32_t cx = CX_0 + cxOff;
    for (int i = 0 ; i < SCREEN_WIDTH ; i+=2) {
      asm volatile ("l.nios_rrr %[out1],%[in1],%[in2],0x20":[out1]"=r"(color):[in1]"r"(cx),[in2]"r"(cy));
      *(pixels++) = color;
      cx += delta << 1;
    }
    cy += delta;
  }
  dcache_flush();
  printf("Done\n");
}

int main() {
  icache_write_cfg( CACHE_DIRECT_MAPPED | CACHE_SIZE_8K );
  dcache_write_cfg( CACHE_DIRECT_MAPPED | CACHE_SIZE_8K | CACHE_WRITE_BACK );
  icache_enable(1);
  dcache_enable(1);
  perf_init();

  volatile unsigned int *vga = (unsigned int *) 0X50000020;
  volatile uint32_t *switches = (uint32_t *) SWITCHES_BASE_ADDRESS;

  vga_clear();

  /* Enable the vga-controller's graphic mode */
  vga[0] = swap_u32(SCREEN_WIDTH);
  vga[1] = swap_u32(SCREEN_HEIGHT);
  vga[3] = swap_u32((unsigned int)&frameBuffer[0]); // disable the vga controller by commenting this line

  delta = FRAC_WIDTH / SCREEN_WIDTH;
  cxOff = 0;
  cyOff = 0;
  redraw = 1;

  //2.3 IRQ-driven
  /*uint32_t picmr;
  uint32_t sr;

  //Enable interruption for SW2
  switches[BUTTONS_PRESSED_IRQ_ID] = SW2_IRQ_MASK;   
  //Enable interruption for all dip switches
  switches[DIP_SWITCH_PRESSED_IRQ_ID] = DIP_IRQ_MASK;  //only 8 lowest bit available

  // Read PICMR
  asm volatile ("l.mfspr %0, r0, 0x4800" : "=r"(picmr));
  // Enable IRQ 2 and IRQ 3
  picmr |= PICMR_DIP_SWITCHES | PICMR_BUTTONS;
  // Write PICMR
  asm volatile ("l.mtspr r0, %0, 0x4800" :: "r"(picmr));
    
  // Read SR
  asm volatile ("l.mfspr %0, r0, 0x0011" : "=r"(sr));
  // Enable global interrupts
  sr |= SR_IE;
  // Write SR
  asm volatile ("l.mtspr r0, %0, 0x0011" :: "r"(sr));*/

  do {
    /*uint32_t buttons = switches[3];
    uint32_t dips = switches[0];

    printf("Buttons: %04X | DIP: %04X\n", buttons, dips);*/
    //2.2 Polling
    /*uint32_t old_dip;
    uint32_t old_joystick;
    uint32_t old_buttons;
    uint32_t current_dip = switches[DIP_SWITCH_STATE_ID];
    uint32_t current_button_joystick = switches[BUTTONS_STATE_ID];
    uint32_t current_joystick = current_button_joystick & 0x1F;
    uint32_t current_buttons = current_button_joystick & ~0x1F;

    if(old_dip != current_dip ) {
      printf("DIP switches: 0x%04X\n", current_dip);
      old_dip = current_dip;
    }

    if(old_joystick != current_joystick ) {
      printf("Joystick: 0x%04X\n", current_joystick);
      old_joystick = current_joystick;
    }

    if(old_buttons!= current_buttons ) {
      printf("Buttons: 0x%04X\n", current_buttons);
      old_buttons = current_buttons;
    }*/
  
    if (redraw == 1) {
      redraw = 0;
      drawFractal(frameBuffer);
    }
  } while(1);
}
