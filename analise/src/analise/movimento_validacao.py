"""Validação do detector de movimento no PhysioNet: separa sentado de andando e correndo?

O dataset (Pulse Transit Time PPG) traz, junto do PPG e do ECG, o acelerômetro (a_x, a_y, a_z,
em m/s² apesar do rótulo "g" no cabeçalho). Aqui o mesmo detector do C (analise.movimento)
roda sobre o trecho de 60 s a partir de 30 s (o mesmo do Bland-Altman). O acelerômetro é
levado de 500 para 100 Hz por média de 5 pontos (o MPU6050 da placa entrega 100 Hz).

Duas perguntas:
  1. A flag separa as atividades? Fração dos 60 s com movimento, por atividade.
  2. O erro do PPG contra o ECG cai se só os trechos SEM movimento entram? Para cada
     registro: BPM, SDNN e RMSSD do detector de picos, só com batimentos fora da flag (e RR
     entre batimentos fora dela), contra o ECG nos mesmos trechos. O que o sistema faria:
     com movimento, não mostra BPM.

Uso (da pasta analise/):

  uv run python -m analise.movimento_validacao
  uv run python -m analise.movimento_validacao s1_sit s1_walk
"""

from __future__ import annotations

import argparse
import math

import numpy as np
import wfdb

from analise import FS_HZ, fonte_falsa, hrv, movimento, physionet
from analise.picos import detecta

INICIO_S = fonte_falsa.INICIO_S
DURACAO_S = fonte_falsa.DURACAO_S
AQUECE_S = 3.0  # antes do trecho, pra janela do detector já estar cheia
G = 9.80665
ATIVIDADES = ("sit", "walk", "run")
Z95 = 1.96


