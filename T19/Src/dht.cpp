#include "dht.hpp"

#include "main.h"

namespace dht {

Air read()
{
	__HAL_RCC_GPIOB_CLK_ENABLE();
	__HAL_RCC_TIM3_CLK_ENABLE();
	/* TIM3 channel 2 = PB5 takes the time of each falling edge, so an interrupt of the ADCs
	   does not disturb it: the next edge comes 77 us later at the earliest. */
	TIM3->CR1 = 0;
	TIM3->PSC = SystemCoreClock / 1'000'000u - 1u;
	TIM3->ARR = 0xFFFFu;
	TIM3->CCMR1 = TIM_CCMR1_CC2S_0 | 3u << TIM_CCMR1_IC2F_Pos;      /* input, 8 equal samples */
	TIM3->CCER = TIM_CCER_CC2P | TIM_CCER_CC2E;
	TIM3->EGR = TIM_EGR_UG;
	TIM3->CR1 = TIM_CR1_CEN;

	GPIO_InitTypeDef g = {};
	g.Pin = GPIO_PIN_5;
	g.Mode = GPIO_MODE_OUTPUT_OD;
	g.Pull = GPIO_PULLUP;
	g.Speed = GPIO_SPEED_FREQ_LOW;
	HAL_GPIO_WritePin(GPIOB, GPIO_PIN_5, GPIO_PIN_RESET);
	HAL_GPIO_Init(GPIOB, &g);
	HAL_Delay(2);                            /* the start: low for 1 - 10 ms */
	g.Mode = GPIO_MODE_AF_OD;
	g.Alternate = GPIO_AF2_TIM3;
	HAL_GPIO_Init(GPIOB, &g);                /* lets the line go */

	uint16_t fall[64];
	uint32_t n = 0;
	const uint32_t t0 = HAL_GetTick();
	while (HAL_GetTick() - t0 < 8u) {        /* the answer takes 5 ms at most */
		if ((TIM3->SR & TIM_SR_CC2IF) != 0u && n < 64u) {
			fall[n++] = static_cast<uint16_t>(TIM3->CCR2);
		}
	}
	TIM3->CR1 = 0;
	return decode(fall, n);
}

}
