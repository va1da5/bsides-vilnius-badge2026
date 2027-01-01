// Everything that touches the hardware: start-up, buttons, LEDs, IMU, frame timing.
// Pins, clocks, SPI and DMA setup come from the badge's own Core/ sources.
#include "badge.h"
#include "environ.h"
#include "gpdma.h"
#include "gpio.h"
#include "icache.h"
#include "imu.h"
#include "lcd.h"
#include "main.h"
#include "segment.h"
#include "spi.h"
#include <string.h>

#define FRAME_MS 20

// Defined in Core/Src/imu.c, but imu.h does not declare them.
HAL_StatusTypeDef IMU_SetReg(uint8_t reg, uint8_t data);
HAL_StatusTypeDef IMU_ReadReg(uint8_t reg, uint8_t *data, size_t len);

static imu_view_t imu = {.mode = 3}; // the first probe flips this to mode 0

static uint8_t newly_pressed; // collected by SysTick, so slow frames miss nothing

static void clocks_init(void);
static void imu_probe(void);
static void battery_init(void);

void badge_init(void) {
  HAL_Init();
  clocks_init();
  MX_GPIO_Init();
  MX_GPDMA1_Init();
  battery_init(); // before the cache is on: with it, reading the factory calibration is a HardFault
  MX_ICACHE_Init();
  MX_SPI1_Init();
  MX_SPI2_Init();
  MX_SPI3_Init();
  // The HAL then writes 4 bytes at a time; one by one, a 120 MHz CPU cannot keep up with 40 MHz.
  hspi3.Init.FifoThreshold = SPI_FIFO_THRESHOLD_04DATA;
  if (HAL_SPI_Init(&hspi3) != HAL_OK) Error_Handler();
  // The stock setup leaves the LCD pins at the slowest edges, too slow for 40 MHz.
  GPIOC->OSPEEDR |= GPIO_OSPEEDR_OSPEED10_1; // SCK
  GPIOB->OSPEEDR |= GPIO_OSPEEDR_OSPEED2_1;  // SDA
  GPIOA->OSPEEDR |= GPIO_OSPEEDR_OSPEED15_1; // CS
  MX_I2C2_Init();
  MX_I2C3_Init();
  // The badge has no pull-ups on the add-on port; without an add-on the bus would float and every access time out.
  GPIOC->PUPDR |= GPIO_PUPDR_PUPD9_0; // SDA
  GPIOA->PUPDR |= GPIO_PUPDR_PUPD8_0; // SCL
  lcd_init();
  imu_probe();
  newly_pressed = 0; // the pins read as pressed until MX_GPIO_Init has run
}

uint32_t badge_ms(void) { return HAL_GetTick(); }

uint8_t badge_buttons(void) {
  // MENU is wired active high (it doubles as BOOT0), the others active low.
  return (HAL_GPIO_ReadPin(BTN_MENU_GPIO_Port, BTN_MENU_Pin) == GPIO_PIN_SET) << 0 |
         (HAL_GPIO_ReadPin(BTN_1_GPIO_Port, BTN_1_Pin) == GPIO_PIN_RESET) << 1 |
         (HAL_GPIO_ReadPin(BTN_2_GPIO_Port, BTN_2_Pin) == GPIO_PIN_RESET) << 2 |
         (HAL_GPIO_ReadPin(BTN_3_GPIO_Port, BTN_3_Pin) == GPIO_PIN_RESET) << 3 |
         (HAL_GPIO_ReadPin(BTN_4_GPIO_Port, BTN_4_Pin) == GPIO_PIN_RESET) << 4;
}

static volatile uint8_t history[64]; // the buttons in each of the last ms, filled by SysTick

uint8_t badge_held_at(uint32_t ms) {
  uint8_t held = 0;
  for (int i = 0; i < 5; i++) held |= history[(ms - i) % 64];
  return held;
}