def acel_100hz(nome: str, de_s: float, ate_s: float) -> np.ndarray:
    """Aceleração em g a 100 Hz entre de_s e ate_s (média de 5 pontos de 500 Hz)."""
    caminho = str(physionet.PASTA_PADRAO / nome)
    physionet.baixa(nome)
    a = round(de_s * 500)
    b = round(ate_s * 500)
    r = wfdb.rdrecord(caminho, channel_names=["a_x", "a_y", "a_z"], sampfrom=a, sampto=b)
    p = r.p_signal / G
    return p[: len(p) // 5 * 5].reshape(-1, 5, 3).mean(axis=1)


def flag_do_trecho(nome: str) -> tuple[np.ndarray, np.ndarray]:
    """(energia, flag) a 100 Hz sobre os 60 s do trecho."""
    acel = acel_100hz(nome, INICIO_S - AQUECE_S, INICIO_S + DURACAO_S)
    en, fl = movimento.detecta(acel)
    corte = round(AQUECE_S * FS_HZ)
    return en[corte:], fl[corte:]


def _em_movimento(fl: np.ndarray, t_s: np.ndarray) -> np.ndarray:
    i = np.clip(np.round(t_s * FS_HZ).astype(int), 0, len(fl) - 1)
    return fl[i]


def _medidas(t_s: np.ndarray, rr_ok: np.ndarray, rr_ms: np.ndarray, fl: np.ndarray | None):
    """BPM, SDNN, RMSSD sobre RR válidos cujos dois batimentos estão fora da flag (None = todos)."""
    livre = np.ones(len(t_s), bool) if fl is None else ~_em_movimento(fl, t_s)
    ok = rr_ok & livre
    ok[1:] &= livre[:-1]
    rr = rr_ms[ok]
    seguidos = ok[1:] & ok[:-1]
    difs = np.diff(rr_ms)[seguidos]
    if len(rr) < 3 or len(difs) < 2:
        return None
    return 60000.0 / rr.mean(), hrv.sdnn(rr), hrv.rmssd_de_difs(difs)


def registro(nome: str) -> dict:
    r = physionet.carrega(nome)
    f = fonte_falsa.gera(r, INICIO_S, DURACAO_S)
    en, fl = flag_do_trecho(nome)

    bats, _ = detecta(f.filtrado_ir)
    t_ppg = np.array([b.n_pico for b in bats]) / FS_HZ
    ppg_ok = np.array([b.rr_valido for b in bats], bool)
    ppg_rr = np.array([b.rr_ms for b in bats], float)

    t_ecg = r.recorta(INICIO_S, INICIO_S + DURACAO_S).t_picos_ecg
    ecg_rr = np.concatenate([[0.0], np.diff(t_ecg) * 1000.0])
    ecg_ok = np.concatenate([[False], np.ones(len(t_ecg) - 1, bool)])

    return {
        "nome": nome,
        "fracao": float(fl.mean()),
        "energia_med": float(np.median(en)),
        "todos": (_medidas(t_ppg, ppg_ok, ppg_rr, None), _medidas(t_ecg, ecg_ok, ecg_rr, None)),
        "livre": (_medidas(t_ppg, ppg_ok, ppg_rr, fl), _medidas(t_ecg, ecg_ok, ecg_rr, fl)),
    }


def _limites(dif: list[float]) -> tuple[float, float, float]:
    d = np.asarray(dif, float)
    if len(d) < 2:
        return math.nan, math.nan, math.nan
    v, dp = float(d.mean()), float(d.std(ddof=1))
    return v, v - Z95 * dp, v + Z95 * dp


def relatorio(regs: list[dict]) -> str:
    L: list[str] = []
    L.append("### Flag de movimento por atividade (60 s por registro)\n")
    L.append("| Atividade | Registros | Energia mediana (g) | Fração com movimento: mín | mediana | máx |")
    L.append("|---|---|---|---|---|---|")
    for a in ATIVIDADES:
        rs = [r for r in regs if r["nome"].endswith("_" + a)]
        if not rs:
            continue
        fr = np.array([r["fracao"] for r in rs])
        en = np.array([r["energia_med"] for r in rs])
        L.append(
            f"| {a} | {len(rs)} | {np.median(en):.3f} (de {en.min():.3f} a {en.max():.3f}) | "
            f"{fr.min():.0%} | {np.median(fr):.0%} | {fr.max():.0%} |"
        )
    L.append("\n### Erro do PPG contra o ECG: todos os trechos x só sem movimento\n")
    L.append(
        "| Atividade | Grandeza | Registros (todos / sem mov.) | Limites 95%, todos | "
        "Limites 95%, sem movimento |"
    )
    L.append("|---|---|---|---|---|")
    nomes = (("BPM", "bpm"), ("SDNN", "ms"), ("RMSSD", "ms"))
    for a in ATIVIDADES:
        rs = [r for r in regs if r["nome"].endswith("_" + a)]
        if not rs:
            continue
        for k, (rot, un) in enumerate(nomes):
            cel = {}
            n = {}
            for modo in ("todos", "livre"):
                dif = [
                    r[modo][0][k] - r[modo][1][k]
                    for r in rs
                    if r[modo][0] is not None and r[modo][1] is not None
                ]
                n[modo] = len(dif)
                v, lo, hi = _limites(dif)
                cel[modo] = "—" if math.isnan(v) else f"{lo:+.1f} a {hi:+.1f} {un}"
            L.append(f"| {a} | {rot} | {n['todos']} / {n['livre']} | {cel['todos']} | {cel['livre']} |")
    return "\n".join(L)


def main(argv: list[str] | None = None) -> None:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("registros", nargs="*", help="padrão: todos os 66")
    args = p.parse_args(argv)
    nomes = args.registros or physionet.registros()
    regs = []
    for n in nomes:
        regs.append(registro(n))
        print(f"{n}: movimento {regs[-1]['fracao']:.0%} do tempo, energia mediana "
              f"{regs[-1]['energia_med']:.3f} g", flush=True)
    print()
    print(relatorio(regs))


if __name__ == "__main__":
    main()
