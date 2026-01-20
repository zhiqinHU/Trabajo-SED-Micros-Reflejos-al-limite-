/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    : main.c
  * @brief   : Reaction game – survival + difficulty ramp + scoring + LCD1602
  ******************************************************************************
  */
/* USER CODE END Header */

/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include <stdint.h>

/* ==========================
   1) 配置宏
   ========================== */
#define TEST_MODE  0   // 1=硬件测试，0=正式游戏

/* LED 极性：0=高电平亮，1=低电平亮 */
#define P1_TLED_ACTIVE_LOW   0   // PD12
#define P2_TLED_ACTIVE_LOW   0   // PD13
#define P1_LOSE_ACTIVE_LOW   0   // PD14
#define P2_LOSE_ACTIVE_LOW   0   // PD15

/* 按钮：按下接 GND（内部上拉） */
#define BTN_PRESSED_IS_1     0

/* 消抖 */
#define DEBOUNCE_MS          15

/* --------------------------
   难度参数（可调）
   -------------------------- */
#define WAIT_MIN_START_MS    300
#define WAIT_RAND_START_MS   1500
#define ALLOWED_START_MS     1200

#define WAIT_MIN_DEC_MS      5
#define WAIT_RAND_DEC_MS     25
#define ALLOWED_DEC_MS       30

#define WAIT_MIN_FLOOR_MS    80
#define WAIT_RAND_FLOOR_MS   300
#define ALLOWED_FLOOR_MS     250

/* ==========================
   2) 硬件映射
   ========================== */
/* 板载 LED */
#define P1_TLED_PORT   GPIOD
#define P1_TLED_PIN    GPIO_PIN_12
#define P2_TLED_PORT   GPIOD
#define P2_TLED_PIN    GPIO_PIN_13
#define P1_LOSE_PORT   GPIOD
#define P1_LOSE_PIN    GPIO_PIN_14
#define P2_LOSE_PORT   GPIOD
#define P2_LOSE_PIN    GPIO_PIN_15

/* 按钮 */
#define P1_BTN_PORT    GPIOA
#define P1_BTN_PIN     GPIO_PIN_0
#define P2_BTN_PORT    GPIOB
#define P2_BTN_PIN     GPIO_PIN_0

/* ==========================
   3) LCD1602 (HD44780) 4-bit 映射（你指定的）
   ========================== */
/* RS=PA4, E=PA5, D4=PC1, D5=PC2, D6=PC3, D7=PC4 ; RW 接 GND */
#define LCD_RS_PORT   GPIOA
#define LCD_RS_PIN    GPIO_PIN_4

#define LCD_E_PORT    GPIOA
#define LCD_E_PIN     GPIO_PIN_5

#define LCD_D4_PORT   GPIOC
#define LCD_D4_PIN    GPIO_PIN_1

#define LCD_D5_PORT   GPIOC
#define LCD_D5_PIN    GPIO_PIN_2

#define LCD_D6_PORT   GPIOC
#define LCD_D6_PIN    GPIO_PIN_3

#define LCD_D7_PORT   GPIOC
#define LCD_D7_PIN    GPIO_PIN_4

/* ==========================
   4) 函数声明
   ========================== */
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
void Error_Handler(void);

/* ==========================
   5) 工具函数
   ========================== */
/* 计时 */
static uint32_t t0;
static void Timer_Start(void) { t0 = HAL_GetTick(); }
static uint32_t Timer_Elapsed(void) { return HAL_GetTick() - t0; }

/* 简单随机 */
static uint32_t lcg = 0x12345678;
static uint32_t Rand32(void)
{
  lcg = 1103515245u * lcg + 12345u;
  return lcg;
}

/* LED 控制 */
static void LED_Write(GPIO_TypeDef* port, uint16_t pin, uint8_t active_low, uint8_t on)
{
  HAL_GPIO_WritePin(
      port, pin,
      (active_low ? (on ? GPIO_PIN_RESET : GPIO_PIN_SET)
                  : (on ? GPIO_PIN_SET : GPIO_PIN_RESET)));
}

static void AllOff(void)
{
  LED_Write(P1_TLED_PORT, P1_TLED_PIN, P1_TLED_ACTIVE_LOW, 0);
  LED_Write(P2_TLED_PORT, P2_TLED_PIN, P2_TLED_ACTIVE_LOW, 0);
  LED_Write(P1_LOSE_PORT, P1_LOSE_PIN, P1_LOSE_ACTIVE_LOW, 0);
  LED_Write(P2_LOSE_PORT, P2_LOSE_PIN, P2_LOSE_ACTIVE_LOW, 0);
}

