/* movimento.c: ver movimento.h. */
#include "movimento/movimento.h"

#include <math.h>

void movimento_init(movimento_t *m)
{
    for (uint32_t i = 0; i < MOVIMENTO_JANELA; i++)
        m->anel[i] = 0.0f;
    m->pos = 0u;
    m->cheio = 0u;
    m->calmo = 0u;
    m->movimento = false;
}

bool movimento_processa(movimento_t *m, const ppg_acel_t *a, ppg_movimento_t *s)
{
    float mag = sqrtf(a->ax * a->ax + a->ay * a->ay + a->az * a->az);
    if (!isfinite(mag))
        return false;
    m->anel[m->pos] = mag;
    m->pos = (m->pos + 1u) % MOVIMENTO_JANELA;
    if (m->cheio < MOVIMENTO_JANELA) {
        m->cheio++;
        if (m->cheio < MOVIMENTO_JANELA)
            return false;
    }
    /* Duas passadas (média, depois variância): estável em float. */
    float soma = 0.0f;
    for (uint32_t i = 0; i < MOVIMENTO_JANELA; i++)
        soma += m->anel[i];
    float media = soma / (float)MOVIMENTO_JANELA;
    float ss = 0.0f;
    for (uint32_t i = 0; i < MOVIMENTO_JANELA; i++) {
        float d = m->anel[i] - media;
        ss += d * d;
    }
    float energia = sqrtf(ss / (float)MOVIMENTO_JANELA);

    if (energia > MOVIMENTO_LIMIAR_G) {
        m->movimento = true;
        m->calmo = 0u;
    } else if (m->movimento && ++m->calmo >= MOVIMENTO_ESPERA) {
        m->movimento = false;
    }
    s->valido = true;
    s->movimento = m->movimento;
    s->energia = energia;
    return true;
}
