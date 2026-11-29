/* Teste do detector de movimento (#156): parado em qualquer orientação, vibração, espera de 2 s. */
#include <math.h>
#include <stdio.h>

#include "movimento/movimento.h"

static int falhas;

#define CONFERE(cond)                                                                       \
    if (!(cond)) {                                                                          \
        printf("falhou: %s (linha %d)\n", #cond, __LINE__);                                  \
        falhas++;                                                                           \
    }

/* Um passo: |a| = g_mag, na direção (ux, uy, uz) já unitária. */
static bool passo(movimento_t *m, float mag, float ux, float uy, float uz, ppg_movimento_t *s)
{
    ppg_acel_t a = {mag * ux, mag * uy, mag * uz};
    return movimento_processa(m, &a, s);
}

static void janela_enche_antes_de_valer(void)
{
    movimento_t m;
    movimento_init(&m);
    ppg_movimento_t s = {0};
    for (uint32_t i = 0; i + 1u < MOVIMENTO_JANELA; i++)
        CONFERE(!passo(&m, 1.0f, 0, 0, 1, &s));
    CONFERE(passo(&m, 1.0f, 0, 0, 1, &s));
    CONFERE(s.valido && !s.movimento);
}

static void parado_em_qualquer_orientacao_nao_e_movimento(void)
{
    const float u[3][3] = {{0, 0, 1}, {0.6f, 0.0f, 0.8f}, {-0.48f, 0.64f, -0.6f}};
    for (int k = 0; k < 3; k++) {
        movimento_t m;
        movimento_init(&m);
        ppg_movimento_t s = {0};
        for (int i = 0; i < 500; i++) {
            float ruido = 0.002f * sinf((float)i * 1.7f); /* ruído do sensor parado, ~0,0014 g */
            passo(&m, 1.0f + ruido, u[k][0], u[k][1], u[k][2], &s);
        }
        CONFERE(s.valido);
        CONFERE(!s.movimento);
        CONFERE(s.energia < 0.003f);
    }
}

/* Senoide de amplitude A na magnitude: desvio padrão = A / raiz(2). */
static void energia_e_desvio_padrao_da_magnitude(void)
{
    movimento_t m;
    movimento_init(&m);
    ppg_movimento_t s = {0};
    const float A = 0.2f;
    for (int i = 0; i < 400; i++)
        passo(&m, 1.0f + A * sinf(2.0f * 3.14159265f * 2.0f * (float)i / 100.0f), 0, 1, 0, &s);
    CONFERE(fabsf(s.energia - A / sqrtf(2.0f)) < 0.002f); /* 2 Hz: 2 ciclos inteiros na janela */
    CONFERE(s.movimento);
}

static void flag_espera_2s_abaixo_do_limiar_para_desligar(void)
{
    movimento_t m;
    movimento_init(&m);
    ppg_movimento_t s = {0};
    for (int i = 0; i < 300; i++) /* 3 s de balanço */
        passo(&m, 1.0f + 0.1f * sinf((float)i * 0.4f), 0, 0, 1, &s);
    CONFERE(s.movimento);
    /* parou: a energia leva a janela (1 s) pra cair, e a flag mais 2 s */
    int ate_energia_cair = -1, ate_flag_cair = -1;
    for (int i = 0; i < 600; i++) {
        passo(&m, 1.0f, 0, 0, 1, &s);
        if (ate_energia_cair < 0 && s.energia <= MOVIMENTO_LIMIAR_G)
            ate_energia_cair = i;
        if (!s.movimento) {
            ate_flag_cair = i;
            break;
        }
    }
    CONFERE(ate_energia_cair >= 0 && ate_energia_cair <= (int)MOVIMENTO_JANELA);
    CONFERE(ate_flag_cair - ate_energia_cair >= (int)MOVIMENTO_ESPERA - 1);
    CONFERE(ate_flag_cair - ate_energia_cair <= (int)MOVIMENTO_ESPERA + 1);
    /* e volta a ligar de novo ao mexer */
    for (int i = 0; i < 100; i++)
        passo(&m, 1.0f + 0.1f * sinf((float)i * 0.4f), 0, 0, 1, &s);
    CONFERE(s.movimento);
}

static void amostra_nan_e_descartada(void)
{
    movimento_t m;
    movimento_init(&m);
    ppg_movimento_t s = {0};
    for (int i = 0; i < 150; i++)
        passo(&m, 1.0f, 0, 0, 1, &s);
    ppg_acel_t ruim = {NAN, 0.0f, 1.0f};
    CONFERE(!movimento_processa(&m, &ruim, &s));
    CONFERE(passo(&m, 1.0f, 0, 0, 1, &s));
    CONFERE(!s.movimento);
}

int main(void)
{
    janela_enche_antes_de_valer();
    parado_em_qualquer_orientacao_nao_e_movimento();
    energia_e_desvio_padrao_da_magnitude();
    flag_espera_2s_abaixo_do_limiar_para_desligar();
    amostra_nan_e_descartada();
    printf(falhas ? "movimento: FALHOU (%d)\n" : "movimento: OK\n", falhas);
    return falhas ? 1 : 0;
}