uint8_t badge_frame(void) {
  static uint32_t last;
  lcd_flush();
  while (HAL_GetTick() - last < FRAME_MS) __WFI(); // sleeps until the next SysTick, at most 1 ms
  last = HAL_GetTick();
  return __atomic_exchange_n(&newly_pressed, 0, __ATOMIC_RELAXED);
}

uint8_t badge_idle(uint32_t delay) {
  uint32_t start = HAL_GetTick();
  while (HAL_GetTick() - start < delay && !__atomic_load_n(&newly_pressed, __ATOMIC_RELAXED)) __WFI();
  return __atomic_exchange_n(&newly_pressed, 0, __ATOMIC_RELAXED);
}

// The backlight pin doubles as TIM3 channel 1. At 100 it is a plain output again, as the games and halt_blinking expect.
void badge_backlight(int percent) {
  GPIO_InitTypeDef pin = {.Pin = LCD_BLK_Pin, .Mode = percent < 100 ? GPIO_MODE_AF_PP : GPIO_MODE_OUTPUT_PP, .Alternate = GPIO_AF2_TIM3};
  __HAL_RCC_TIM3_CLK_ENABLE();
  TIM3->PSC = SystemCoreClock / 100000 - 1; // 100 steps at 1 kHz
  TIM3->ARR = 99;
  TIM3->CCR1 = percent;
  TIM3->CCMR1 = TIM_CCMR1_OC1M_2 | TIM_CCMR1_OC1M_1; // PWM mode 1
  TIM3->CCER = TIM_CCER_CC1E;
  TIM3->EGR = TIM_EGR_UG;
  TIM3->CR1 = percent < 100 ? TIM_CR1_CEN : 0;
  HAL_GPIO_Init(LCD_BLK_GPIO_Port, &pin);
}

void badge_leds(led_rgb_t leds[LED_COUNT]) { show_led(leds); }

// Tries SPI mode 0 (stock setting) and mode 3 in turn until the IMU identifies itself.
static void imu_probe(void) {
  imu_view_t *v = &imu;
  v->mode = v->mode ? 0 : 3;
  hspi2.Init.CLKPolarity = v->mode ? SPI_POLARITY_HIGH : SPI_POLARITY_LOW;
  hspi2.Init.CLKPhase = v->mode ? SPI_PHASE_2EDGE : SPI_PHASE_1EDGE;
  // Otherwise CS and SCK float between transfers.
  hspi2.Init.MasterKeepIOState = SPI_MASTER_KEEP_IO_STATE_ENABLE;
  if (HAL_SPI_Init(&hspi2) != HAL_OK) Error_Handler();
  v->id = 0;
  IMU_ReadReg(IMU_REG_WHO_AM_I, &v->id, 1);
  if (v->id != IMU_ID) return;
  IMU_SetReg(IMU_REG_CTRL3, IMU_BIT_BDU | IMU_BIT_IF_INC);
  IMU_SetReg(IMU_REG_CTRL6, 0x02); // gyro +-500 dps
  IMU_SetReg(IMU_REG_CTRL8, 0x00); // accelerometer +-2 g
  IMU_SetReg(IMU_REG_CTRL1, IMU_BITS_OP_MODE_XL_HIGH_PERF | IMU_BITS_ODR_XL__120HZ);
  IMU_SetReg(IMU_REG_CTRL2, IMU_BITS_OP_MODE_G_HIGH_PERF | IMU_BITS_ODR_G__120HZ);
}

