/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body (Chronometer with button PF5, LED PF10,
  *                   and Mongoose webserver)
  ******************************************************************************
  */
/* USER CODE END Header */

#include "main.h"
#include "string.h"
#include "cmsis_os.h"
#include "mongoose_glue.h"

/* --- Globale variabler og RTOS oppsett --- */
ETH_HandleTypeDef heth;        // Ethernet driver instance
RNG_HandleTypeDef hrng;        // Random Number Generator for Mongoose security
UART_HandleTypeDef huart3;     // UART for serial terminal output
osThreadId_t defaultTaskHandle; // FreeRTOS task handle

// FreeRTOS task configuration
const osThreadAttr_t defaultTask_attributes = {
  .name = "defaultTask",        // Task name for debugging
  .stack_size = 2048 * 4,       // 8KB stack for Mongoose + chronometer
  .priority = (osPriority_t) osPriorityNormal, // Standard priority
};

/* USER CODE BEGIN PV */
volatile uint8_t btnPressed = 0;    // Button flag set by IRQ, read by main task
volatile uint32_t lastIrqTime = 0;  // Timestamp for button debounce (200ms)
uint8_t state = 0;                  // Chronometer state: 0=stopped, 1=counting
uint32_t startTime = 0;             // Timestamp when chronometer started
/* USER CODE END PV */

/* --- Funksjonsdeklarasjoner --- */
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_ETH_Init(void);
static void MX_RNG_Init(void);
static void MX_USART3_UART_Init(void);
void StartDefaultTask(void *argument);

/* USER CODE BEGIN 0 */
// Random number generator for Mongoose TLS/security
bool mg_random(void *buf, size_t len) {
  for (size_t n = 0; n < len; n += sizeof(uint32_t)) {
    uint32_t r;
    HAL_RNG_GenerateRandomNumber(&hrng, &r); // Hardware RNG
    memcpy((char *) buf + n, &r, n + sizeof(r) > len ? len - n : sizeof(r));
  }
  return true;
}

// Redirect printf to UART3 (serial terminal)
int _write(int fd, unsigned char *buf, int len) {
  if (fd == 1 || fd == 2) HAL_UART_Transmit(&huart3, buf, len, 999); // stdout/stderr
  return len;
}

/* --- HTTP handler for Mongoose webserver --- */
static void web_handler(struct mg_connection *c, int ev, void *ev_data) {
  if (ev == MG_EV_HTTP_MSG) {
    struct mg_http_message *hm = (struct mg_http_message *) ev_data;

    // /status endpoint returns JSON with current chronometer data
    if (strncmp(hm->uri.buf, "/status", hm->uri.len) == 0 && hm->uri.len == strlen("/status")) {
      char body[64];
      sprintf(body, "{\"state\":%d,\"elapsed\":%lu}", state, HAL_GetTick() - startTime);
      mg_http_reply(c, 200, "Content-Type: application/json\r\n", "%s", body);
    }
    // Root path serves HTML page with auto-updating JavaScript
    else {
      mg_http_reply(c, 200, "Content-Type: text/html\r\n",
        "<!DOCTYPE html><html><head><meta charset='utf-8'/>"
        "<title>Chronometer</title>"
        "</head><body>"
        "<h2>Chronometer status</h2>"
        "<p>State and elapsed time oppdateres automatisk.</p>"
        "<script>"
        "async function load(){"
        "let r=await fetch('/status');"           // Fetch JSON data
        "let j=await r.json();"                   // Parse response
        "document.body.innerHTML="                // Update page
        "'<h2>Chronometer status</h2>' +"
        "'<p>State: ' + j.state + '</p>' +"       // Show state (0/1)
        "'<p>Elapsed: ' + j.elapsed + ' ms</p>';}" // Show elapsed time
        "load(); setInterval(load,60000);"        // Auto-update every 60s
        "</script>"
        "</body></html>");
    }
  }
}
/* USER CODE END 0 */

/* --- Main program --- */
int main(void)
{
  HAL_Init();                    // Initialize HAL library
  SystemClock_Config();          // Configure 216MHz system clock

  // Initialize all peripherals
  MX_GPIO_Init();                // Button (PF5) and LED (PF10)
  MX_ETH_Init();                 // Ethernet for network connectivity
  MX_RNG_Init();                 // Random generator for Mongoose
  MX_USART3_UART_Init();         // Serial communication (115200 baud)

  // Start FreeRTOS scheduler
  osKernelInitialize();
  defaultTaskHandle = osThreadNew(StartDefaultTask, NULL, &defaultTask_attributes);
  osKernelStart();               // Start multitasking

  while (1) {}                   // RTOS takes over - never reaches here
}

/* --- System clock configuration (216 MHz) --- */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

  // Configure HSE oscillator and PLL for high-speed operation
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLM = 8;
  RCC_OscInitStruct.PLL.PLLN = 432;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
  RCC_OscInitStruct.PLL.PLLQ = 9;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK) Error_Handler();

  if (HAL_PWREx_EnableOverDrive() != HAL_OK) Error_Handler();

  // Distribute clocks to different bus domains
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK|
                                RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;   // HCLK = 216 MHz
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV4;    // PCLK1 = 54 MHz
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV2;    // PCLK2 = 108 MHz
  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_7) != HAL_OK) Error_Handler();
}

