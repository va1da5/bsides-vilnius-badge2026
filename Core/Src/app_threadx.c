/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    app_threadx.c
  * @author  MCD Application Team
  * @brief   ThreadX applicative file
  ******************************************************************************
    * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */

/* Includes ------------------------------------------------------------------*/
#include "app_threadx.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "main.h"
#include "lvgl.h"
#include "lv_port_disp.h"
#include "imu.h"
#include "sao.h"
#include "segment.h"
#include "environ.h"
#include "led.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define LCD_THREAD_STACK_SIZE 7*1024
#define SAO_THREAD_STACK_SIZE 1024
#define ENVIRON_THREAD_STACK_SIZE 1024
#define LED_THREAD_STACK_SIZE 1024
#define BUTTON_HEIGHT 24
#define SPARKLE_INTENSITY 128
#define SPARKLE_CHANCE_MASK 63

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
/* USER CODE BEGIN PV */
//TODO Fix this to for thread safety
extern uint8_t tap1;
extern uint8_t tap2;
LV_IMAGE_DECLARE(sponsor1);
LV_IMAGE_DECLARE(sponsor2);
LV_IMAGE_DECLARE(sponsor3);
LV_IMAGE_DECLARE(masks);

//LCD
TX_THREAD lcd_thread_ptr;
UCHAR lcd_thread_stack[LCD_THREAD_STACK_SIZE];
extern TX_SEMAPHORE btn_semaphore;
static TX_MUTEX lvgl_mutex;
static lv_indev_t * key_indev;
static lv_indev_t * btn_indev;
static lv_obj_t * menu;
static lv_obj_t * environ_page;
static lv_obj_t * temp_label = NULL;
static lv_obj_t * humid_label = NULL;

//SAO
TX_THREAD sao_thread_ptr;
UCHAR sao_thread_stack[SAO_THREAD_STACK_SIZE];

//ENVIRON
TX_THREAD environ_thread_ptr;
UCHAR environ_thread_stack[ENVIRON_THREAD_STACK_SIZE];

//LED
TX_THREAD led_thread_ptr;
UCHAR led_thread_stack[LED_THREAD_STACK_SIZE];

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
/* USER CODE BEGIN PFP */
VOID lcd_thread_entry(ULONG initial_input);
VOID sao_thread_entry(ULONG initial_input);
VOID environ_thread_entry(ULONG initial_input);
VOID led_thread_entry(ULONG initial_input);
/* USER CODE END PFP */

/**
  * @brief  Application ThreadX Initialization.
  * @param memory_ptr: memory pointer
  * @retval int
  */
UINT App_ThreadX_Init(VOID *memory_ptr)
{
  UINT ret = TX_SUCCESS;
  /* USER CODE BEGIN App_ThreadX_MEM_POOL */
  // TX_BYTE_POOL *byte_pool = (TX_BYTE_POOL*) memory_ptr;
  // if (tx_byte_allocate(byte_pool, (VOID **) &btn_thread_stack, BTN_THREAD_STACK_SIZE, TX_NO_WAIT) != TX_SUCCESS) {
  //   return TX_POOL_ERROR;
  // }
  // if (tx_byte_allocate(byte_pool, (VOID **) &lcd_thread_stack, LCD_THREAD_STACK_SIZE, TX_NO_WAIT) != TX_SUCCESS) {
  //   return TX_POOL_ERROR;
  // }
  /* USER CODE END App_ThreadX_MEM_POOL */
  /* USER CODE BEGIN App_ThreadX_Init */
 
  //LCD
  ret = tx_semaphore_create(&btn_semaphore, "button", 0);
  if (ret != TX_SUCCESS) {
    return ret;
  }
  ret = tx_mutex_create(&lvgl_mutex, "LVGL mutex", 0);
  if (ret != TX_SUCCESS) {
    return ret;
  }

  ret = tx_thread_create(&lcd_thread_ptr, "lcd_thread", lcd_thread_entry, 0, lcd_thread_stack, LCD_THREAD_STACK_SIZE, 15, 15, 1, TX_AUTO_START);
  if (ret != TX_SUCCESS) {
    return ret;
  }

  // SAO
  ret = tx_thread_create(&sao_thread_ptr, "sao_thread", sao_thread_entry, 0, sao_thread_stack, SAO_THREAD_STACK_SIZE, 15, 15, 1, TX_AUTO_START);
  if (ret != TX_SUCCESS) {
    return ret;
  }

  // ENVIRON
  ret = tx_thread_create(&environ_thread_ptr, "environ_thread", environ_thread_entry, 0, environ_thread_stack, ENVIRON_THREAD_STACK_SIZE, 15, 15, 1, TX_AUTO_START);
  if (ret != TX_SUCCESS) {
    return ret;
  }

  // LED
  ret = tx_thread_create(&led_thread_ptr, "led_thread", led_thread_entry, 0, led_thread_stack, LED_THREAD_STACK_SIZE, 15, 15, 1, TX_AUTO_START);
  if (ret != TX_SUCCESS) {
    return ret;
  }
  /* USER CODE END App_ThreadX_Init */

  return ret;
}

  /**
  * @brief  Function that implements the kernel's initialization.
  * @param  None
  * @retval None
  */