const imu_view_t *badge_imu(void) {
  imu_view_t *v = &imu;
  static int16_t last[6];
  int16_t raw[6]; // gyro xyz, then accelerometer xyz
  IMU_ReadReg(IMU_REG_WHO_AM_I, &v->id, 1);
  if (v->id != IMU_ID || IMU_ReadReg(IMU_REG_OUTX_L_G, (uint8_t *)raw, sizeof raw) != HAL_OK) {
    v->pass = false;
    imu_probe();
    return v;
  }
  for (int i = 0; i < 3; i++) {
    v->gyr[i] = raw[i] * 35 / 2000;       // 17.5 mdps per LSB
    v->acc[i] = raw[i + 3] * 61 / 1000;   // 0.061 mg per LSB
  }
  // Sensor noise always moves some bits, so identical samples mean a stuck sensor.
  if (gravity_ok(v->acc) && memcmp(raw, last, sizeof raw)) v->pass = true;
  memcpy(last, raw, sizeof raw);
  return v;
}

// The IMU sits on the back, rotated: screen right is -Y and screen down is +X (measured on the badge).
bool badge_tilt(float *right, float *down) {
  const imu_view_t *v = badge_imu();
  if (v->id != IMU_ID) return false;
  *right = -v->acc[1] / 1000.0f;
  *down = v->acc[0] / 1000.0f;
  return true;
}

bool badge_air(int *temperature, int *humidity) {
  float t, h;
  if (GXHT30_Read_Data(&t, &h) != HAL_OK) {
    MX_I2C2_Init(); // frees a stuck controller for the next try
    return false;
  }
  *temperature = lroundf(t * 10);
  *humidity = lroundf(h * 10);
  return true;
}

// Sets the HT16K33A up every time, so the add-on can be plugged in at any moment.
// Not the stock segment_show(): that one uses DMA and waits forever if the bus hangs.
bool badge_addon_text(const char text[SEGM_COUNT]) {
  uint8_t data[1 + 2 * SEGM_COUNT] = {0}; // RAM address 0, then the digits, the last one first
  for (int i = 0; i < SEGM_COUNT; i++) {
    uint16_t segments = segm_font[(text[SEGM_COUNT - 1 - i] & 0x7F) - ' '];
    data[1 + 2 * i] = segments;
    data[2 + 2 * i] = segments >> 8;
  }
  if (segment_init() == HAL_OK && HAL_I2C_Master_Transmit(&hi2c3, 0x70 << 1, data, sizeof data, 10) == HAL_OK) return true;
  MX_I2C3_Init(); // frees a stuck controller for the next try
  return false;
}

int badge_addon_scan(uint8_t found[], int max) {
  int count = 0;
  for (int address = 0x08; address < 0x78 && count < max; address++)
    if (HAL_I2C_IsDeviceReady(&hi2c3, address << 1, 1, 2) == HAL_OK) found[count++] = address;
  return count;
}

static ADC_HandleTypeDef adc = {.Instance = ADC1, .Init = {
  .ClockPrescaler = ADC_CLOCK_ASYNC_DIV1, .Resolution = ADC_RESOLUTION_12B, .DataAlign = ADC_DATAALIGN_RIGHT,
  .ScanConvMode = ADC_SCAN_DISABLE, .EOCSelection = ADC_EOC_SINGLE_CONV, .NbrOfConversion = 1,
  .ExternalTrigConv = ADC_SOFTWARE_START, .ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_NONE,
  .SamplingMode = ADC_SAMPLING_MODE_NORMAL, .Overrun = ADC_OVR_DATA_PRESERVED}};
static uint32_t vref_cal; // the internal reference as measured in the factory at 3.3 V
static bool adc_ok;

// Not the stock adc.c: that one needs DMA and samples too briefly for the internal reference.
static void battery_init(void) {
  GPIO_InitTypeDef gauge = {.Pin = BATTERY_GAUGE_Pin, .Mode = GPIO_MODE_ANALOG};
  GPIO_InitTypeDef charge = {.Pin = BATTERY_CHARGE_Pin, .Mode = GPIO_MODE_INPUT, .Pull = GPIO_PULLUP};
  vref_cal = *VREFINT_CAL_ADDR;
  __HAL_RCC_ADC_CLK_ENABLE();
  HAL_GPIO_Init(BATTERY_GAUGE_GPIO_Port, &gauge);
  HAL_GPIO_Init(BATTERY_CHARGE_GPIO_Port, &charge);
  adc_ok = HAL_ADC_Init(&adc) == HAL_OK && HAL_ADCEx_Calibration_Start(&adc, ADC_SINGLE_ENDED) == HAL_OK;
}

