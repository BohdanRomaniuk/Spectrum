#pragma once
#include "FreeRTOS.h"
void vTaskDelay(TickType_t ticks);
BaseType_t xTaskCreatePinnedToCore(TaskFunction_t code, const char* name, const uint32_t stackDepth, void* parameters,
                                   UBaseType_t priority, TaskHandle_t* created, const BaseType_t core);