static void TargetLED_Show(uint8_t id)
{
  LED_Write(P1_TLED_PORT, P1_TLED_PIN, P1_TLED_ACTIVE_LOW, (id == 0));
  LED_Write(P2_TLED_PORT, P2_TLED_PIN, P2_TLED_ACTIVE_LOW, (id == 1));
}

static void LoseLED_Show(uint8_t loser)
{
  LED_Write(P1_LOSE_PORT, P1_LOSE_PIN, P1_LOSE_ACTIVE_LOW, (loser == 0));
  LED_Write(P2_LOSE_PORT, P2_LOSE_PIN, P2_LOSE_ACTIVE_LOW, (loser == 1));
}

/* ==========================
   6) 得分（A方案：累计不清零）
   ========================== */
static uint32_t score_p1 = 0;
static uint32_t score_p2 = 0;

/* ==========================
   7) LCD1602 驱动（4-bit）
   ========================== */
static void LCD_RS(uint8_t v){ HAL_GPIO_WritePin(LCD_RS_PORT, LCD_RS_PIN, v?GPIO_PIN_SET:GPIO_PIN_RESET); }
static void LCD_E(uint8_t v){  HAL_GPIO_WritePin(LCD_E_PORT,  LCD_E_PIN,  v?GPIO_PIN_SET:GPIO_PIN_RESET); }

