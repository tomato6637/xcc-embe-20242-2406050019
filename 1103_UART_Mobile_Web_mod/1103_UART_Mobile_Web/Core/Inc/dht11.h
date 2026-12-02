#ifndef DHT11_H
#define DHT11_H
#include <stdint.h>
typedef struct {
    int16_t temperature;
    uint16_t humidity;
    uint8_t status, valid;
    uint32_t successes, failures, completed;
} DhtState;
extern DhtState dht11;
void DHT11_Init(void);
void DHT11_Task(void);
void DHT11_EdgeIRQ(void);
#endif
