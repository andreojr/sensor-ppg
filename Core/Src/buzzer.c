/* buzzer.c: ver buzzer.h. */
#include "buzzer.h"

#include "buzzer_logica.h"

static buzzer_logica_t logica;
static bool nivel; /* o que o pino mostra agora */

/* Só vale o julgamento já feito: antes do primeiro (valido false), não é ruim. */
static bool sinal_ruim(const ppg_qualidade_t *q)
{
    return q->valido && !q->usavel;
}

static bool sem_dedo(const ppg_qualidade_t *q)
{
    return q->valido && !q->dedo_presente;
}

static void escreve(bool soa)
{
    nivel = soa;
    HAL_GPIO_WritePin(BUZZER_GPIO_Port, BUZZER_Pin, soa ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

static uint32_t t_mov; /* último instante com movimento */
static bool tem_mov;

/* Em movimento (ou logo depois): mudo, menos o aviso de dedo retirado. O sinal ruim é esperado e o tom de "dedo sem batimento"
   só atrapalharia. */
static bool pausado(const ppg_resultados_t *f, uint32_t agora_ms)
{
    if (f->movimento.valido && f->movimento.movimento) {
        t_mov = agora_ms;
        tem_mov = true;
    }
    return tem_mov && (agora_ms - t_mov) < BUZZER_POS_MOVIMENTO_MS;
}

void buzzer_init(void)
{
    buzzer_logica_init(&logica, BUZZER_BIPE_MS, BUZZER_PERDA_MS, BUZZER_SEM_DEDO_MS);
    tem_mov = false;
    escreve(false);
}

void buzzer_bateu(const ppg_resultados_t *ficha, uint32_t agora_ms)
{
    if (pausado(ficha, agora_ms))
        return;
    buzzer_logica_bateu(&logica, agora_ms, sinal_ruim(&ficha->qualidade));
}

void buzzer_servico(const ppg_resultados_t *ficha, uint32_t agora_ms)
{
    bool soa;
    bool parado = pausado(ficha, agora_ms);
    if (parado && !sem_dedo(&ficha->qualidade)) { /* dedo retirado ainda avisa */
        buzzer_logica_adia(&logica, agora_ms);
        soa = false;
    } else {
        soa = buzzer_logica_soa(&logica, agora_ms, sem_dedo(&ficha->qualidade),
                                sinal_ruim(&ficha->qualidade));
    }
    if (soa != nivel)
        escreve(soa);
}
