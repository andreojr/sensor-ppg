/*
 * imu: o acelerômetro MPU6050 na I2C2 (SCL PB10, SDA PB3, INT no PA7) (#156).
 *
 * Só a aceleração (±2 g) a 100 Hz: o INT de "dado pronto" levanta uma bandeira (imu_int,
 * do EXTI) e a imu_tarefa(), uma vez por volta do laço, lê 6 bytes (~0,8 ms a 100 kHz) e
 * alimenta o detector de movimento (pds/movimento/). A I2C2 é só dele: não disputa o
 * barramento com o sensor (I2C1) nem com o display (I2C3).
 *
 * Inofensivo por padrão: se o chip não responde, falha 3 vezes seguidas ou para de mandar INT
 * por IMU_VELHO_MS, o resultado volta a valido = false (movimento = false) e a cadeia segue
 * como se ele não existisse. Uma amostra por volta, no máximo: se o laço atrasa, o IMU perde
 * amostras (a janela de 1 s aguenta).
 */
#ifndef IMU_H
#define IMU_H

#include <stdbool.h>

#include "comum/ppg.h"
#include "main.h"

/* Sem amostra há tanto tempo, o resultado é descartado. */
#define IMU_VELHO_MS 500u

/* Acorda e configura o MPU6050. false se não respondeu (a API segue sem fazer nada). */
bool imu_init(I2C_HandleTypeDef *hi2c);

bool imu_ativo(void);

/* Do callback do EXTI do PA7: tem amostra. */
void imu_int(void);

/* Uma volta: lê a amostra se o INT avisou. */
void imu_tarefa(uint32_t agora_ms);

/* O último resultado do detector (valido = false sem IMU ou com o IMU parado). */
const ppg_movimento_t *imu_movimento(void);

#endif /* IMU_H */
