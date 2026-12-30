#include "sd_port.hpp"

#include "main.h"

namespace sd::port {
namespace {

constexpr uint32_t kSlow = 7u;            /* 80 MHz / 256 = 312 kHz, until the card is ready */
constexpr uint32_t kFast = 4u;            /* 80 MHz / 32 = 2.5 MHz: loose wires, and few data */

}

uint8_t xchg(uint8_t v)
{
	volatile uint8_t *const dr = reinterpret_cast<volatile uint8_t *>(&SPI3->DR);
	*dr = v;
	while ((SPI3->SR & SPI_SR_RXNE) == 0u) {
	}
	return *dr;
}

void cs(bool high)
{
	GPIOD->BSRR = high ? static_cast<uint32_t>(GPIO_PIN_2) : static_cast<uint32_t>(GPIO_PIN_2) << 16;
}

void fast()
{
	while ((SPI3->SR & SPI_SR_BSY) != 0u) {
	}
	CLEAR_BIT(SPI3->CR1, SPI_CR1_SPE);
	MODIFY_REG(SPI3->CR1, SPI_CR1_BR, kFast << SPI_CR1_BR_Pos);
	SET_BIT(SPI3->CR1, SPI_CR1_SPE);
}

uint32_t ms() { return HAL_GetTick(); }
void wait(uint32_t ms) { HAL_Delay(ms); }

void init()
{
	__HAL_RCC_GPIOC_CLK_ENABLE();
	__HAL_RCC_GPIOD_CLK_ENABLE();
	__HAL_RCC_SPI3_CLK_ENABLE();
	cs(true);
	GPIO_InitTypeDef g = {};
	g.Pin = GPIO_PIN_2;
	g.Mode = GPIO_MODE_OUTPUT_PP;
	g.Pull = GPIO_NOPULL;
	g.Speed = GPIO_SPEED_FREQ_LOW;
	HAL_GPIO_Init(GPIOD, &g);
	g.Pin = GPIO_PIN_10 | GPIO_PIN_11 | GPIO_PIN_12;
	g.Mode = GPIO_MODE_AF_PP;
	g.Pull = GPIO_PULLUP;                 /* DO without a card reads 0xFF: no answer */
	g.Speed = GPIO_SPEED_FREQ_MEDIUM;
	g.Alternate = GPIO_AF6_SPI3;
	HAL_GPIO_Init(GPIOC, &g);
	SPI3->CR1 = SPI_CR1_MSTR | SPI_CR1_SSM | SPI_CR1_SSI | kSlow << SPI_CR1_BR_Pos;
	SPI3->CR2 = 7u << SPI_CR2_DS_Pos | SPI_CR2_FRXTH;        /* 8 bits */
	SET_BIT(SPI3->CR1, SPI_CR1_SPE);
}

}