static uint32_t adc_read(uint32_t channel) {
  ADC_ChannelConfTypeDef config = {.Channel = channel, .Rank = ADC_REGULAR_RANK_1, .SamplingTime = ADC_SAMPLETIME_640CYCLES_5, // 20 us
                                   .SingleDiff = ADC_SINGLE_ENDED, .OffsetNumber = ADC_OFFSET_NONE};
  uint32_t value = 0;
  if (HAL_ADC_ConfigChannel(&adc, &config) == HAL_OK && HAL_ADC_Start(&adc) == HAL_OK && HAL_ADC_PollForConversion(&adc, 2) == HAL_OK)
    value = HAL_ADC_GetValue(&adc);
  HAL_ADC_Stop(&adc);
  return value;
}

// The divider (10k over 33k) is always on: MX_GPIO_Init leaves GAUGE_DISABLED low. It draws 0.1 mA.
int badge_battery(bool *charging) {
  *charging = HAL_GPIO_ReadPin(BATTERY_CHARGE_GPIO_Port, BATTERY_CHARGE_Pin) == GPIO_PIN_RESET;
  uint32_t ref = adc_ok ? adc_read(ADC_CHANNEL_VREFINT) : 0;
  if (!ref) return 0;
  uint32_t supply = vref_cal * VREFINT_CAL_VREF / ref; // sags below 3.3 V when the battery is low
  return supply * adc_read(ADC_CHANNEL_9) / 4095 * 43 / 33;
}

// Far behind the firmware, so `make flash` leaves it alone.
#define SAVE_ADDRESS (FLASH_BASE + 0x1FC000)

const uint32_t *badge_flash(void) { return (const uint32_t *)SAVE_ADDRESS; }

bool badge_flash_write(int slot, const uint32_t words[4]) {
  HAL_ICACHE_Disable(); // it must not sit between the CPU and flash writes, nor keep old contents
  HAL_FLASH_Unlock();
  bool ok = HAL_FLASH_Program(FLASH_TYPEPROGRAM_QUADWORD, SAVE_ADDRESS + slot * 16, (uint32_t)words) == HAL_OK;
  HAL_FLASH_Lock();
  HAL_ICACHE_Enable();
  return ok;
}

bool badge_flash_erase(int sector) {
  FLASH_EraseInitTypeDef erase = {.TypeErase = FLASH_TYPEERASE_SECTORS, .Banks = FLASH_BANK_2, .Sector = 126 + sector, .NbSectors = 1};
  uint32_t failed;
  HAL_ICACHE_Disable();
  HAL_FLASH_Unlock();
  bool ok = HAL_FLASHEx_Erase(&erase, &failed) == HAL_OK;
  HAL_FLASH_Lock();
  HAL_ICACHE_Enable();
  return ok;
}

// Reading a record cut short by a power loss raises this. Without a handler the badge would hang.
void NMI_Handler(void) { HAL_FLASHEx_ECCD_IRQHandler(); }

// Halts, blinking the backlight so a failure is visible even without the LCD.
static void halt_blinking(int delay) {
  __disable_irq();
  badge_backlight(100);
  while (1) {
    HAL_GPIO_TogglePin(LCD_BLK_GPIO_Port, LCD_BLK_Pin);
    for (volatile int i = 0; i < delay; i++) {}
  }
}

