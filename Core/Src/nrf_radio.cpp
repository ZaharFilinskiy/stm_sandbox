#include "nrf_radio.h"
#include "stm32h7xx_hal.h"
#include "nRF24L01.h"
#include <string.h>

using namespace nRF24L01;
static SPI_HandleTypeDef spi;
static constexpr uint16_t csn = GPIO_PIN_11, ce = GPIO_PIN_10;

bool radio_board_init(void)
{
    __HAL_RCC_GPIOE_CLK_ENABLE();
    __HAL_RCC_SPI4_CLK_ENABLE();
    HAL_GPIO_WritePin(GPIOE, ce, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(GPIOE, csn, GPIO_PIN_SET);
    GPIO_InitTypeDef pin{};
    pin.Pin = ce | csn;
    pin.Mode = GPIO_MODE_OUTPUT_PP;
    pin.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(GPIOE, &pin);
    pin.Pin = GPIO_PIN_12 | GPIO_PIN_13 | GPIO_PIN_14;
    pin.Mode = GPIO_MODE_AF_PP;
    pin.Alternate = GPIO_AF5_SPI4;
    HAL_GPIO_Init(GPIOE, &pin);
    RCC_PeriphCLKInitTypeDef clock{};
    clock.PeriphClockSelection = RCC_PERIPHCLK_SPI4;
    clock.Spi45ClockSelection = RCC_SPI45CLKSOURCE_D2PCLK2;
    if (HAL_RCCEx_PeriphCLKConfig(&clock) != HAL_OK)
        return false;
    spi.Instance = SPI4;
    spi.Init.Mode = SPI_MODE_MASTER;
    spi.Init.Direction = SPI_DIRECTION_2LINES;
    spi.Init.DataSize = SPI_DATASIZE_8BIT;
    spi.Init.NSS = SPI_NSS_SOFT;
    spi.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_32;
    spi.Init.MasterKeepIOState = SPI_MASTER_KEEP_IO_STATE_ENABLE;
    return HAL_SPI_Init(&spi) == HAL_OK;
}

static bool command(uint8_t op, const uint8_t *payload = nullptr,
                    uint8_t length = 0, uint8_t *reply = nullptr)
{
    uint8_t tx[33]{op}, rx[33]{};
    if (length > 32)
        return false;
    if (payload)
        memcpy(tx + 1, payload, length);
    HAL_GPIO_WritePin(GPIOE, csn, GPIO_PIN_RESET);
    auto result = HAL_SPI_TransmitReceive(&spi, tx, rx, length + 1, 10);
    HAL_GPIO_WritePin(GPIOE, csn, GPIO_PIN_SET);
    if (reply)
        *reply = rx[1];
    return result == HAL_OK && !(rx[0] & 0x80);
}

static bool reg(uint8_t address, uint8_t value)
{
    return command(W_REGISTER | address, &value, 1);
}

bool radio_init(void)
{
    static const uint8_t address[] = {'N','O','D','E','1'};
    uint8_t channel = 0;
    if (!reg(CONFIG, 0x0c) || !reg(SETUP_AW, 3) || !reg(EN_AA, 0) ||
        !reg(FEATURE, 0) || !reg(DYNPD, 0) || !reg(RF_SETUP, 2) ||
        !reg(RF_CH, 76) || !command(R_REGISTER | RF_CH, nullptr, 1, &channel) ||
        channel != 76 || !command(W_REGISTER | TX_ADDR, address, sizeof(address)) ||
        !command(FLUSH_TX) || !reg(STATUS, 0x70) || !reg(CONFIG, 0x0e))
        return false;
    HAL_Delay(5);
    return true;
}

bool radio_transmit(const uint8_t *data, uint8_t length)
{
    if (!data || !length || !command(W_TX_PAYLOAD, data, length))
        return false;
    HAL_GPIO_WritePin(GPIOE, ce, GPIO_PIN_SET);
    HAL_Delay(1);
    HAL_GPIO_WritePin(GPIOE, ce, GPIO_PIN_RESET);
    uint32_t start = HAL_GetTick();
    do {
        uint8_t status;
        if (!command(R_REGISTER | STATUS, nullptr, 1, &status))
            return false;
        if (status & (1U << TX_DS))
            return reg(STATUS, 1U << TX_DS);
    } while (HAL_GetTick() - start < 10);
    return false;
}
