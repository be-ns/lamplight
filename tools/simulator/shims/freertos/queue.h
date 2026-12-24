#pragma once
#include "FreeRTOS.h"
#include "task.h"
QueueHandle_t xQueueCreate(UBaseType_t length, UBaseType_t itemSize);
QueueHandle_t xQueueCreateStatic(UBaseType_t length, UBaseType_t itemSize, uint8_t* storage, StaticQueue_t* queue);
void vQueueDelete(QueueHandle_t q);
BaseType_t xQueueSend(QueueHandle_t q, const void* item, TickType_t ticks);
#define xQueueSendToBack xQueueSend
BaseType_t xQueueSendFromISR(QueueHandle_t q, const void* item, BaseType_t* woken);
BaseType_t xQueueOverwrite(QueueHandle_t q, const void* item);
BaseType_t xQueueReceive(QueueHandle_t q, void* item, TickType_t ticks);
BaseType_t xQueuePeek(QueueHandle_t q, void* item, TickType_t ticks);
BaseType_t xQueueReset(QueueHandle_t q);
UBaseType_t uxQueueMessagesWaiting(QueueHandle_t q);