void MX_ThreadX_Init(void)
{
  /* USER CODE BEGIN Before_Kernel_Start */

  /* USER CODE END Before_Kernel_Start */

  tx_kernel_enter();

  /* USER CODE BEGIN Kernel_Start_Error */

  while (1) {};

  /* USER CODE END Kernel_Start_Error */
}

/* USER CODE BEGIN 1 */
/// This function is called by LVGL to check the state of a button
static void button_read_cb(lv_indev_t * indev, lv_indev_data_t * data) {
  data->btn_id = btn.last;
  data->state = (1 & btn.state>>btn.last);
}

/// MARK: Keypad
enum keypad_buttons { KEY_MENU, KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT };
/// This function is called by LVGL to check the state of a button
static void keypad_read_cb(lv_indev_t * indev, lv_indev_data_t * data) {
  switch (btn.last) {
    case KEY_MENU:
      lv_obj_t * back_btn = lv_menu_get_main_header_back_button(menu);
      if(back_btn != NULL) {
        lv_obj_send_event(back_btn, LV_EVENT_CLICKED, NULL);
      }
      data->key = LV_KEY_ESC;  break;;
    case KEY_UP:    data->key = LV_KEY_PREV;  break;
    case KEY_DOWN:  data->key = LV_KEY_NEXT;  break;
    case KEY_LEFT:  data->key = LV_KEY_BACKSPACE; break;
    case KEY_RIGHT: data->key = LV_KEY_ENTER; break;
    default: data->key = -1; break;
  }
  data->state = (1 & btn.state>>btn.last);
}

/// Handle button events
static void button_event_cb(lv_event_t * e) {
    lv_event_code_t code = lv_event_get_code(e); // Get the event code
    lv_obj_t * target = lv_event_get_target(e);  // Get the button object
    uint32_t btn_id = lv_btnmatrix_get_selected_btn(target);
    if (btn_id == 2) {
      switch (code) {
        case LV_EVENT_PRESSED:
          // HAL_GPIO_WritePin(LCD_BLK_GPIO_Port, LCD_BLK_Pin, RESET);
          break;
        case LV_EVENT_RELEASED:
          // HAL_GPIO_WritePin(LCD_BLK_GPIO_Port, LCD_BLK_Pin, SET);
          break;
        default:
          break;
      }
    }
}

/// MARK: Buttons
void button_setup() {
  static const lv_point_t btn_points[] = {
    {30, 225},
    {90, 225},
    {160, 225},
    {220, 225},
    {290, 225},
  };
  static const char * btn_map[] = {
    "menu",
    LV_SYMBOL_UP,
    LV_SYMBOL_DOWN,
    LV_SYMBOL_LEFT,
    LV_SYMBOL_RIGHT,
    NULL
  };
  btn_indev = lv_indev_create();
  lv_indev_set_type(btn_indev, LV_INDEV_TYPE_BUTTON);
  lv_indev_set_mode(btn_indev, LV_INDEV_MODE_EVENT);
  lv_indev_set_button_points(btn_indev, btn_points);
  lv_indev_set_long_press_time(btn_indev, 100);
  /// Use event mode to reduce the polling
  /// btn_semaphore is used to signal an interrupt
  lv_indev_set_read_cb(btn_indev, button_read_cb);

  static lv_style_t btnm_style_main;
  lv_style_init(&btnm_style_main);
  lv_style_set_border_width(&btnm_style_main, 0);
  lv_style_set_pad_gap(&btnm_style_main, 4);

  static lv_style_t btnm_style_items;
  lv_style_init(&btnm_style_items);
  lv_style_set_border_color(&btnm_style_items, lv_color_hex(0xa0a0a0));
  lv_style_set_border_width(&btnm_style_items, 1);
  lv_style_set_text_color(&btnm_style_items, lv_color_hex(0xffffff));
  lv_style_set_text_align(&btnm_style_items, LV_TEXT_ALIGN_CENTER);
  lv_style_set_height(&btnm_style_items, 24);
  lv_style_set_width(&btnm_style_items, 48);
  lv_style_set_pad_gap(&btnm_style_items, 10);
  lv_style_set_pad_all(&btnm_style_items, 10);

  static lv_style_t btnm_style_pressed;
  lv_style_init(&btnm_style_pressed);
  lv_style_set_bg_opa(&btnm_style_pressed, LV_OPA_20);
  lv_style_set_bg_color(&btnm_style_pressed, lv_color_hex(0x1f1f7f));
  
  lv_obj_t * btnm = lv_buttonmatrix_create(lv_screen_active());
  lv_buttonmatrix_set_map(btnm, btn_map);
  lv_obj_add_event_cb(btnm, button_event_cb, LV_EVENT_PRESSED, NULL);
  lv_obj_add_event_cb(btnm, button_event_cb, LV_EVENT_RELEASED, NULL);
  // lv_obj_add_event_cb(btnm, button_event_cb, LV_EVENT_CLICKED, NULL);
  lv_obj_remove_style_all(btnm);
  lv_obj_add_style(btnm, &btnm_style_main, LV_PART_MAIN);
  lv_obj_add_style(btnm, &btnm_style_items, LV_PART_ITEMS);
  lv_obj_add_style(btnm, &btnm_style_pressed, LV_PART_ITEMS|LV_STATE_PRESSED);
  lv_obj_align(btnm, LV_ALIGN_BOTTOM_LEFT, 0, 0);
  lv_obj_set_size(btnm, 320, BUTTON_HEIGHT);
}