static void LCD_SetData4(uint8_t nibble)
{
  HAL_GPIO_WritePin(LCD_D4_PORT, LCD_D4_PIN, (nibble & 0x01) ? GPIO_PIN_SET : GPIO_PIN_RESET);
  HAL_GPIO_WritePin(LCD_D5_PORT, LCD_D5_PIN, (nibble & 0x02) ? GPIO_PIN_SET : GPIO_PIN_RESET);
  HAL_GPIO_WritePin(LCD_D6_PORT, LCD_D6_PIN, (nibble & 0x04) ? GPIO_PIN_SET : GPIO_PIN_RESET);
  HAL_GPIO_WritePin(LCD_D7_PORT, LCD_D7_PIN, (nibble & 0x08) ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

static void LCD_PulseEnable(void)
{
  LCD_E(0);
  HAL_Delay(1);
  LCD_E(1);
  HAL_Delay(1);
  LCD_E(0);
  HAL_Delay(1);
}

static void LCD_Write4(uint8_t nibble)
{
  LCD_SetData4(nibble & 0x0F);
  LCD_PulseEnable();
}

static void LCD_Send(uint8_t rs, uint8_t data)
{
  LCD_RS(rs);
  LCD_Write4((uint8_t)(data >> 4));
  LCD_Write4((uint8_t)(data & 0x0F));
  HAL_Delay(2);
}

static void LCD_Cmd(uint8_t cmd){ LCD_Send(0, cmd); }
static void LCD_Data(uint8_t dat){ LCD_Send(1, dat); }

static void LCD_Clear(void)
{
  LCD_Cmd(0x01);
  HAL_Delay(3);
}

static void LCD_SetCursor(uint8_t row, uint8_t col)
{
  uint8_t addr = (row == 0) ? (uint8_t)(0x00 + col) : (uint8_t)(0x40 + col);
  LCD_Cmd((uint8_t)(0x80 | addr));
}

static void LCD_Print(const char *s)
{
  while(*s) LCD_Data((uint8_t)*s++);
}

/* 0..9999 简单整数打印（避免 sprintf） */
static void LCD_PrintU32(uint32_t v)
{
  char buf[11];
  int i = 0;
  if(v == 0){
    LCD_Data('0');
    return;
  }
  while(v > 0 && i < 10){
    buf[i++] = (char)('0' + (v % 10u));
    v /= 10u;
  }
  while(i--){
    LCD_Data((uint8_t)buf[i]);
  }
}

static void LCD_Init(void)
{
  HAL_Delay(50);

  LCD_RS(0);
  LCD_E(0);

  /* 进入 4-bit 模式 */
  LCD_Write4(0x03); HAL_Delay(5);
  LCD_Write4(0x03); HAL_Delay(5);
  LCD_Write4(0x03); HAL_Delay(2);
  LCD_Write4(0x02); HAL_Delay(2);

  LCD_Cmd(0x28);  // 4-bit, 2-line
  LCD_Cmd(0x0C);  // display on, cursor off
  LCD_Cmd(0x06);  // entry mode
  LCD_Clear();
}

/* 刷新比分显示：第1行比分，第2行赢家/Ready */
static void LCD_ShowScore(uint8_t last_winner_valid, uint8_t winner)
{
  LCD_SetCursor(0,0);
  LCD_Print("P1:");
  LCD_PrintU32(score_p1);
  LCD_Print("  P2:");
  LCD_PrintU32(score_p2);
  LCD_Print("    "); // 清残留

  LCD_SetCursor(1,0);
  if(last_winner_valid){
    LCD_Print("Winner: P");
    LCD_Data((winner==0)?'1':'2');
    LCD_Print("        ");
  }else{
    LCD_Print("Ready...        ");
  }
}

/* ==========================
   8) 按钮（消抖+上升沿）
   ========================== */
typedef struct {
  uint8_t  cur;
  uint8_t  last;
  uint8_t  rising;
  uint32_t t_edge;
} Btn_t;

static Btn_t b1 = {0}, b2 = {0};

static uint8_t ReadBtn(GPIO_TypeDef* port, uint16_t pin)
{
  GPIO_PinState s = HAL_GPIO_ReadPin(port, pin);
#if BTN_PRESSED_IS_1
  return (s == GPIO_PIN_SET);
#else
  return (s == GPIO_PIN_RESET);
#endif
}

static void Buttons_Update(void)
{
  uint32_t now = HAL_GetTick();

  b1.last = b1.cur;
  b1.cur  = ReadBtn(P1_BTN_PORT, P1_BTN_PIN);
  b1.rising = (b1.cur && !b1.last && (now - b1.t_edge) > DEBOUNCE_MS);
  if (b1.rising) b1.t_edge = now;

  b2.last = b2.cur;
  b2.cur  = ReadBtn(P2_BTN_PORT, P2_BTN_PIN);
  b2.rising = (b2.cur && !b2.last && (now - b2.t_edge) > DEBOUNCE_MS);
  if (b2.rising) b2.t_edge = now;
}

static int8_t FirstPress(void)
{
  if (b1.rising) return 0;
  if (b2.rising) return 1;
  return -1;
}

/* ==========================
   9) 生存模式 FSM + 难度递增 + 得分(A)
   ========================== */
typedef enum {
  ST_WAIT_RANDOM = 0,
  ST_WAIT_REACTION,
  ST_GAME_OVER
} State_t;

static State_t st;

/* 动态难度参数 */
static uint32_t wait_min_ms;
static uint32_t wait_rand_ms;
static uint32_t allowed_ms;

/* 记录连胜（可选） */
static uint32_t streak = 0;

static uint32_t wait_ms;
static uint8_t  target;

static void Difficulty_Reset(void)
{
  wait_min_ms  = WAIT_MIN_START_MS;
  wait_rand_ms = WAIT_RAND_START_MS;
  allowed_ms   = ALLOWED_START_MS;
  streak       = 0;
}

static void Difficulty_OnSuccess(void)
{
  streak++;

  if (wait_min_ms > WAIT_MIN_FLOOR_MS + WAIT_MIN_DEC_MS) wait_min_ms -= WAIT_MIN_DEC_MS;
  else wait_min_ms = WAIT_MIN_FLOOR_MS;

  if (wait_rand_ms > WAIT_RAND_FLOOR_MS + WAIT_RAND_DEC_MS) wait_rand_ms -= WAIT_RAND_DEC_MS;
  else wait_rand_ms = WAIT_RAND_FLOOR_MS;

  if (allowed_ms > ALLOWED_FLOOR_MS + ALLOWED_DEC_MS) allowed_ms -= ALLOWED_DEC_MS;
  else allowed_ms = ALLOWED_FLOOR_MS;
}

static void NewRound(void)
{
  AllOff();

  uint32_t r = Rand32();
  target = (uint8_t)((HAL_GetTick() ^ r) & 1u);

  wait_ms = wait_min_ms + (r % (wait_rand_ms ? wait_rand_ms : 1u));

  Timer_Start();
  st = ST_WAIT_RANDOM;
}

/* ✅ 输家已知 -> 胜者+1分；LCD 更新 */
static void GameOver(uint8_t loser)
{
  uint8_t winner = (uint8_t)(1u - loser);

  if(winner == 0) score_p1++;
  else            score_p2++;

  AllOff();
  LoseLED_Show(loser);
  st = ST_GAME_OVER;

  LCD_ShowScore(1, winner);
}

static void FSM_Tick(void)
{
  Buttons_Update();
  int8_t p = FirstPress();

  switch (st)
  {
    case ST_WAIT_RANDOM:
      if (p != -1)
      {
        GameOver((uint8_t)p);      // 提前按 -> 输
      }
      else if (Timer_Elapsed() >= wait_ms)
      {
        TargetLED_Show(target);
        Timer_Start();
        st = ST_WAIT_REACTION;
      }
      break;

    case ST_WAIT_REACTION:
      if (p != -1)
      {
        if ((uint8_t)p == target)
        {
          Difficulty_OnSuccess();  // 按对 -> 难度提升
          NewRound();
        }
        else
        {
          GameOver((uint8_t)p);    // 按错 -> 输
        }
      }
      else if (Timer_Elapsed() >= allowed_ms)
      {
        GameOver(target);          // 超时 -> 目标玩家输
      }
      break;

    case ST_GAME_OVER:
    default:
      if (p != -1)
      {
        Difficulty_Reset();
        NewRound();
      }
      break;
  }
}

/* ==========================
   10) 硬件测试
   ========================== */
static void HW_Test_Loop(void)
{
  while (1)
  {
    AllOff();
    LED_Write(P1_TLED_PORT, P1_TLED_PIN, P1_TLED_ACTIVE_LOW, 1); HAL_Delay(300);
    LED_Write(P2_TLED_PORT, P2_TLED_PIN, P2_TLED_ACTIVE_LOW, 1); HAL_Delay(300);
    LED_Write(P1_LOSE_PORT, P1_LOSE_PIN, P1_LOSE_ACTIVE_LOW, 1); HAL_Delay(300);
    LED_Write(P2_LOSE_PORT, P2_LOSE_PIN, P2_LOSE_ACTIVE_LOW, 1); HAL_Delay(300);
  }
}

/* ==========================
   11) main
   ========================== */
int main(void)
{
  HAL_Init();
  SystemClock_Config();
  MX_GPIO_Init();

  AllOff();

  LCD_Init();
  LCD_ShowScore(0, 0);

#if TEST_MODE
  HW_Test_Loop();
#else
  Difficulty_Reset();
  NewRound();
  while (1)
  {
    FSM_Tick();
    HAL_Delay(1);
  }
#endif
}

/* ==========================
   12) GPIO 初始化
   ========================== */
static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};

  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_GPIOD_CLK_ENABLE();
  __HAL_RCC_GPIOC_CLK_ENABLE();

  /* LEDs: PD12~PD15 输出 */
  GPIO_InitStruct.Pin   = GPIO_PIN_12 | GPIO_PIN_13 | GPIO_PIN_14 | GPIO_PIN_15;
  GPIO_InitStruct.Mode  = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull  = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOD, &GPIO_InitStruct);

  /* Buttons: PA0 / PB0 输入 */
  GPIO_InitStruct.Pin  = GPIO_PIN_0;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
