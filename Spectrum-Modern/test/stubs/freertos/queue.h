#pragma once
#include "FreeRTOS.h"
QueueHandle_t xQueueCreate(UBaseType_t length, UBaseType_t itemSize);
BaseType_t xQueueSend(QueueHandle_t queue, const void* item, TickType_t wait);
BaseType_t xQueueReceive(QueueHandle_t queue, void* buffer, TickType_t wait);
BaseType_t xQueuePeek(QueueHandle_t queue, void* buffer, TickType_t wait);
BaseType_t xQueueOverwrite(QueueHandle_t queue, const void* item);