/// MARK: MENU
void lvgl_menu_test(void) {
  lv_group_t * menu_group = lv_group_create();
  // lv_group_set_default(menu_group);

  key_indev = lv_indev_create();
  /// Use event mode to reduce the polling
  /// btn_semaphore is used to signal an interrupt
  lv_indev_set_mode(key_indev, LV_INDEV_MODE_EVENT);
  lv_indev_set_type(key_indev, LV_INDEV_TYPE_KEYPAD);
  lv_indev_set_read_cb(key_indev, keypad_read_cb);
  lv_indev_set_group(key_indev, menu_group);
  // lv_indev_set_long_press_time(indev, 100);

  static lv_style_t style_focused;
  lv_style_init(&style_focused);
  lv_style_set_bg_opa(&style_focused, LV_OPA_20);
  lv_style_set_bg_color(&style_focused, lv_color_hex(0x1F1F7F));
  
  menu = lv_menu_create(lv_screen_active());

    // Disable back button on all pages
  lv_obj_t * main_back_btn = lv_menu_get_main_header_back_button(menu);
  if (main_back_btn != NULL) {
    lv_obj_set_size(main_back_btn, 0, 0);
  }

  lv_group_add_obj(menu_group, menu);
  lv_menu_set_mode_root_back_button(menu, LV_MENU_ROOT_BACK_BUTTON_DISABLED);
  lv_obj_set_size(menu, lv_display_get_horizontal_resolution(NULL), lv_display_get_vertical_resolution(NULL)-BUTTON_HEIGHT);
  lv_obj_align(menu, LV_ALIGN_TOP_LEFT, 0, 0);
  lv_obj_set_style_bg_color(menu, lv_color_hex(0x000000), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(menu, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_text_color(menu, lv_color_hex(0xffffff), LV_PART_MAIN);
  lv_obj_set_style_pad_all(menu, 20, LV_PART_MAIN);
  
  lv_obj_t * theme_page = lv_menu_page_create(menu, "SECURITY THEATER");
  lv_obj_t * img = lv_image_create(theme_page);
  lv_image_set_src(img, &masks);
  lv_obj_center(img);

  lv_obj_t * sponsor_page = lv_menu_page_create(menu, "GOLD SPONSORS");
  lv_obj_t * img1 = lv_image_create(sponsor_page);
  lv_image_set_src(img1, &sponsor1);
  lv_obj_center(img1);
  lv_obj_t * img2 = lv_image_create(sponsor_page);
  lv_image_set_src(img2, &sponsor2);
  lv_obj_center(img2);
  lv_obj_t * img3 = lv_image_create(sponsor_page);
  lv_image_set_src(img3, &sponsor3);
  lv_obj_center(img3);

  environ_page = lv_menu_page_create(menu, "Environment (sensor theater)");
  lv_obj_t * temp_cont = lv_menu_cont_create(environ_page);
  temp_label = lv_label_create(temp_cont);
  lv_label_set_text(temp_label, "Temperature: ? °C");
  lv_obj_t * humid_cont = lv_menu_cont_create(environ_page);
  humid_label = lv_label_create(humid_cont);
  lv_label_set_text(humid_label, "Humidity: ? %RH");
  
  
  lv_obj_t * main_page = lv_menu_page_create(menu, "BSIDES VILNIUS 2026");

  lv_obj_t * item1 = lv_menu_cont_create(main_page);
  lv_obj_t * label1 = lv_label_create(item1);
  lv_label_set_text(label1, LV_SYMBOL_RIGHT  " Security Theater");
  lv_obj_add_style(item1, &style_focused, LV_STATE_FOCUSED);
  lv_group_add_obj(menu_group, item1);
  lv_menu_set_load_page_event(menu, item1, theme_page);
  
  lv_obj_t * item2 = lv_menu_cont_create(main_page);
  lv_obj_t * label2 = lv_label_create(item2);
  lv_label_set_text(label2, LV_SYMBOL_RIGHT " Gold sponsors");
  lv_obj_add_style(item2, &style_focused, LV_STATE_FOCUSED);
  lv_group_add_obj(menu_group, item2);
  lv_menu_set_load_page_event(menu, item2, sponsor_page);

  lv_obj_t * item3 = lv_menu_cont_create(main_page);
  lv_obj_t * label3 = lv_label_create(item3);
  lv_label_set_text(label3, LV_SYMBOL_RIGHT " Environment");
  lv_obj_add_style(item3, &style_focused, LV_STATE_FOCUSED);
  lv_group_add_obj(menu_group, item3);
  lv_menu_set_load_page_event(menu, item3, environ_page);

  lv_menu_set_page(menu, main_page);
  lv_menu_set_page(menu, theme_page);
}


/// MARK: LCD Thread
VOID lcd_thread_entry(ULONG initial_input) {
  TX_PARAMETER_NOT_USED(initial_input);

  lv_init();
  lv_port_disp_init();
  
  // background color
  lv_obj_t * scr = lv_screen_active();
  lv_obj_set_style_bg_color(scr, lv_color_hex(0x000000), LV_PART_MAIN);

  lvgl_menu_test();
  button_setup();

  while (1) {
    // only poll button state if there was an interrupt
    // handle events both as a button and as a keypad
    if (tx_semaphore_get(&btn_semaphore, 0) == TX_SUCCESS) {
      lv_indev_read(key_indev);
      lv_indev_read(btn_indev);
    }
    tx_mutex_get(&lvgl_mutex, TX_WAIT_FOREVER);
    lv_timer_handler();
    tx_mutex_put(&lvgl_mutex);
    tx_thread_sleep(3);
  }
}

VOID sao_thread_entry(ULONG initial_input) {
  TX_PARAMETER_NOT_USED(initial_input);

  sao_driver_t driver;
  sao_status_t status = sao_init_driver(&driver);
  if (status != SAO_OK) {
    return;
  }
  
  if (segment_init() != HAL_OK) {
    return;
  };

  const uint8_t frame_size = sizeof(uint16_t)*SEGM_COUNT;
  const uint8_t frame_count = driver.data_len / frame_size;
  uint8_t frame_idx = 0;
  uint16_t * frame_ptr;
  while (1) {
    frame_ptr = (uint16_t *) (driver.data + frame_size*frame_idx) ;
    if (segment_show(frame_ptr, SEGM_COUNT) != HAL_OK) {
      // SAO has been disconnected
      break;
    };
    frame_idx++;
    frame_idx %= frame_count;
    tx_thread_sleep(50);
  }
}

VOID environ_thread_entry(ULONG initial_input) {
  TX_PARAMETER_NOT_USED(initial_input);

  float temp, humid;
  lv_obj_t * active_page;

  // Wait until menu is created in another thread;
  while (menu == NULL) {
      tx_thread_sleep(100);
  }

  while (1) {
    tx_mutex_get(&lvgl_mutex, TX_WAIT_FOREVER);
    active_page = lv_menu_get_cur_main_page(menu);
    if (active_page == environ_page) {
      if (GXHT30_Read_Data(&temp, &humid) == HAL_OK) {
        lv_label_set_text_fmt(temp_label, "Temperature: %.1f °C", temp);
        lv_label_set_text_fmt(humid_label, "Humidity: %.1f %%RH", humid);
      }
    }
    tx_mutex_put(&lvgl_mutex);
    tx_thread_sleep(200);
  }
}

VOID led_thread_entry(ULONG initial_input) {
  TX_PARAMETER_NOT_USED(initial_input);
  led_rgb_t leds[LED_COUNT];
  led_rgb_t color = {3, 3, 3};
  while(1) {
    memset(leds, 0, sizeof(leds));
    for (uint8_t i=0; i<LED_COUNT; i++) {
      if ((rand()&SPARKLE_CHANCE_MASK) == SPARKLE_CHANCE_MASK) {
        leds[i]=color;    
      }
    }
    show_led(leds);
    _tx_thread_sleep(5);
  }
}
/* USER CODE END 1 */