/* --- Ethernet initialization for network communication --- */
static void MX_ETH_Init(void)
{
  static uint8_t MACAddr[6];
  heth.Instance = ETH;
  // Static MAC address (in production would use chip unique ID)
  MACAddr[0] = 0x00; MACAddr[1] = 0x80; MACAddr[2] = 0xE1;
  MACAddr[3] = 0x00; MACAddr[4] = 0x00; MACAddr[5] = 0x00;
  heth.Init.MACAddr = &MACAddr[0];
  heth.Init.MediaInterface = HAL_ETH_RMII_MODE;
  if (HAL_ETH_Init(&heth) != HAL_OK) Error_Handler();
}

/* --- Random Number Generator for network security --- */
static void MX_RNG_Init(void)
{
  hrng.Instance = RNG;
  if (HAL_RNG_Init(&hrng) != HAL_OK) Error_Handler();
}

/* --- UART3 initialization for serial terminal (115200 8N1) --- */
static void MX_USART3_UART_Init(void)
{
  huart3.Instance = USART3;
  huart3.Init.BaudRate = 115200;
  huart3.Init.WordLength = UART_WORDLENGTH_8B;
  huart3.Init.StopBits = UART_STOPBITS_1;
  huart3.Init.Parity = UART_PARITY_NONE;
  huart3.Init.Mode = UART_MODE_TX_RX;
  huart3.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart3.Init.OverSampling = UART_OVERSAMPLING_16;
  if (HAL_UART_Init(&huart3) != HAL_OK) Error_Handler();
}

/* --- GPIO configuration for LED (PF10) and button (PF5) --- */
static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};

  __HAL_RCC_GPIOF_CLK_ENABLE();  // Enable clock for GPIO Port F

  // LED on PF10 - output for visual feedback
  HAL_GPIO_WritePin(GPIOF, GPIO_PIN_10, GPIO_PIN_RESET); // Start with LED off
  GPIO_InitStruct.Pin = GPIO_PIN_10;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;    // Push-pull output
  GPIO_InitStruct.Pull = GPIO_NOPULL;            // No pull-up/pull-down
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;   // Low speed sufficient for LED
  HAL_GPIO_Init(GPIOF, &GPIO_InitStruct);

  // Button on PF5 - interrupt input with pull-down
  GPIO_InitStruct.Pin = GPIO_PIN_5;
  GPIO_InitStruct.Mode = GPIO_MODE_IT_RISING;    // Interrupt on rising edge
  GPIO_InitStruct.Pull = GPIO_PULLDOWN;          // Pull-down to ground
  HAL_GPIO_Init(GPIOF, &GPIO_InitStruct);

  // Configure NVIC for button interrupts (EXTI line 5-9)
  HAL_NVIC_SetPriority(EXTI9_5_IRQn, 6, 0);  // Low priority for button
  HAL_NVIC_EnableIRQ(EXTI9_5_IRQn);          // Enable interrupt
}

/* --- IRQ Callback - executed automatically when button pressed --- */
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
  if (GPIO_Pin == GPIO_PIN_5) {
    uint32_t now = HAL_GetTick(); // Read current time in milliseconds

    // Debounce: ignore presses within 200ms of previous press
    if (now - lastIrqTime > 200) {
      btnPressed = 1;          // Set flag for main task
      lastIrqTime = now;       // Update timestamp for next debounce check
    }
  }
}

/* --- Main FreeRTOS task - chronometer logic and webserver --- */
void StartDefaultTask(void *argument)
{
  /* USER CODE BEGIN StartDefaultTask */
  char msg[64];
  struct mg_mgr mgr;              // Mongoose network manager
  mg_mgr_init(&mgr);              // Initialize Mongoose

  // Start HTTP server listening on all interfaces
  mg_http_listen(&mgr, "http://0.0.0.0", web_handler, &mgr);

  for (;;) {  // Infinite loop - main task logic
    // Check if button was pressed (flag set by IRQ)
    if (btnPressed) {
      btnPressed = 0;  // Reset flag for next press

      if (state == 0) {
        // Start chronometer
        state = 1;
        startTime = HAL_GetTick();  // Store start timestamp
        HAL_GPIO_WritePin(GPIOF, GPIO_PIN_10, GPIO_PIN_SET); // LED ON
        sprintf(msg, "Counting... Press button to stop\r\n");
        HAL_UART_Transmit(&huart3, (uint8_t*)msg, strlen(msg), HAL_MAX_DELAY);
      } else {
        // Stop chronometer
        state = 0;
        uint32_t elapsed = HAL_GetTick() - startTime; // Calculate elapsed time
        HAL_GPIO_WritePin(GPIOF, GPIO_PIN_10, GPIO_PIN_RESET); // LED OFF
        sprintf(msg, "Elapsed time: %lu ms\r\nPress button to start\r\n", elapsed);
        HAL_UART_Transmit(&huart3, (uint8_t*)msg, strlen(msg), HAL_MAX_DELAY);
      }
    }

    // --- Continuous time display while chronometer is running ---
    if (state == 1) {
      uint32_t elapsed = HAL_GetTick() - startTime;
      sprintf(msg, "Time: %lu ms\r\n", elapsed);
      HAL_UART_Transmit(&huart3, (uint8_t*)msg, strlen(msg), HAL_MAX_DELAY);
      osDelay(10);                 // Update every 10ms during counting
    } else {
      osDelay(50);                 // Lower activity when stopped
    }

    mg_mgr_poll(&mgr, 100);        // Handle network events (webserver)
  }
  /* USER CODE END StartDefaultTask */
}

/* --- System timer callback - updates system time every 1ms --- */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
  if (htim->Instance == TIM6) HAL_IncTick();  // Increment system time by 1ms
}

/* --- Error handler - stops system on critical errors --- */
void Error_Handler(void)
{
  __disable_irq();  // Disable all interrupts
  while (1) {}      // Infinite loop - system locked
}
