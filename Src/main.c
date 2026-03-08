#include "stm32f446xx.h"
#include <stdint.h>

#define DAC_OFFSET      1241U
#define DAC_AMPLITUDE   1241U

static void clock_init_40mhz(void);
static void gpio_init(void);
static void dac_init(void);
static void adc1_init(void);
static uint16_t adc1_read(void);
static void usart2_init(void);
static void usart2_send_char(char c);
static void usart2_send_string(const char *s);
static void usart2_send_u16(uint16_t value);
static void tim2_init(void);
static void tim3_init(void);
static uint16_t pseudo_sine(uint8_t phase);

volatile uint8_t phase = 0;
volatile uint16_t adc_value = 0;

int main(void)
{
    SCB->CPACR |= (3UL << 20) | (3UL << 22);

    clock_init_40mhz();
    gpio_init();
    dac_init();
    adc1_init();
    usart2_init();
    tim2_init();
    tim3_init();

    usart2_send_string("LAB4 START\r\n");

    while (1)
    {
    }
}

static void clock_init_40mhz(void)
{
    RCC->CR |= RCC_CR_HSEON;
    while (!(RCC->CR & RCC_CR_HSERDY));

    RCC->CR &= ~RCC_CR_PLLON;
    while (RCC->CR & RCC_CR_PLLRDY);

    RCC->PLLCFGR = 0;
    RCC->PLLCFGR |= (4 << RCC_PLLCFGR_PLLM_Pos);
    RCC->PLLCFGR |= (80 << RCC_PLLCFGR_PLLN_Pos);
    RCC->PLLCFGR |= (1 << RCC_PLLCFGR_PLLP_Pos);
    RCC->PLLCFGR |= RCC_PLLCFGR_PLLSRC_HSE;

    FLASH->ACR = FLASH_ACR_ICEN | FLASH_ACR_DCEN | FLASH_ACR_LATENCY_1WS;

    RCC->CR |= RCC_CR_PLLON;
    while (!(RCC->CR & RCC_CR_PLLRDY));

    RCC->CFGR |= RCC_CFGR_SW_PLL;
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL);
}

static void gpio_init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;

    // PA5 → analog (DAC + ADC)
    GPIOA->MODER |= (3 << (5 * 2));
    GPIOA->PUPDR &= ~(3 << (5 * 2));

    // USART2 PA2 TX PA3 RX
    GPIOA->MODER &= ~(3 << (2 * 2));
    GPIOA->MODER &= ~(3 << (3 * 2));

    GPIOA->MODER |= (2 << (2 * 2));
    GPIOA->MODER |= (2 << (3 * 2));

    GPIOA->AFR[0] |= (7 << (2 * 4));
    GPIOA->AFR[0] |= (7 << (3 * 4));
}

static void dac_init(void)
{
    RCC->APB1ENR |= RCC_APB1ENR_DACEN;

    DAC->CR |= DAC_CR_EN2;

    DAC->DHR12R2 = DAC_OFFSET;
}

static void adc1_init(void)
{
    RCC->APB2ENR |= RCC_APB2ENR_ADC1EN;

    ADC1->SQR1 = 0;

    ADC1->SQR3 = 5;

    ADC1->SMPR2 |= (7 << (5 * 3));

    ADC1->CR2 |= ADC_CR2_ADON;
}

static uint16_t adc1_read(void)
{
    ADC1->CR2 |= ADC_CR2_SWSTART;

    while (!(ADC1->SR & ADC_SR_EOC));

    return ADC1->DR;
}

static void usart2_init(void)
{
    RCC->APB1ENR |= RCC_APB1ENR_USART2EN;

    USART2->BRR = 0x28;

    USART2->CR1 |= USART_CR1_TE;
    USART2->CR1 |= USART_CR1_RE;
    USART2->CR1 |= USART_CR1_UE;
}

static void usart2_send_char(char c)
{
    while (!(USART2->SR & USART_SR_TXE));

    USART2->DR = c;
}

static void usart2_send_string(const char *s)
{
    while (*s)
    {
        usart2_send_char(*s++);
    }
}

static void usart2_send_u16(uint16_t value)
{
    char buf[6];
    int i = 0;

    if (value == 0)
    {
        usart2_send_char('0');
        return;
    }

    while (value > 0)
    {
        buf[i++] = '0' + (value % 10);
        value /= 10;
    }

    while (i--)
    {
        usart2_send_char(buf[i]);
    }
}

static void tim2_init(void)
{
    RCC->APB1ENR |= RCC_APB1ENR_TIM2EN;

    TIM2->PSC = 399;
    TIM2->ARR = 38;

    TIM2->DIER |= TIM_DIER_UIE;
    TIM2->CR1 |= TIM_CR1_CEN;

    NVIC_EnableIRQ(TIM2_IRQn);
}

static void tim3_init(void)
{
    RCC->APB1ENR |= RCC_APB1ENR_TIM3EN;

    TIM3->PSC = 3999;
    TIM3->ARR = 9;

    TIM3->DIER |= TIM_DIER_UIE;
    TIM3->CR1 |= TIM_CR1_CEN;

    NVIC_EnableIRQ(TIM3_IRQn);
}

static uint16_t pseudo_sine(uint8_t p)
{
    float x;
    float y;
    float abs_y;
    float value;

    x = ((float)p * 6.2831853f / 256.0f) - 3.1415926f;

    y = 1.27323954f * x - 0.405284735f * x * ((x < 0) ? -x : x);

    abs_y = (y < 0) ? -y : y;

    y = 0.225f * (y * abs_y - y) + y;

    value = DAC_OFFSET + DAC_AMPLITUDE * y;

    if (value < 0)
        value = 0;

    if (value > 4095)
        value = 4095;

    return (uint16_t)value;
}

void TIM2_IRQHandler(void)
{
    if (TIM2->SR & TIM_SR_UIF)
    {
        TIM2->SR &= ~TIM_SR_UIF;

        DAC->DHR12R2 = pseudo_sine(phase);

        phase++;
    }
}

void TIM3_IRQHandler(void)
{
    if (TIM3->SR & TIM_SR_UIF)
    {
        TIM3->SR &= ~TIM_SR_UIF;

        adc_value = adc1_read();

        usart2_send_u16(adc_value);

        usart2_send_string("\r\n");
    }
}