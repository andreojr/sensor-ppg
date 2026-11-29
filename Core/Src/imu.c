/* imu.c: ver imu.h. */
#include "imu.h"

#include "movimento/movimento.h"

#define MPU_END (0x68u << 1)
#define MPU_PRAZO_MS 5u
#define MPU_FALHAS_MAX 3u
#define MPU_G_POR_LSB (1.0f / 16384.0f) /* ±2 g */

static I2C_HandleTypeDef *i2c;
static volatile bool pronto;
static bool ativo;
static uint32_t falhas;
static uint32_t t_amostra;
static movimento_t detector;
static ppg_movimento_t atual;
static ppg_movimento_t exposto; /* o que imu_movimento() devolve (descarta o velho) */

static bool escreve(uint8_t reg, uint8_t v)
{
    return HAL_I2C_Mem_Write(i2c, MPU_END, reg, 1, &v, 1, MPU_PRAZO_MS) == HAL_OK;
}

static void desliga(void)
{
    ativo = false;
    atual.valido = atual.movimento = false;
}

bool imu_init(I2C_HandleTypeDef *hi2c)
{
    i2c = hi2c;
    movimento_init(&detector);
    atual = (ppg_movimento_t){false, false, 0.0f};
    exposto = atual;
    pronto = false;
    falhas = 0u;
    uint8_t quem = 0u;
    ativo = HAL_I2C_Mem_Read(i2c, MPU_END, 0x75, 1, &quem, 1, MPU_PRAZO_MS) == HAL_OK && quem == 0x68u;
    if (!ativo)
        return false;
    ativo = escreve(0x6B, 0x01)    /* acorda, relógio do giro X */
            && escreve(0x1A, 0x03) /* filtro digital de 44 Hz (acelerômetro): a taxa base cai pra 1 kHz */
            && escreve(0x19, 9)    /* 1 kHz / 10 = 100 Hz */
            && escreve(0x1C, 0x00) /* ±2 g */
            && escreve(0x37, 0x00) /* INT ativo alto, push-pull, pulso */
            && escreve(0x38, 0x01); /* INT: dado pronto */
    return ativo;
}

bool imu_ativo(void)
{
    return ativo;
}

void imu_int(void)
{
    pronto = true;
}

void imu_tarefa(uint32_t agora_ms)
{
    if (ativo && pronto) {
        pronto = false;
        uint8_t d[6];
        if (HAL_I2C_Mem_Read(i2c, MPU_END, 0x3B, 1, d, 6, MPU_PRAZO_MS) == HAL_OK) {
            falhas = 0u;
            ppg_acel_t a = {
                (float)(int16_t)((d[0] << 8) | d[1]) * MPU_G_POR_LSB,
                (float)(int16_t)((d[2] << 8) | d[3]) * MPU_G_POR_LSB,
                (float)(int16_t)((d[4] << 8) | d[5]) * MPU_G_POR_LSB,
            };
            if (movimento_processa(&detector, &a, &atual))
                t_amostra = agora_ms;
        } else if (++falhas >= MPU_FALHAS_MAX) {
            desliga(); /* sem IMU: a cadeia segue sem ele */
        } else {
            (void)HAL_I2C_DeInit(i2c); /* reinicia o periférico e tenta de novo (não solta um SDA
                                         * preso pelo MPU: aí desliga após MPU_FALHAS_MAX) */
            (void)HAL_I2C_Init(i2c);
        }
    }
    bool velho = (agora_ms - t_amostra) >= IMU_VELHO_MS;
    exposto = (ativo && atual.valido && !velho) ? atual : (ppg_movimento_t){false, false, 0.0f};
}

const ppg_movimento_t *imu_movimento(void)
{
    return &exposto;
}
