/*
 * A flag de movimento na cadeia (#156): o mesmo vetor do PhysioNet (s1_sit, sentado e limpo)
 * passa sem flag (a tela mostra BPM), com a flag ligada o tempo todo (nunca mostra, a
 * qualidade nunca julga usável) e com a flag só no meio (nada mostrado ali, volta depois).
 * Mais: a linha m, da serial e valido false = não muda nada.
 */
#include <stdio.h>
#include <string.h>

#include "cadeia/cadeia.h"
#include "cadeia/linhas.h"
#include "vetores/physionet.h"

static int falhas;
static cadeia_t cadeia;

#define CONFERE(cond)                                                                       \
    if (!(cond)) {                                                                          \
        printf("falhou: %s (linha %d)\n", #cond, __LINE__);                                  \
        falhas++;                                                                           \
    }

typedef struct {
    uint32_t mostra, julgou, julgou_usavel;
    uint32_t mostra_no_meio, julgou_usavel_no_meio;
    uint32_t mostra_depois;
} contagem_t;

/* Flag ligada em [de, ate) (amostras a 100 Hz); valido = false deixa a flag sem efeito. */
static contagem_t roda(uint32_t de, uint32_t ate, bool valido)
{
    contagem_t k = {0};
    CONFERE(cadeia_init(&cadeia, NULL));
    for (uint32_t i = 0; i < PHYSIONET_IR_N; i++) {
        ppg_movimento_t m = {valido, i >= de && i < ate, 0.1f};
        cadeia_movimento(&cadeia, &m);
        ppg_amostra_t bruto = {i, physionet_ir[i], physionet_vermelho[i]};
        cadeia_saida_t s;
        cadeia_processa(&cadeia, &bruto, &s);
        if (s.julgou) {
            k.julgou++;
            k.julgou_usavel += s.qualidade.usavel;
            if (i >= de + 100u && i < ate)
                k.julgou_usavel_no_meio += s.qualidade.usavel;
        }
        if (s.mostra) {
            k.mostra++;
            if (i >= de + 100u && i < ate)
                k.mostra_no_meio++;
            if (i >= ate + 600u)
                k.mostra_depois++;
        }
    }
    return k;
}

static void sem_flag_mostra(void)
{
    contagem_t k = roda(0, 0, true);
    CONFERE(k.julgou > 30u);
    CONFERE(k.mostra > 10u);
    CONFERE(k.julgou_usavel > 10u);
}

static void flag_o_tempo_todo_nunca_mostra(void)
{
    contagem_t k = roda(0, PHYSIONET_IR_N, true);
    CONFERE(k.julgou > 30u);
    CONFERE(k.mostra == 0u);
    CONFERE(k.julgou_usavel == 0u);
    CONFERE(cadeia_resultados(&cadeia)->bpm_picos.valido == false);
}

static void flag_no_meio_corta_e_volta(void)
{
    contagem_t k = roda(3000u, 5000u, true); /* 30 s a 50 s */
    CONFERE(k.mostra_no_meio == 0u);
    CONFERE(k.julgou_usavel_no_meio == 0u);
    CONFERE(k.mostra_depois > 0u);
}

static void sem_imu_nao_muda_nada(void)
{
    contagem_t a = roda(0, 0, true);
    contagem_t b = roda(0, PHYSIONET_IR_N, false); /* flag ligada, mas valido = false */
    CONFERE(a.mostra == b.mostra);
    CONFERE(a.julgou_usavel == b.julgou_usavel);
}

static void linha_m(void)
{
    char buf[64];
    ppg_movimento_t m = {true, true, 0.1234f};
    size_t n = linhas_movimento(1250u, &m, buf, sizeof buf);
    CONFERE(n == strlen("m,1250,1,0.123\n") && strcmp(buf, "m,1250,1,0.123\n") == 0);
    m = (ppg_movimento_t){true, false, 0.002f};
    n = linhas_movimento(7u, &m, buf, sizeof buf);
    CONFERE(strcmp(buf, "m,7,0,0.002\n") == 0);
    m.valido = false;
    CONFERE(linhas_movimento(7u, &m, buf, sizeof buf) == 0u); /* sem IMU: nada */
    m.valido = true;
    CONFERE(linhas_movimento(7u, &m, buf, 5u) == 0u); /* não cabe: linha inteira ou nada */
}

int main(void)
{
    sem_flag_mostra();
    flag_o_tempo_todo_nunca_mostra();
    flag_no_meio_corta_e_volta();
    sem_imu_nao_muda_nada();
    linha_m();
    printf(falhas ? "cadeia_movimento: FALHOU (%d)\n" : "cadeia_movimento: OK\n", falhas);
    return falhas ? 1 : 0;
}
