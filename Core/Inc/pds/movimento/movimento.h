/*
 * movimento.h: detector de movimento pelo acelerômetro (#156).
 *
 * Uma amostra de aceleração (ax, ay, az em g, ~100 Hz) por vez. A energia do movimento é o
 * desvio padrão da magnitude |a| = sqrt(ax² + ay² + az²) nos últimos MOVIMENTO_JANELA
 * pontos (1 s). A gravidade é constante em |a|, então parado (qualquer orientação) o desvio
 * fica em ~0,002 g; andando passa de 0,03 g e correndo de 0,077 g (PhysioNet, 66 registros:
 * ver docs/src/content/docs/modulos/movimento.md).
 *
 * Flag "movimento": liga quando o desvio passa de MOVIMENTO_LIMIAR_G e só desliga depois
 * de MOVIMENTO_ESPERA amostras seguidas abaixo dele (2 s): o artefato no PPG dura mais que
 * o movimento (o filtro atrasa 1 s).
 *
 * Sem HAL, sem malloc, sem globais. Mesmas regras de analise/src/analise/movimento.py.
 */
#ifndef PDS_MOVIMENTO_MOVIMENTO_H
#define PDS_MOVIMENTO_MOVIMENTO_H

#include <stdbool.h>
#include <stdint.h>

#include "comum/ppg.h"

#define MOVIMENTO_FS_HZ 100u
#define MOVIMENTO_JANELA 100u        /* 1 s */
#define MOVIMENTO_LIMIAR_G 0.010f    /* 5x o desvio parado, 3x abaixo do andar mais leve */
#define MOVIMENTO_ESPERA 200u        /* 2 s abaixo do limiar pra desligar */

typedef struct {
    float anel[MOVIMENTO_JANELA];
    uint32_t pos;
    uint32_t cheio;
    uint32_t calmo;      /* amostras seguidas abaixo do limiar */
    bool movimento;
} movimento_t;

/* Zera o estado. Chamar de novo reinicia. */
void movimento_init(movimento_t *m);

/* Uma amostra. Devolve true e escreve *s quando a janela já encheu; antes, false. Amostra
   NaN/infinita é descartada (false). */
bool movimento_processa(movimento_t *m, const ppg_acel_t *a, ppg_movimento_t *s);

#endif /* PDS_MOVIMENTO_MOVIMENTO_H */
