/*
 * USART3 on PB10 (TX) / PB11 (RX): the rear CAT jack, 8N1.
 * RX: one-byte HAL_UART_Receive_IT, re-armed in the callback, into a ring.
 * TX: ring buffer drained with HAL_UART_Transmit_IT in contiguous chunks.
 */
#include "drivers.h"

#define RX_SIZE 256U
#define TX_SIZE 512U

static UART_HandleTypeDef huart3;
static uint8_t rx_byte;
static volatile uint8_t rx_buf[RX_SIZE];
static volatile uint16_t rx_head, rx_tail;
static uint8_t tx_buf[TX_SIZE];
static volatile uint16_t tx_head, tx_tail, tx_len;   /* tx_len: bytes in flight */

bool uart_init(uint32_t baud)
{
    __HAL_RCC_USART3_CLK_ENABLE();
    __HAL_RCC_USART3_FORCE_RESET();
    __HAL_RCC_USART3_RELEASE_RESET();

    huart3.Instance = USART3;
    huart3.Init.BaudRate = baud;
    huart3.Init.WordLength = UART_WORDLENGTH_8B;
    huart3.Init.StopBits = UART_STOPBITS_1;
    huart3.Init.Parity = UART_PARITY_NONE;
    huart3.Init.Mode = UART_MODE_TX_RX;
    huart3.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    huart3.Init.OverSampling = UART_OVERSAMPLING_16;
    if (HAL_UART_Init(&huart3) != HAL_OK)
        return false;

    HAL_NVIC_SetPriority(USART3_IRQn, 2, 0);
    HAL_NVIC_EnableIRQ(USART3_IRQn);
    return HAL_UART_Receive_IT(&huart3, &rx_byte, 1) == HAL_OK;
}

void USART3_IRQHandler(void)
{
    HAL_UART_IRQHandler(&huart3);
}

/* start sending the next contiguous chunk; call with USART3 IRQ masked or from it */
static void tx_kick(void)
{
    if (tx_len || tx_head == tx_tail)
        return;
    uint16_t n = (tx_head > tx_tail) ? (uint16_t)(tx_head - tx_tail) : (uint16_t)(TX_SIZE - tx_tail);
    tx_len = n;
    if (HAL_UART_Transmit_IT(&huart3, &tx_buf[tx_tail], n) != HAL_OK)
        tx_len = 0;
}

void HAL_UART_TxCpltCallback(UART_HandleTypeDef *h)
{
    if (h != &huart3) return;
    tx_tail = (uint16_t)((tx_tail + tx_len) % TX_SIZE);
    tx_len = 0;
    tx_kick();
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *h)
{
    if (h != &huart3) return;
    uint16_t n = (uint16_t)((rx_head + 1U) % RX_SIZE);
    if (n != rx_tail) {
        rx_buf[rx_head] = rx_byte;
        rx_head = n;
    }
    HAL_UART_Receive_IT(&huart3, &rx_byte, 1);
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *h)
{
    if (h != &huart3) return;
    /* overrun / framing / noise: drop the byte and keep receiving */
    HAL_UART_Receive_IT(&huart3, &rx_byte, 1);
    if (tx_len == 0) tx_kick();
}

int uart_getc(void)
{
    if (rx_tail == rx_head)
        return -1;
    uint8_t c = rx_buf[rx_tail];
    rx_tail = (uint16_t)((rx_tail + 1U) % RX_SIZE);
    return c;
}

void uart_write(const char *s, size_t n)
{
    while (n--) {
        uint16_t next = (uint16_t)((tx_head + 1U) % TX_SIZE);
        while (next == tx_tail) { }               /* full: wait for the ISR */
        tx_buf[tx_head] = (uint8_t)*s++;
        HAL_NVIC_DisableIRQ(USART3_IRQn);
        tx_head = next;
        tx_kick();
        HAL_NVIC_EnableIRQ(USART3_IRQn);
    }
}

void uart_puts(const char *s)
{
    size_t n = 0;
    while (s[n]) n++;
    uart_write(s, n);
}

bool uart_tx_idle(void)
{
    return tx_head == tx_tail && tx_len == 0 && __HAL_UART_GET_FLAG(&huart3, UART_FLAG_TC);
}
