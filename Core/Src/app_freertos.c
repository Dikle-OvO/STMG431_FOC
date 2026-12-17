/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * File Name          : app_freertos.c
  * Description        : Code for freertos applications
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2025 STMicroelectronics.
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
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "main.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "stdlib.h"
#include "stdio.h"
#include "usart.h"
#include "AS5600.h"
#include "foc.h"
#include "Types/LEDTypes.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
/* USER CODE BEGIN Variables */
extern TIM_HandleTypeDef htim3;
extern UART_HandleTypeDef huart1;


/* USER CODE END Variables */
/* 优先级保持原 CMSIS 版次序：FOCTask > CommandTasks > 其余任务 > 定时器任务。 */
enum {
  PriorityNormal = tskIDLE_PRIORITY + 3,      /* defaultTask、KeyTask、LEDTask */
  PriorityAboveNormal = tskIDLE_PRIORITY + 4, /* CommandTasks */
  PriorityHighest = tskIDLE_PRIORITY + 5,     /* FOCTask */
};
/* Definitions for defaultTask */
TaskHandle_t defaultTaskHandle;
/* Definitions for KeyTask */
TaskHandle_t KeyTaskHandle;
/* Definitions for LEDTask */
TaskHandle_t LEDTaskHandle;
/* Definitions for CommandTasks */
TaskHandle_t CommandTasksHandle;
/* Definitions for FOCTask */
TaskHandle_t FOCTaskHandle;
/* Definitions for LEDQueue */
QueueHandle_t LEDQueueHandle;
/* Definitions for CommandQueue */
QueueHandle_t CommandQueueHandle;

/* Private function prototypes -----------------------------------------------*/
/* USER CODE BEGIN FunctionPrototypes */
/* USER CODE END FunctionPrototypes */

void StartDefaultTask(void *argument);
extern void StartKeyTask(void *argument);
extern void StartLEDTask(void *argument);
extern void CommandStartTask(void *argument);
extern void FOCStartTask(void *argument);

void MX_FREERTOS_Init(void); /* (MISRA C 2004 rule 8.1) */

/**
  * @brief  FreeRTOS initialization
  * @param  None
  * @retval None
  */
void MX_FREERTOS_Init(void) {
  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* USER CODE BEGIN RTOS_MUTEX */
  /* add mutexes, ... */
  /* USER CODE END RTOS_MUTEX */

  /* USER CODE BEGIN RTOS_SEMAPHORES */
  /* add semaphores, ... */
  /* USER CODE END RTOS_SEMAPHORES */

  /* USER CODE BEGIN RTOS_TIMERS */
  /* start timers, add new ones, ... */
  /* USER CODE END RTOS_TIMERS */

  /* Create the queue(s) */
  /* creation of LEDQueue */
  LEDQueueHandle = xQueueCreate(16, sizeof(LEDMesg *));

  /* creation of CommandQueue */
  CommandQueueHandle = xQueueCreate(32, sizeof(uint8_t));

  /* USER CODE BEGIN RTOS_QUEUES */
  /* add queues, ... */
  /* USER CODE END RTOS_QUEUES */

  /* Create the thread(s), 栈深单位为字（4 字节）。失败时句柄保持 NULL，由下方统一检查。 */
  /* creation of defaultTask */
  xTaskCreate(StartDefaultTask, "defaultTask", 128, NULL, PriorityNormal, &defaultTaskHandle);

  /* creation of KeyTask */
  xTaskCreate(StartKeyTask, "KeyTask", 128, NULL, PriorityNormal, &KeyTaskHandle);

  /* creation of LEDTask */
  xTaskCreate(StartLEDTask, "LEDTask", 128, NULL, PriorityNormal, &LEDTaskHandle);

  /* creation of CommandTasks */
  xTaskCreate(CommandStartTask, "CommandTasks", 128, NULL, PriorityAboveNormal, &CommandTasksHandle);

  /* creation of FOCTask */
  xTaskCreate(FOCStartTask, "FOCTask", 512, NULL, PriorityHighest, &FOCTaskHandle);

  /* USER CODE BEGIN RTOS_THREADS */
  // 启动调度器前确认控制任务和命令通道均已创建，避免分配失败后带故障运行。
  if (!FOCTaskHandle || !CommandTasksHandle || !CommandQueueHandle ||
      !defaultTaskHandle || !LEDTaskHandle || !KeyTaskHandle || !LEDQueueHandle) Error_Handler();
  /* USER CODE END RTOS_THREADS */

  /* USER CODE BEGIN RTOS_EVENTS */
  /* add events, ... */
  /* USER CODE END RTOS_EVENTS */

}

/* USER CODE BEGIN Header_StartDefaultTask */
/**
  * @brief  Function implementing the defaultTask thread.
  * @param  argument: Not used
  * @retval None
  */
/* USER CODE END Header_StartDefaultTask */
void StartDefaultTask(void *argument)
{
  /* USER CODE BEGIN StartDefaultTask */
  /* Infinite loop */
  for(;;)
  {
      vTaskDelay(1000);
  }
  /* USER CODE END StartDefaultTask */
}

/* Private application code --------------------------------------------------*/
/* USER CODE BEGIN Application */
/* USER CODE END Application */

