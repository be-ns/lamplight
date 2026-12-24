#pragma once
// FreeRTOS on the simulator's scheduler (src/sched.cpp): one task runs at a
// time and only blocking calls switch, so every run is the same.
#include <cstddef>
#include <cstdint>

#include "esp_attr.h"
#include "sdkconfig.h"
typedef int BaseType_t;
typedef unsigned int UBaseType_t;
typedef uint32_t TickType_t;
typedef uint8_t StackType_t;
typedef struct {
  void* unused[8];
} StaticTask_t;
typedef struct {
  void* unused[24];
} StaticSemaphore_t;
typedef StaticSemaphore_t StaticQueue_t;
struct SimTask;
typedef SimTask* TaskHandle_t;
struct SimQueue;
typedef SimQueue* QueueHandle_t;
typedef QueueHandle_t SemaphoreHandle_t;
typedef void (*TaskFunction_t)(void*);
#define pdFALSE 0
#define pdTRUE 1
#define pdFAIL 0
#define pdPASS 1
#define errQUEUE_FULL 0
#define configTICK_RATE_HZ 1000
#define configMAX_PRIORITIES 25
#define configMINIMAL_STACK_SIZE 768
#define portTICK_PERIOD_MS 1
#define portMAX_DELAY 0xffffffffUL
#define portNUM_PROCESSORS 2
#define pdMS_TO_TICKS(ms) (static_cast<TickType_t>(ms))
#define pdTICKS_TO_MS(t) (static_cast<uint32_t>(t))
#define tskNO_AFFINITY 0x7fffffff
#define tskIDLE_PRIORITY 0
#define PRO_CPU_NUM 0
#define APP_CPU_NUM 1
#define ARDUINO_RUNNING_CORE 1
typedef struct {
  int depth;
} portMUX_TYPE;
#define portMUX_INITIALIZER_UNLOCKED {0}
#define portMUX_INITIALIZE(mux) ((mux)->depth = 0)
void simEnterCritical();
void simExitCritical();
#define portENTER_CRITICAL(mux) ((void)(mux), simEnterCritical())
#define portEXIT_CRITICAL(mux) ((void)(mux), simExitCritical())
#define portENTER_CRITICAL_ISR(mux) portENTER_CRITICAL(mux)
#define portEXIT_CRITICAL_ISR(mux) portEXIT_CRITICAL(mux)
#define portENTER_CRITICAL_SAFE(mux) portENTER_CRITICAL(mux)
#define portEXIT_CRITICAL_SAFE(mux) portEXIT_CRITICAL(mux)
#define taskENTER_CRITICAL(mux) portENTER_CRITICAL(mux)
#define taskEXIT_CRITICAL(mux) portEXIT_CRITICAL(mux)
#define portYIELD_FROM_ISR(...) ((void)0)
#define portYIELD() vTaskDelay(0)
#define taskYIELD() vTaskDelay(0)
void vTaskDelay(TickType_t ticks);
int xPortGetCoreID();
bool xPortInIsrContext();
size_t xPortGetFreeHeapSize();
void* pvPortMalloc(size_t n);
void vPortFree(void* p);
