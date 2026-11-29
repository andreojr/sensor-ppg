"""HRV da cadeia com movimento, sem o detector de movimento: a qualidade sozinha basta?

Roda a cadeia inteira (analise.cadeia.roda: picos, qualidade com rr_usado, hrv.Hrv) nos
primeiros FIM_S segundos de cada registro do PhysioNet, no nível do nosso sensor
(qualidade.no_sensor), e olha as saídas do HRV com valido = true entre 60 s e FIM_S (antes
disso a janela de 60 s não enche). O protótipo da cadeia não tem o veto do detector de
movimento (#156): é o que a qualidade faria sozinha.

Referência: SDNN e RMSSD do ECG (picos R a 500 Hz) na janela de 60 s que termina no
batimento casado com cada saída (hrv.hrv_janela). O casamento é aproximado: o instante do
pico do PPG menos ATRASO_PTT_S (tempo de trânsito típico), e vale o primeiro R a partir
dali. Por registro: média das saídas válidas da cadeia contra a média das referências.

Uso (da pasta analise/):

  uv run python -m analise.hrv_movimento                  os 66 registros
  uv run python -m analise.hrv_movimento s1_walk s1_run   só esses
"""

from __future__ import annotations

import argparse

import numpy as np

from analise import FS_HZ, cadeia, hrv, physionet, qualidade

FIM_S = 100
DE_S = 60
ATRASO_PTT_S = 0.25
JANELA_S = 60.0
ATIVIDADES = ("sit", "walk", "run")


def registro(nome: str) -> tuple[float, float, int] | None:
    """(RMSSD médio da cadeia, RMSSD médio do ECG, saídas válidas), ou None sem HRV válido."""
    ir, vm = qualidade.registro_100hz(nome)
    ir, vm = qualidade.no_sensor(ir[: FIM_S * FS_HZ], vm[: FIM_S * FS_HZ])
    s = cadeia.roda(ir.astype(np.float32), vm.astype(np.float32))
    t_ecg = physionet.carrega(nome).t_picos_ecg
    validas = [h for h in s.hrv if DE_S * FS_HZ <= h.n_pico < FIM_S * FS_HZ and h.valido]
    if not validas:
        return None
    ref = [hrv.hrv_janela(t_ecg, JANELA_S, h.n_pico / FS_HZ - ATRASO_PTT_S)[0, 1] for h in validas]
    return float(np.mean([h.rmssd for h in validas])), float(np.mean(ref)), len(validas)


def main(argv: list[str] | None = None) -> None:
    p = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter
    )
    p.add_argument("registros", nargs="*", help="ex.: s1_walk s3_run (padrão: todos os 66)")
    args = p.parse_args(argv)
    nomes = args.registros or physionet.registros()
    res = {n: registro(n) for n in nomes}
    print(
        "| Atividade | Registros | Com HRV válido | RMSSD cadeia − ECG, mediana (ms) | mín..máx (ms) |"
    )
    print("|---|---|---|---|---|")
    for a in ATIVIDADES:
        grupo = [n for n in nomes if n.endswith("_" + a)]
        if not grupo:
            continue
        dif = np.array([res[n][0] - res[n][1] for n in grupo if res[n] is not None])
        faixa = f"{dif.min():+.1f}..{dif.max():+.1f}" if len(dif) else "--"
        med = f"{np.median(dif):+.1f}" if len(dif) else "--"
        print(f"| {a} | {len(grupo)} | {len(dif)} | {med} | {faixa} |")


if __name__ == "__main__":
    main()