#if BTN_PRESSED_IS_1
  GPIO_InitStruct.Pull = GPIO_PULLDOWN;
#else
  GPIO_InitStruct.Pull = GPIO_PULLUP;
#endif
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

  /* LCD RS/E: PA4, PA5 输出 */
  GPIO_InitStruct.Pin   = LCD_RS_PIN | LCD_E_PIN;
  GPIO_InitStruct.Mode  = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull  = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  /* LCD D4~D7: PC1~PC4 输出 */
  GPIO_InitStruct.Pin   = LCD_D4_PIN | LCD_D5_PIN | LCD_D6_PIN | LCD_D7_PIN;
  GPIO_InitStruct.Mode  = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull  = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);

  /* LCD 初始拉低 */
  HAL_GPIO_WritePin(GPIOA, LCD_RS_PIN | LCD_E_PIN, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(GPIOC, LCD_D4_PIN | LCD_D5_PIN | LCD_D6_PIN | LCD_D7_PIN, GPIO_PIN_RESET);
}

/* ==========================
   13) 时钟
   ========================== */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef o = {0};
  RCC_ClkInitTypeDef c = {0};

  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

  o.OscillatorType = RCC_OSCILLATORTYPE_HSI;
  o.HSIState       = RCC_HSI_ON;
  o.PLL.PLLState   = RCC_PLL_NONE;
  if (HAL_RCC_OscConfig(&o) != HAL_OK) Error_Handler();

  c.ClockType      = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK;
  c.SYSCLKSource   = RCC_SYSCLKSOURCE_HSI;
  c.AHBCLKDivider  = RCC_SYSCLK_DIV1;
  c.APB1CLKDivider = RCC_HCLK_DIV1;
  c.APB2CLKDivider = RCC_HCLK_DIV1;
  if (HAL_RCC_ClockConfig(&c, FLASH_LATENCY_0) != HAL_OK) Error_Handler();
}

void Error_Handler(void)
{
  while (1) { }
}