void Error_Handler(void) { halt_blinking(7500000); }    // slow: a peripheral failed
void HardFault_Handler(void) { halt_blinking(940000); } // fast: the code crashed
void SysTick_Handler(void) {
  static uint8_t before;
  HAL_IncTick();
  uint8_t down = history[HAL_GetTick() % 64] = badge_buttons();
  if (HAL_GetTick() % 20) return; // polling this slowly also debounces the buttons
  __atomic_fetch_or(&newly_pressed, down & ~before, __ATOMIC_RELAXED);
  before = down;
}
void SPI1_IRQHandler(void) { HAL_SPI_IRQHandler(&hspi1); }
void GPDMA1_Channel1_IRQHandler(void) { HAL_DMA_IRQHandler(hspi1.hdmatx); }

// MX_GPIO_Init enables these interrupts; buttons are polled, so only acknowledge them.
void EXTI0_IRQHandler(void) { HAL_GPIO_EXTI_IRQHandler(IMU_INT1_Pin); }
void EXTI2_IRQHandler(void) { HAL_GPIO_EXTI_IRQHandler(IMU_INT2_Pin); }
void EXTI6_IRQHandler(void) { HAL_GPIO_EXTI_IRQHandler(BTN_MENU_Pin); }
void EXTI7_IRQHandler(void) { HAL_GPIO_EXTI_IRQHandler(BTN_2_Pin); }
void EXTI8_IRQHandler(void) { HAL_GPIO_EXTI_IRQHandler(BTN_1_Pin); }
void EXTI14_IRQHandler(void) { HAL_GPIO_EXTI_IRQHandler(BTN_4_Pin); }
void EXTI15_IRQHandler(void) { HAL_GPIO_EXTI_IRQHandler(BTN_3_Pin); }

// Copied from Core/Src/main.c, but runs the CPU from PLL1 at 120 MHz instead of 64 and the LCD at 40 MHz instead of 20.
static void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};
  RCC_CRSInitTypeDef RCC_CRSInitStruct = {0};

  /** Configure the main internal regulator output voltage
  */
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE2);

  while(!__HAL_PWR_GET_FLAG(PWR_FLAG_VOSRDY)) {}

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI48|RCC_OSCILLATORTYPE_HSI
                              |RCC_OSCILLATORTYPE_CSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSIDiv = RCC_HSI_DIV1;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.HSI48State = RCC_HSI48_ON;
  RCC_OscInitStruct.CSIState = RCC_CSI_ON;
  RCC_OscInitStruct.CSICalibrationValue = RCC_CSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLL1_SOURCE_CSI;
  RCC_OscInitStruct.PLL.PLLM = 1;
  RCC_OscInitStruct.PLL.PLLN = 120; // 4 MHz * 120 = 480 MHz
  RCC_OscInitStruct.PLL.PLLP = 4;   // CPU 120 MHz; 2 gives 240, which also needs VOLTAGE_SCALE0, FLASH_LATENCY_5 and FLASH_PROGRAMMING_DELAY_2
  RCC_OscInitStruct.PLL.PLLQ = 6;   // SPI3 80 MHz, halved for the LCD; 12 gives the stock 20 MHz if the picture is corrupted
  RCC_OscInitStruct.PLL.PLLR = 2;
  RCC_OscInitStruct.PLL.PLLRGE = RCC_PLL1_VCIRANGE_2;
  RCC_OscInitStruct.PLL.PLLVCOSEL = RCC_PLL1_VCORANGE_WIDE;
  RCC_OscInitStruct.PLL.PLLFRACN = 0;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2
                              |RCC_CLOCKTYPE_PCLK3;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;
  RCC_ClkInitStruct.APB3CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_4) != HAL_OK)
  {
    Error_Handler();
  }

  /** Enable the CRS APB clock
  */
  __HAL_RCC_CRS_CLK_ENABLE();

  /** Configures CRS
  */
  RCC_CRSInitStruct.Prescaler = RCC_CRS_SYNC_DIV1;
  RCC_CRSInitStruct.Source = RCC_CRS_SYNC_SOURCE_USB;
  RCC_CRSInitStruct.Polarity = RCC_CRS_SYNC_POLARITY_RISING;
  RCC_CRSInitStruct.ReloadValue = __HAL_RCC_CRS_RELOADVALUE_CALCULATE(48000000,1000);
  RCC_CRSInitStruct.ErrorLimitValue = 34;
  RCC_CRSInitStruct.HSI48CalibrationValue = 32;

  HAL_RCCEx_CRSConfig(&RCC_CRSInitStruct);

  /** Configure the programming delay
  */
  __HAL_FLASH_SET_PROGRAM_DELAY(FLASH_PROGRAMMING_DELAY_1);
}

