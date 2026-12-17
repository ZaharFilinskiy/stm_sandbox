#include "nrf_radio.h"
#ifdef ETHERNET_CRYPTO
#include "bridge.h"
#endif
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
#ifdef ETHERNET_CRYPTO
    if (result == HAL_TIMEOUT) ++ec_stats.timeouts;
#endif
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
#ifdef ETHERNET_CRYPTO
    auto verify = [](uint8_t addr, uint8_t expected, volatile uint32_t &dest) {
        uint8_t v;
        if (!command(R_REGISTER | addr, nullptr, 1, &v)) return false;
        dest = v;
        return v == expected;
    };
    ec_stats.rf_channel = channel;
    if (!reg(RX_PW_P0,32) ||
        !verify(CONFIG,14,ec_stats.rf_config) || !verify(EN_AA,0,ec_stats.rf_autoack) ||
        !verify(DYNPD,0,ec_stats.rf_dynamic) || !verify(FEATURE,0,ec_stats.rf_feature) ||
        !verify(RF_SETUP,2,ec_stats.rf_setup) || !verify(RX_PW_P0,32,ec_stats.rf_width) ||
        !verify(SETUP_AW,3,ec_stats.rf_aw)) return false;
#endif
    return true;
}

bool radio_transmit(const uint8_t *data, uint8_t length)
{
#ifdef ETHERNET_CRYPTO
    if (length != 32) return false;
#endif
    if (!data || !length || !command(W_TX_PAYLOAD, data, length))
        return false;
    HAL_GPIO_WritePin(GPIOE, ce, GPIO_PIN_SET);
#ifdef ETHERNET_CRYPTO
    uint32_t pulse = TIM5->CNT;
    while (TIM5->CNT - pulse < 1024u) {} // 16 us at 64 MHz
#else
    HAL_Delay(1);
#endif
    HAL_GPIO_WritePin(GPIOE, ce, GPIO_PIN_RESET);
    uint32_t start = HAL_GetTick();
    do {
        uint8_t status;
        if (!command(R_REGISTER | STATUS, nullptr, 1, &status))
            return false;
        if (status & (1U << TX_DS))
            return reg(STATUS, 1U << TX_DS);
    } while (HAL_GetTick() - start < 10);
#ifdef ETHERNET_CRYPTO
    ++ec_stats.timeouts;
#endif
    return false;
}

#ifdef ETHERNET_CRYPTO
void radio_off(void)
{
    HAL_GPIO_WritePin(GPIOE, ce, GPIO_PIN_RESET);
    command(FLUSH_TX);
    reg(STATUS, 0x70);
    reg(CONFIG, 0x0c);
}
#endif
