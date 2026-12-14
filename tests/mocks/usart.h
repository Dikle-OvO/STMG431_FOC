#pragma once
static struct {int gState;} huart1;
static char last_tx[200];
static void HAL_UART_Transmit_DMA(void *h,uint8_t *b,uint16_t n){
    (void)h;
    assert(n < sizeof last_tx);
    memcpy(last_tx,b,n);
    last_tx[n]=0;
}
