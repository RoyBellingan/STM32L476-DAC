#include "main.h"

/* The handlers of Core/Src/stm32l4xx_it.c, with one difference: the NMI.

   Power lost while a row is written can leave a double word with a wrong ECC.
   Reading it later gives an NMI (RM0351, FLASH_ECCR.ECCD). With the endless loop
   of the common file the board would never start again until a full erase. Here
   the flag is cleared and the read returns wrong data: the CRC drops that row. */
extern "C" {

void NMI_Handler(void)
{
	if ((FLASH->ECCR & FLASH_ECCR_ECCD) != 0u) {
		FLASH->ECCR |= FLASH_ECCR_ECCD;      /* write 1 to clear */
		return;
	}
	while (true) {
	}
}

void HardFault_Handler(void)  { while (true) { } }
void MemManage_Handler(void)  { while (true) { } }
void BusFault_Handler(void)   { while (true) { } }
void UsageFault_Handler(void) { while (true) { } }
void SVC_Handler(void)        { }
void DebugMon_Handler(void)   { }
void PendSV_Handler(void)     { }
void SysTick_Handler(void)    { HAL_IncTick(); }
void DMA1_Channel3_IRQHandler(void) { HAL_DMA_IRQHandler(&hdma_dac1); }
void USART2_IRQHandler(void)        { HAL_UART_IRQHandler(&huart2); }

}