static void PeriphCommonClock_Config(void)
{
  RCC_PeriphCLKInitTypeDef PeriphClkInitStruct = {0};

  /** Initializes the peripherals clock
  */
  PeriphClkInitStruct.PeriphClockSelection = RCC_PERIPHCLK_ADCDAC|RCC_PERIPHCLK_I2C2
                              |RCC_PERIPHCLK_I2C3|RCC_PERIPHCLK_SPI1
                              |RCC_PERIPHCLK_SPI2|RCC_PERIPHCLK_SPI6;
  PeriphClkInitStruct.PLL2.PLL2Source = RCC_PLL2_SOURCE_CSI;
  PeriphClkInitStruct.PLL2.PLL2M = 1;
  PeriphClkInitStruct.PLL2.PLL2N = 32;
  PeriphClkInitStruct.PLL2.PLL2P = 4;
  PeriphClkInitStruct.PLL2.PLL2Q = 4;
  PeriphClkInitStruct.PLL2.PLL2R = 4;
  PeriphClkInitStruct.PLL2.PLL2RGE = RCC_PLL2_VCIRANGE_2;
  PeriphClkInitStruct.PLL2.PLL2VCOSEL = RCC_PLL2_VCORANGE_WIDE;
  PeriphClkInitStruct.PLL2.PLL2FRACN = 0;
  PeriphClkInitStruct.PLL2.PLL2ClockOut = RCC_PLL2_DIVP|RCC_PLL2_DIVQ
                              |RCC_PLL2_DIVR;
  PeriphClkInitStruct.PLL3.PLL3Source = RCC_PLL3_SOURCE_CSI;
  PeriphClkInitStruct.PLL3.PLL3M = 1;
  PeriphClkInitStruct.PLL3.PLL3N = 64;
  PeriphClkInitStruct.PLL3.PLL3P = 8;
  PeriphClkInitStruct.PLL3.PLL3Q = 8;
  PeriphClkInitStruct.PLL3.PLL3R = 8;
  PeriphClkInitStruct.PLL3.PLL3RGE = RCC_PLL3_VCIRANGE_0;
  PeriphClkInitStruct.PLL3.PLL3VCOSEL = RCC_PLL3_VCORANGE_MEDIUM;
  PeriphClkInitStruct.PLL3.PLL3FRACN = 0;
  PeriphClkInitStruct.PLL3.PLL3ClockOut = RCC_PLL3_DIVR;
  PeriphClkInitStruct.I2c2ClockSelection = RCC_I2C2CLKSOURCE_PLL3R;
  PeriphClkInitStruct.I2c3ClockSelection = RCC_I2C3CLKSOURCE_PLL3R;
  PeriphClkInitStruct.AdcDacClockSelection = RCC_ADCDACCLKSOURCE_PLL2R;
  PeriphClkInitStruct.Spi1ClockSelection = RCC_SPI1CLKSOURCE_PLL2P;
  PeriphClkInitStruct.Spi2ClockSelection = RCC_SPI2CLKSOURCE_PLL2P;
  PeriphClkInitStruct.Spi6ClockSelection = RCC_SPI6CLKSOURCE_PLL2Q;
  if (HAL_RCCEx_PeriphCLKConfig(&PeriphClkInitStruct) != HAL_OK)
  {
    Error_Handler();
  }
}

static void clocks_init(void) {
  SystemClock_Config();
  PeriphCommonClock_Config();
}
